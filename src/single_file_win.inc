/* Windows-only implementation included by single_file.c after shared helpers. */
#define _WIN32_WINNT 0x0601 /* Windows 7 API baseline; compatibility still needs testing. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

static wchar_t *fc_wide(const char *utf8) {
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

static int fc_utf8(const wchar_t *w, char *out, size_t cap) {
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, NULL, 0, NULL, NULL);
    return n > 0 && (size_t)n <= cap &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, out, n, NULL, NULL) == n;
}

static int fc_regular(HANDLE h) {
    BY_HANDLE_FILE_INFORMATION info;
    return GetFileType(h) == FILE_TYPE_DISK && GetFileInformationByHandle(h, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

static fc_result win_read_source(const char *path, char *text, size_t cap, uint64_t *hash) {
    wchar_t *w = fc_wide(path);
    if (!w) return FC_INVALID;
    HANDLE h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return FC_IO;
    LARGE_INTEGER size;
    if (!fc_regular(h) || !GetFileSizeEx(h, &size)) { CloseHandle(h); return FC_IO; }
    if (size.QuadPart < 0 || (uint64_t)size.QuadPart >= cap) { CloseHandle(h); return FC_TOO_LARGE; }
    DWORD got = 0;
    BOOL ok = ReadFile(h, text, (DWORD)cap, &got, NULL);
    CloseHandle(h);
    if (!ok || got != (DWORD)size.QuadPart) return FC_IO;
    if (got >= cap) return FC_TOO_LARGE;
    if (memchr(text, 0, got)) return FC_INVALID;
    text[got] = 0;
    *hash = hash_bytes(text, got);
    return FC_OK;
}

static fc_result win_save_source(const fc_document *doc, const char *path, size_t n) {
    wchar_t *w = fc_wide(path);
    if (!w) return FC_INVALID;
    /* For an existing file, deny other writers/deleters until the check and write finish.
       CREATE_NEW never replaces a pre-existing file. Reject reparse points. */
    HANDLE h = CreateFileW(w, doc->has_path ? GENERIC_READ | GENERIC_WRITE : GENERIC_WRITE,
                           FILE_SHARE_READ, NULL, doc->has_path ? OPEN_EXISTING : CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS ||
               (doc->has_path && error == ERROR_FILE_NOT_FOUND) ? FC_CONFLICT : FC_IO;
    }
    fc_result result = FC_OK;
    if (!fc_regular(h)) result = FC_CONFLICT;
    if (result == FC_OK && doc->has_path) {
        LARGE_INTEGER size;
        if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart >= FC_TEXT_CAP) result = FC_CONFLICT;
        else {
            char *disk = malloc(FC_TEXT_CAP);
            if (!disk) result = FC_IO;
            else {
                DWORD got = 0;
                if (!ReadFile(h, disk, FC_TEXT_CAP, &got, NULL) ||
                    got != (DWORD)size.QuadPart || hash_bytes(disk, got) != doc->disk_hash)
                    result = FC_CONFLICT;
                free(disk);
            }
        }
        if (result == FC_OK) {
            LARGE_INTEGER zero; zero.QuadPart = 0;
            if (!SetFilePointerEx(h, zero, NULL, FILE_BEGIN) || !SetEndOfFile(h)) result = FC_IO;
        }
    }
    if (result == FC_OK) {
        DWORD wrote = 0;
        if (n && (!WriteFile(h, doc->text, (DWORD)n, &wrote, NULL) || wrote != (DWORD)n)) result = FC_IO;
    }
    if (!CloseHandle(h)) result = FC_IO;
    return result;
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

static void fc_append(char *dest, size_t cap, const char *src) {
    size_t n = strlen(dest), count = strlen(src);
    if (count > cap - 1 - n) count = cap - 1 - n;
    memcpy(dest + n, src, count);
    dest[n + count] = 0;
}

static fc_result win_spawn(const wchar_t *const *args, const wchar_t *cwd,
                           char *out, size_t cap, int *exit_code, int compiler) {
    wchar_t command[FC_PATH_CAP * 3];
    if (!fc_command(command, sizeof command / sizeof *command, args)) return FC_INVALID;
    wchar_t found[FC_PATH_CAP];
    const wchar_t *application = args[0];
    if (compiler) {
        DWORD n = SearchPathW(NULL, args[0], L".exe", FC_PATH_CAP, found, NULL);
        if (!n || n >= FC_PATH_CAP) return FC_TOOL_MISSING;
        application = found;
        /* Application path is explicit: arguments cannot select a different binary. */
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
    BOOL created = CreateProcessW(application, command, NULL, NULL, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                   NULL, cwd, &si, &pi);
    DWORD start_error = created ? ERROR_SUCCESS : GetLastError();
    CloseHandle(write_pipe); CloseHandle(input);
    if (!created) {
        CloseHandle(job); CloseHandle(read_pipe);
        return compiler && (start_error == ERROR_FILE_NOT_FOUND || start_error == ERROR_PATH_NOT_FOUND)
            ? FC_TOOL_MISSING : FC_IO;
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
    ULONGLONG deadline = GetTickCount64() + 10000;
    fc_result result = FC_OK;
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(read_pipe, NULL, 0, NULL, &available, NULL)) {
            if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break; /* closed pipe at exit */
            result = FC_IO; break;
        }
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0 && !available) break;
        if (GetTickCount64() >= deadline) { result = FC_TIMED_OUT; break; }
        if (available) {
            char chunk[2048]; DWORD got = 0;
            DWORD want = available < sizeof chunk ? available : sizeof chunk;
            if (!ReadFile(read_pipe, chunk, want, &got, NULL)) { result = FC_IO; break; }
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

static int fc_build_directory(char *out, size_t cap) {
    wchar_t temp[FC_PATH_CAP], directory[FC_PATH_CAP];
    DWORD n = GetTempPathW(FC_PATH_CAP, temp);
    if (!n || n >= FC_PATH_CAP) return 0;
    if (!GetTempFileNameW(temp, L"FCN", 0, directory)) return 0;
    if (!DeleteFileW(directory)) return 0;
    if (!CreateDirectoryW(directory, NULL)) return 0;
    return fc_utf8(directory, out, cap);
}

static fc_result win_build_run(const fc_document *doc, const char *compiler, fc_execution *out) {
    if (!fc_build_directory(out->build_dir, sizeof out->build_dir)) return FC_IO;
    wchar_t *w_compiler = fc_wide(compiler), *w_source = fc_wide(doc->path);
    wchar_t *w_build = fc_wide(out->build_dir);
    if (!w_compiler || !w_source || !w_build) {
        free(w_compiler); free(w_source); free(w_build); return FC_INVALID;
    }
    wchar_t exe[FC_PATH_CAP];
    int n = swprintf(exe, FC_PATH_CAP, L"%ls\\program.exe", w_build);
    if (n <= 0 || n >= FC_PATH_CAP) {
        free(w_compiler); free(w_source); free(w_build); return FC_INVALID;
    }
    const wchar_t *compile_args[] = { w_compiler, doc->language == FC_C ? L"-std=c11" : L"-std=c++17",
                                      L"-o", exe, w_source, NULL };
    fc_result r = win_spawn(compile_args, NULL, out->output, sizeof out->output, &out->compile_exit, 1);
    free(w_compiler); free(w_build);
    if (r != FC_OK) { free(w_source); return r; }
    if (out->compile_exit) { free(w_source); return FC_COMPILE_FAILED; }
    fc_append(out->output, sizeof out->output, "\n[Run output]\n");
    wchar_t cwd[FC_PATH_CAP];
    const wchar_t *last = wcsrchr(w_source, L'\\');
    const wchar_t *other = wcsrchr(w_source, L'/');
    if (other && (!last || other > last)) last = other;
    if (last) {
        size_t length = (size_t)(last - w_source);
        if (!length) length = 1;
        if (length == 2 && w_source[1] == L':') length = 3;
        wmemcpy(cwd, w_source, length); cwd[length] = 0;
    } else wcscpy(cwd, L".");
    free(w_source);
    char captured[FC_OUTPUT_CAP] = { 0 };
    const wchar_t *run_args[] = { exe, NULL };
    r = win_spawn(run_args, cwd, captured, sizeof captured, &out->run_exit, 0);
    fc_append(out->output, sizeof out->output, captured);
    if (r != FC_OK) return r;
    return out->run_exit ? FC_RUN_FAILED : FC_OK;
}
