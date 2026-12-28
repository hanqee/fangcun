#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "log.h"
#include "process.h"
#include "toolchain.h"
#include "single_file.h"
#include "path_utils.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#else
#include <direct.h>
#include <sys/stat.h>
#include <wchar.h>
#include <windows.h>
#include <shellapi.h>
#endif

enum {
    LOG_LINE_MAX = 2048,
    LOG_ROTATE_BYTES = 1024 * 1024,
    LOG_ROTATE_KEEP = 2
};

#ifdef _WIN32
#define LOG_SLASH '\\'
#else
#define LOG_SLASH '/'
#endif

static int g_enabled;
static fc_log_level g_level = FC_LOG_INFO;
static FILE *g_file;
static char g_path[FC_PATH_CAP];
static char g_dir[FC_PATH_CAP];
#ifndef _WIN32
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
#else
static CRITICAL_SECTION g_lock;
static int g_lock_ready;
#endif

static void lock(void) {
#ifndef _WIN32
    pthread_mutex_lock(&g_lock);
#else
    if (g_lock_ready) EnterCriticalSection(&g_lock);
#endif
}

static void unlock(void) {
#ifndef _WIN32
    pthread_mutex_unlock(&g_lock);
#else
    if (g_lock_ready) LeaveCriticalSection(&g_lock);
#endif
}

const char *fc_log_path(void) { return g_enabled ? g_path : ""; }
int fc_log_enabled(void) { return g_enabled; }
void fc_log_set_level(fc_log_level level) { g_level = level; }
fc_log_level fc_log_get_level(void) { return g_level; }

static const char *const level_names[4] = { "error", "warn", "info", "debug" };

const char *fc_log_level_name(fc_log_level level) {
    return (unsigned)level <= FC_LOG_DEBUG ? level_names[level] : "?";
}

int fc_log_level_from_name(const char *name) {
    if (!name) return -1;
    for (int i = 0; i <= FC_LOG_DEBUG; i++)
        if (!strcmp(name, level_names[i])) return i;
    return -1;
}

#ifdef _WIN32
static FILE *log_open(const char *path, const wchar_t *mode) {
    wchar_t *wide = fc_wide(path);
    if (!wide) return NULL;
    FILE *f = _wfopen(wide, mode);
    free(wide);
    return f;
}

static int log_ensure_dir(const char *dir) {
    wchar_t *wide = fc_wide(dir);
    if (!wide) return 0;
    int ok = (_wmkdir(wide) == 0 || errno == EEXIST);
    if (ok) {
        DWORD attr = GetFileAttributesW(wide);
        ok = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
    }
    free(wide);
    return ok;
}

static int log_rename(const char *from, const char *to) {
    wchar_t *wfrom = fc_wide(from), *wto = fc_wide(to);
    int ok = wfrom && wto &&
             MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    free(wfrom);
    free(wto);
    return ok;
}

static void log_remove(const char *path) {
    wchar_t *wide = fc_wide(path);
    if (wide) _wremove(wide);
    free(wide);
}

static int log_stat(const char *path, struct _stati64 *st) {
    wchar_t *wide = fc_wide(path);
    int got = wide && !_wstati64(wide, st);
    free(wide);
    return got;
}
#else
static FILE *log_open(const char *path, const char *mode) { return fopen(path, mode); }

static int log_ensure_dir(const char *dir) {
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    struct stat st;
    return !stat(dir, &st) && S_ISDIR(st.st_mode);
}

static int log_rename(const char *from, const char *to) { return rename(from, to) == 0; }
static void log_remove(const char *path) { remove(path); }
static int log_stat(const char *path, struct stat *st) { return stat(path, st) == 0; }
#endif

static long long file_size(const char *path) {
#ifdef _WIN32
    struct _stati64 st;
#else
    struct stat st;
#endif
    return log_stat(path, &st) ? (long long)st.st_size : -1;
}

/* fangcun.log -> fangcun-1.log -> fangcun-2.log, oldest dropped. */
static void rotate(void) {
    if (file_size(g_path) < LOG_ROTATE_BYTES) return;
    char older[FC_PATH_CAP], newer[FC_PATH_CAP];
    for (int gen = LOG_ROTATE_KEEP; gen >= 1; gen--) {
        snprintf(older, sizeof older, "%s%cfangcun-%d.log", g_dir, LOG_SLASH, gen);
        if (gen == LOG_ROTATE_KEEP) {
            if (file_size(older) >= 0) log_remove(older);
            continue;
        }
        snprintf(newer, sizeof newer, "%s%cfangcun-%d.log", g_dir, LOG_SLASH, gen + 1);
        if (file_size(older) >= 0 && !log_rename(older, newer)) return; /* retry next start */
    }
    snprintf(newer, sizeof newer, "%s%cfangcun-1.log", g_dir, LOG_SLASH);
    log_rename(g_path, newer);
}

