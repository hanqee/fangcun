#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "process.h"
#include "log.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

/* One diagnostic line per finished child process. Never active unless the log
   is on: fc_log_write drops the record while disabled. */
static void log_process_call(char *const argv[], const char *cwd, fc_result result,
                             int exit_code, int tool_missing, long long elapsed_ms,
                             const char *output) {
    if (!fc_log_enabled()) return;
    char joined[900];
    size_t used = 0;
    int truncated = 0;
    joined[0] = 0;
    for (char *const *a = argv; a && *a; ++a) {
        int n = snprintf(joined + used, sizeof joined - used, used ? " \"%s\"" : "\"%s\"", *a);
        if (n < 0 || (size_t)n >= sizeof joined - used) { truncated = 1; break; }
        used += (size_t)n;
    }
    fc_log_level level;
    if (tool_missing || result == FC_IO || result == FC_INVALID) level = FC_LOG_ERROR;
    else if (result != FC_OK || exit_code != 0) level = FC_LOG_WARN;
    else level = FC_LOG_INFO;
    if (result == FC_OK && exit_code == 0)
        fc_log_write(level, "proc", "exec %s%s cwd=\"%s\" -> ok code=%d %lldms",
                     joined, truncated ? " ..." : "", cwd ? cwd : ".", exit_code, elapsed_ms);
    else
        fc_log_write(level, "proc", "exec %s%s cwd=\"%s\" -> %s code=%d missing=%d %lldms out=\"%.400s\"",
                     joined, truncated ? " ..." : "", cwd ? cwd : ".",
                     tool_missing ? "missing" : fc_result_name(result),
                     exit_code, tool_missing, elapsed_ms, output ? output : "");
}

#ifndef _WIN32
static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

extern char **environ;

static void fc_env_free(char **arr, int count) {
    for (int i = 0; i < count; i++) free(arr[i]);
    free(arr);
}

/* Builds a private envp: a copy of environ plus the "NAME=value" pairs from
   env_extra (';' separated); same-name entries replace, malformed pairs are
   skipped. Returns NULL when nothing changes (caller inherits environ) or on
   allocation failure. Caller frees with fc_env_free. */
static char **fc_env_array(const char *env_extra, int *count) {
    *count = 0;
    if (!env_extra || !*env_extra) return NULL;
    int base = 0;
    while (environ && environ[base]) base++;
    int extra = 0;
    for (const char *p = env_extra; *p; ) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len) extra++;
        if (!semi) break;
        p = semi + 1;
    }
    if (!extra) return NULL;
    char **arr = calloc((size_t)base + extra + 1, sizeof *arr);
    if (!arr) return NULL;
    int n = 0;
    for (int i = 0; i < base; i++) {
        arr[n] = strdup(environ[i]);
        if (!arr[n]) { fc_env_free(arr, n); return NULL; }
        n++;
    }
    for (const char *p = env_extra; *p; ) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len) {
            char *pair = malloc(len + 1);
            if (!pair) { fc_env_free(arr, n); return NULL; }
            memcpy(pair, p, len); pair[len] = 0;
            const char *eq = strchr(pair, '=');
            if (eq && eq != pair) {
                int replaced = 0;
                for (int i = 0; i < n; i++) {
                    size_t klen = strlen(arr[i]);
                    if (klen > (size_t)(eq - pair) + 1 &&
                        strncmp(arr[i], pair, (size_t)(eq - pair)) == 0 &&
                        arr[i][eq - pair] == '=') {
                        free(arr[i]);
                        arr[i] = pair;
                        replaced = 1;
                        break;
                    }
                }
                if (!replaced) arr[n++] = pair;
            } else free(pair);
        }
        if (!semi) break;
        p = semi + 1;
    }
    *count = n;
    return arr;
}