static void stamp(char *out, size_t cap) {
#ifdef _WIN32
    SYSTEMTIME t;
    GetLocalTime(&t);
    snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm tmv;
    time_t sec = (time_t)tv.tv_sec;
    localtime_r(&sec, &tmv);
    snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec, (int)(tv.tv_usec / 1000));
#endif
}

/* Caller holds the lock. */
static void write_line(const char *level_ch, const char *module, const char *body) {
    char when[32];
    stamp(when, sizeof when);
    fprintf(g_file, "%s %s %s %s\n", when, level_ch, module ? module : "-", body);
    fflush(g_file);
}

/* Lock, run the given open sequence, write the begin marker. */
void fc_log_init(int enabled, fc_log_level level) {
    if (level > FC_LOG_DEBUG) level = FC_LOG_DEBUG;
#ifdef _WIN32
    if (!g_lock_ready) { InitializeCriticalSection(&g_lock); g_lock_ready = 1; }
#endif
    lock();
    if (g_file) { fclose(g_file); g_file = NULL; }
    g_enabled = 0;
    g_path[0] = g_dir[0] = 0;
    if (!enabled) { unlock(); return; }
    g_level = level;
    int ready = 0;
    char install[FC_PATH_CAP];
    if (fc_install_dir(install, sizeof install) &&
        snprintf(g_dir, sizeof g_dir, "%slogs", install) > 0 &&
        strlen(g_dir) < sizeof g_dir && log_ensure_dir(g_dir))
        ready = 1;
    if (!ready) {
        char base[FC_PATH_CAP];
#ifdef _WIN32
        wchar_t tmp[FC_PATH_CAP];
        DWORD n = GetTempPathW(FC_PATH_CAP, tmp);
        ready = n > 0 && n < FC_PATH_CAP &&
            WideCharToMultiByte(CP_UTF8, 0, tmp, -1, base, FC_PATH_CAP, NULL, NULL) > 0;
        if (ready) {
            size_t len = strlen(base);
            while (len && (base[len - 1] == '\\' || base[len - 1] == '/')) base[--len] = 0;
            ready = snprintf(g_dir, sizeof g_dir, "%s%cfangcun-logs", base, fc_path_sep()) > 0 &&
                    strlen(g_dir) < sizeof g_dir && log_ensure_dir(g_dir);
        }
#else
        const char *tmp = getenv("TMPDIR");
        if (!tmp || !*tmp) tmp = "/tmp";
        size_t len = strlen(tmp);
        while (len > 1 && tmp[len - 1] == '/') len--;
        if (len >= sizeof base) len = sizeof base - 1;
        memcpy(base, tmp, len);
        base[len] = 0;
        ready = snprintf(g_dir, sizeof g_dir, "%s%cfangcun-logs", base, fc_path_sep()) > 0 &&
                strlen(g_dir) < sizeof g_dir && log_ensure_dir(g_dir);
#endif
    }
    if (!ready) { g_dir[0] = 0; unlock(); return; }
    snprintf(g_path, sizeof g_path, "%s%cfangcun.log", g_dir, LOG_SLASH);
    rotate();
    g_file = log_open(g_path,
#ifdef _WIN32
                      L"a"
#else
                      "a"
#endif
    );
    if (!g_file) { g_path[0] = g_dir[0] = 0; unlock(); return; }
    g_enabled = 1;
    write_line("I", "app", "=== session begin ===");
    unlock();
}

void fc_log_close(void) {
    lock();
    if (g_file) {
        write_line("I", "app", "=== session end ===");
        fclose(g_file);
        g_file = NULL;
    }
    g_enabled = 0;
    unlock();
}

void fc_log_write(fc_log_level level, const char *module, const char *fmt, ...) {
    if (!g_enabled || level > g_level) return; /* flag read is benign */
    char body[LOG_LINE_MAX];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    for (char *p = body; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c == 0x7f) *p = ' ';
    }
    static const char *const level_chars[4] = { "E", "W", "I", "D" };
    lock();
    if (g_file)
        write_line(level_chars[(unsigned)level <= FC_LOG_DEBUG ? level : FC_LOG_DEBUG], module, body);
    unlock();
}

int fc_log_open_folder(void) {
    if (!g_enabled) return 0;
#ifdef _WIN32
    wchar_t *wide = fc_wide(g_dir);
    if (!wide) return 0;
    int ok = ShellExecuteW(NULL, L"open", wide, NULL, NULL, SW_SHOWNORMAL) > (HINSTANCE)32;
    free(wide);
    return ok;
#else
    const char *opener = access("/usr/bin/open", X_OK) ? "xdg-open" : "/usr/bin/open";
    pid_t pid = fork();
    if (pid < 0) return 0;
    if (!pid) {
        char *argv[] = { (char *)opener, g_dir, NULL };
        execvp(argv[0], argv);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}