static fc_result posix_spawn_capture(const char *file, char *const argv[], const char *cwd,
                                     const char *env, char *output, size_t cap, int timeout_ms,
                                     int *exit_code, int *tool_missing, const volatile int *cancel,
                                     void (*on_chunk)(const char *data, size_t len, void *user),
                                     void *user) {
    *tool_missing = 0;
    int env_count = 0;
    char **envp = fc_env_array(env, &env_count);
    int p[2];
    if (pipe(p)) { fc_env_free(envp, env_count); return FC_IO; }
    pid_t pid = fork();
    if (pid < 0) { close(p[0]); close(p[1]); fc_env_free(envp, env_count); return FC_IO; }
    if (!pid) {
        setpgid(0, 0);
        close(p[0]);
        if (cwd && chdir(cwd)) _exit(126);
        int input = open("/dev/null", O_RDONLY);
        if (input >= 0) { dup2(input, STDIN_FILENO); close(input); }
        dup2(p[1], STDOUT_FILENO);
        dup2(p[1], STDERR_FILENO);
        close(p[1]);
        if (envp) {
            execve(file, argv, envp);
            if (errno == ENOENT || errno == EACCES) {
                /* execve 不搜索 PATH：按注入后的 PATH 逐目录重试。 */
                char pathv[4096];
                pathv[0] = 0;
                for (int i = 0; envp[i]; i++)
                    if (!strncmp(envp[i], "PATH=", 5)) {
                        snprintf(pathv, sizeof pathv, "%s", envp[i] + 5);
                        break;
                    }
                for (char *p = pathv; *p; ) {
                    char *semi = strchr(p, ':');
                    size_t dlen = semi ? (size_t)(semi - p) : strlen(p);
                    if (dlen) {
                        char full[FC_PATH_CAP];
                        if (snprintf(full, sizeof full, "%.*s/%s", (int)dlen, p, file)
                            < (int)sizeof full)
                            execve(full, argv, envp);
                    }
                    if (!semi) break;
                    p = semi + 1;
                }
            }
            if (errno == ENOENT) _exit(127);
            _exit(126);
        }
        execvp(file, argv);
        if (errno == ENOENT) _exit(127);
        _exit(126);
    }
    fc_env_free(envp, env_count);
    close(p[1]);
    fcntl(p[0], F_SETFL, fcntl(p[0], F_GETFL) | O_NONBLOCK);
    size_t len = 0;
    output[0] = 0;
    int status = 0, reaped = 0;
    long long end = now_ms() + timeout_ms;
    for (;;) {
        char chunk[2048];
        ssize_t count;
        while ((count = read(p[0], chunk, sizeof chunk)) > 0) {
            if (on_chunk) on_chunk(chunk, (size_t)count, user);
            size_t room = cap - 1 - len;
            size_t copy = (size_t)count < room ? (size_t)count : room;
            memcpy(output + len, chunk, copy);
            len += copy;
            output[len] = 0;
        }
        if (!reaped) {
            pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) reaped = 1;
            else if (w < 0) { close(p[0]); return FC_IO; }
        }
        if (count == 0 && reaped) break;
        if (cancel && *cancel) {
            kill(-pid, SIGKILL);
            kill(pid, SIGKILL);
            if (!reaped) waitpid(pid, &status, 0);
            close(p[0]);
            return FC_CANCELLED;
        }
        if (now_ms() >= end) {
            kill(-pid, SIGKILL);
            kill(pid, SIGKILL);
            if (!reaped) waitpid(pid, &status, 0);
            close(p[0]);
            return FC_TIMED_OUT;
        }
        struct pollfd fds = { p[0], POLLIN, 0 };
        poll(&fds, 1, 20);
    }
    close(p[0]);
    *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    if (*exit_code == 127) {
        /* execvp failed with ENOENT: the tool itself was not found. */
        *tool_missing = 1;
        snprintf(output, cap, "Executable not found: %s\n", file);
    }
    return FC_OK;
}

fc_result fc_process_run_live(const char *file, char *const argv[], const char *cwd,
                              const char *env, char *output, size_t cap, int timeout_ms,
                              int *exit_code, int *tool_missing, const volatile int *cancel,
                              void (*on_chunk)(const char *data, size_t len, void *user),
                              void *user) {
    if (!fc_log_enabled())
        return posix_spawn_capture(file, argv, cwd, env, output, cap, timeout_ms, exit_code,
                                   tool_missing, cancel, on_chunk, user);
    /* Logged path keeps outputs in locals so a never-set exit code cannot leak
       garbage into the record; FC_OK is the only result that fills them. */
    int code = -1, missing = 0;
    long long start = now_ms();
    fc_result result = posix_spawn_capture(file, argv, cwd, env, output, cap, timeout_ms, &code,
                                           &missing, cancel, on_chunk, user);
    log_process_call(argv, cwd, result, code, missing, now_ms() - start, output);
    *exit_code = code;
    *tool_missing = missing;
    return result;
}

fc_result fc_process_run(const char *file, char *const argv[], const char *cwd, const char *env,
                         char *output, size_t cap, int timeout_ms, int *exit_code,
                         int *tool_missing) {
    return fc_process_run_live(file, argv, cwd, env, output, cap, timeout_ms, exit_code, tool_missing,
                               NULL, NULL, NULL);
}

#else /* _WIN32 */

#include <windows.h>
#include <wchar.h>

wchar_t *fc_wide(const char *utf8) {
    if (!utf8) return NULL;
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
    if (!length) return NULL;
    wchar_t *w = malloc((size_t)length * sizeof *w);
    if (!w) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, w, length)) {
        free(w); return NULL;
    }
    return w;
}

/* Quote an argv item according to the Windows C runtime command-line rules. */
static int fc_quote(wchar_t *dst, size_t cap, size_t *used, const wchar_t *arg) {
    size_t pos = *used;
#define PUT(ch) do { if (pos + 1 >= cap) return 0; dst[pos++] = (ch); } while (0)
    PUT(L'"');
    for (const wchar_t *p = arg; ; ) {
        size_t slashes = 0;
        while (*p == L'\\') { ++slashes; ++p; }
        if (*p == L'"' || !*p) {
            for (size_t i = 0; i < slashes * 2 + (*p == L'"'); ++i) PUT(L'\\');
            if (*p == L'"') { PUT(L'"'); ++p; continue; }
            break;
        }
        for (size_t i = 0; i < slashes; ++i) PUT(L'\\');
        PUT(*p++);
    }
    PUT(L'"');
    dst[pos] = 0;
    *used = pos;
#undef PUT
    return 1;
}

static int fc_command(wchar_t *cmd, size_t cap, const wchar_t *const *args) {
    size_t pos = 0;
    cmd[0] = 0;
    for (size_t i = 0; args[i]; ++i) {
        if (i) { if (pos + 2 > cap) return 0; cmd[pos++] = L' '; }
        if (!fc_quote(cmd, cap, &pos, args[i])) return 0;
    }
    return 1;
}

static void fc_env_pairs_free(char **pairs, int n) {
    for (int i = 0; i < n; i++) free(pairs[i]);
    free(pairs);
}

/* Builds a CreateProcessW environment block: the current environment with the
   "NAME=value" pairs from env_extra (';' separated) applied (same name
   replaces, malformed pairs skipped). Returns a malloc'd "NAME=value\0...\0\0"
   block (wchar_t), or NULL to inherit the parent environment. */
static wchar_t *fc_env_block(const char *env_extra) {
    if (!env_extra || !*env_extra) return NULL;
    int cap = 64, n = 0;
    char **pairs = malloc((size_t)cap * sizeof *pairs);
    if (!pairs) return NULL;
    wchar_t *cur = GetEnvironmentStringsW();
    if (!cur) { free(pairs); return NULL; }
    for (const wchar_t *e = cur; *e; ) {
        const wchar_t *end = e;
        while (*end) end++;
        size_t wlen = (size_t)(end - e) + 1;
        int ulen = WideCharToMultiByte(CP_UTF8, 0, e, (int)wlen, NULL, 0, NULL, NULL);
        if (ulen > 0) {
            char *u = malloc((size_t)ulen);
            if (u && WideCharToMultiByte(CP_UTF8, 0, e, (int)wlen, u, ulen, NULL, NULL)) {
                if (n == cap) {
                    cap *= 2;
                    char **grown = realloc(pairs, (size_t)cap * sizeof *grown);
                    if (!grown) { free(u); FreeEnvironmentStringsW(cur); free(pairs); return NULL; }
                    pairs = grown;
                }
                pairs[n++] = u;
                continue;
            }
            free(u);
        }
        e = end + 1;
    }
    FreeEnvironmentStringsW(cur);
    for (const char *p = env_extra; *p; ) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len) {
            char *pair = malloc(len + 1);
            if (!pair) break;
            memcpy(pair, p, len); pair[len] = 0;
            const char *eq = strchr(pair, '=');
            if (eq && eq != pair) {
                int replaced = 0;
                for (int i = 0; i < n; i++) {
                    size_t klen = strlen(pairs[i]);
                    if (klen > (size_t)(eq - pair) + 1 &&
                        strncmp(pairs[i], pair, (size_t)(eq - pair)) == 0 &&
                        pairs[i][eq - pair] == '=') {
                        free(pairs[i]);
                        pairs[i] = pair;
                        replaced = 1;
                        break;
                    }
                }
                if (!replaced) {
                    if (n == cap) {
                        cap *= 2;
                        char **grown = realloc(pairs, (size_t)cap * sizeof *grown);
                        if (!grown) { free(pair); break; }
                        pairs = grown;
                    }
                    pairs[n++] = pair;
                }
            } else free(pair);
        }
        if (!semi) break;
        p = semi + 1;
    }
    size_t total = 2 * sizeof(wchar_t);
    for (int i = 0; i < n; i++) total += (strlen(pairs[i]) + 1) * sizeof(wchar_t);
    wchar_t *block = malloc(total);
    if (!block) { fc_env_pairs_free(pairs, n); return NULL; }
    size_t pos = 0;
    for (int i = 0; i < n; i++) {
        wchar_t *w = fc_wide(pairs[i]);
        if (!w) { free(block); fc_env_pairs_free(pairs, n); return NULL; }
        memcpy(block + pos, w, (wcslen(w) + 1) * sizeof *block);
        pos += wcslen(w) + 1;
        free(w);
    }
    block[pos++] = 0;
    block[pos] = 0;
    fc_env_pairs_free(pairs, n);
    return block;
}

static fc_result win_spawn(const wchar_t *const *args, const wchar_t *cwd, const char *env,
                           char *out, size_t cap, int timeout_ms, int *exit_code,
                           int *tool_missing, const volatile int *cancel,
                           void (*on_chunk)(const char *data, size_t len, void *user),
                           void *user) {
    *tool_missing = 0;
    wchar_t command[FC_PATH_CAP * 3];
    if (!fc_command(command, sizeof command / sizeof *command, args)) return FC_INVALID;
    wchar_t found[FC_PATH_CAP];
    const wchar_t *application = args[0];
    if (tool_missing) { /* always probe when the caller wants tool-missing detection */
        DWORD n = SearchPathW(NULL, args[0], L".exe", FC_PATH_CAP, found, NULL);
        if (!n || n >= FC_PATH_CAP) {
            *tool_missing = 1;
            snprintf(out, cap, "Executable not found: %ls\n", args[0]);
            return FC_OK; /* code stays -1; caller maps tool_missing */
        }
        application = found;
    }
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE read_pipe = NULL, write_pipe = NULL, input = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return FC_IO;
    if (!SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(read_pipe); CloseHandle(write_pipe); return FC_IO;
    }
    input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (input == INVALID_HANDLE_VALUE) { CloseHandle(read_pipe); CloseHandle(write_pipe); return FC_IO; }
    STARTUPINFOW si = { 0 };
    PROCESS_INFORMATION pi = { 0 };
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = input; si.hStdOutput = write_pipe; si.hStdError = write_pipe;
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
        if (job) CloseHandle(job);
        CloseHandle(read_pipe); CloseHandle(write_pipe); CloseHandle(input); return FC_IO;
    }
    wchar_t *env_block = fc_env_block(env); /* NULL inherits the parent env */
    BOOL created = CreateProcessW(application, command, NULL, NULL, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                   env_block, cwd, &si, &pi);
    free(env_block); /* CreateProcessW copies the block into the new process */
    DWORD start_error = created ? ERROR_SUCCESS : GetLastError();
    CloseHandle(write_pipe); CloseHandle(input);
    if (!created) {
        CloseHandle(job); CloseHandle(read_pipe);
        if (start_error == ERROR_FILE_NOT_FOUND || start_error == ERROR_PATH_NOT_FOUND) {
            *tool_missing = 1;
            snprintf(out, cap, "Executable not found: %ls\n", args[0]);
            return FC_OK;
        }
        return FC_IO;
    }
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(job); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(read_pipe);
        return FC_IO;
    }
    if (ResumeThread(pi.hThread) == (DWORD)-1) {
        TerminateJobObject(job, 1);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(job); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(read_pipe);
        return FC_IO;
    }
    CloseHandle(pi.hThread);
    out[0] = 0;
    size_t len = 0;
    ULONGLONG deadline = GetTickCount64() + (ULONGLONG)timeout_ms;
    fc_result result = FC_OK;
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(read_pipe, NULL, 0, NULL, &available, NULL)) {
            if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break; /* closed pipe at exit */
            result = FC_IO; break;
        }
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0 && !available) break;
        if (cancel && *cancel) { result = FC_CANCELLED; break; }
        if (GetTickCount64() >= deadline) { result = FC_TIMED_OUT; break; }
        if (available) {
            char chunk[2048]; DWORD got = 0;
            DWORD want = available < sizeof chunk ? available : sizeof chunk;
            if (!ReadFile(read_pipe, chunk, want, &got, NULL)) { result = FC_IO; break; }
            if (on_chunk && got) on_chunk(chunk, got, user);
            size_t room = cap - 1 - len, copy = got < room ? got : room;
            memcpy(out + len, chunk, copy); len += copy; out[len] = 0;
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break;
        Sleep(20);
    }
    if (result != FC_OK) TerminateJobObject(job, 1);
    WaitForSingleObject(pi.hProcess, INFINITE);
    if (result == FC_OK) {
        DWORD code = 0;
        if (!GetExitCodeProcess(pi.hProcess, &code)) result = FC_IO;
        else *exit_code = (int)code;
        /* Drain bytes already buffered when the process exited. */
        for (;;) {
            DWORD available = 0, got = 0;
            char chunk[2048];
            if (!PeekNamedPipe(read_pipe, NULL, 0, NULL, &available, NULL) || !available) break;
            DWORD want = available < sizeof chunk ? available : sizeof chunk;
            if (!ReadFile(read_pipe, chunk, want, &got, NULL) || !got) break;
            size_t room = cap - 1 - len, copy = got < room ? got : room;
            memcpy(out + len, chunk, copy); len += copy; out[len] = 0;
        }
    }
    CloseHandle(read_pipe); CloseHandle(job); CloseHandle(pi.hProcess);
    return result;
}

fc_result fc_process_run_live(const char *file, char *const argv[], const char *cwd,
                              const char *env, char *output, size_t cap, int timeout_ms,
                              int *exit_code, int *tool_missing, const volatile int *cancel,
                              void (*on_chunk)(const char *data, size_t len, void *user),
                              void *user) {
    if (!file || !*file || !argv || !argv[0]) return FC_INVALID;
    *exit_code = -1;
    *tool_missing = 0;
    size_t count = 0;
    for (char *const *a = argv; *a; ++a) count++;
    /* win_spawn/fc_command walk args[] until NULL: reserve the terminator. */
    wchar_t **wide_argv = calloc(count + 1, sizeof *wide_argv);
    if (!wide_argv) return FC_IO;
    wchar_t *wide_cwd = NULL;
    fc_result result = FC_OK;
    size_t converted = 0;
    for (size_t i = 0; i < count; ++i) {
        wide_argv[i] = fc_wide(argv[i]);
        if (!wide_argv[i]) { result = FC_INVALID; break; }
        converted++;
    }
    if (result == FC_OK && cwd && *cwd) {
        wide_cwd = fc_wide(cwd);
        if (!wide_cwd) result = FC_INVALID;
    }
    if (result == FC_OK) {
        ULONGLONG start = GetTickCount64();
        result = win_spawn((const wchar_t *const *)wide_argv, wide_cwd, env, output, cap, timeout_ms,
                           exit_code, tool_missing, cancel, on_chunk, user);
        log_process_call(argv, cwd, result, result == FC_OK ? *exit_code : -1, *tool_missing,
                         (long long)(GetTickCount64() - start), output);
    }
    for (size_t i = 0; i < converted; ++i) free(wide_argv[i]);
    free(wide_argv);
    free(wide_cwd);
    return result;
}

fc_result fc_process_run(const char *file, char *const argv[], const char *cwd, const char *env,
                         char *output, size_t cap, int timeout_ms, int *exit_code,
                         int *tool_missing) {
    return fc_process_run_live(file, argv, cwd, env, output, cap, timeout_ms, exit_code, tool_missing,
                               NULL, NULL, NULL);
}
#endif
