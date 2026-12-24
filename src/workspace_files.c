#define _DARWIN_C_SOURCE
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "workspace_files.h"
#include "process.h"
#include "log.h"

#ifdef _WIN32
static bool ws_attrs(const char *path, DWORD *attrs) {
    wchar_t *wide = fc_wide(path);
    if (!wide) return false;
    DWORD value = GetFileAttributesW(wide);
    free(wide);
    if (value == INVALID_FILE_ATTRIBUTES) return false;
    if (attrs) *attrs = value;
    return true;
}
#else
static bool ws_path_exists(const char *path) {
    struct stat st;
    return !stat(path, &st);
}
static bool ws_path_is_dir(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}
#endif

fc_result fc_ws_reveal(const char *path, bool open_directory) {
    if (!path || !path[0]) return FC_INVALID;
#ifdef _WIN32
    DWORD attrs = 0;
    if (!ws_attrs(path, &attrs)) return FC_IO;
    bool is_dir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    wchar_t *wide = fc_wide(path);
    if (!wide) return FC_IO;
    size_t len = wcslen(wide);
    wchar_t *args = malloc((len + 24) * sizeof(wchar_t));
    if (!args) { free(wide); return FC_IO; }
    if (open_directory && is_dir) {
        args[0] = L'"';
        wcscpy(args + 1, wide);
        size_t end = len + 1;
        args[end++] = L'"';
        args[end] = 0;
    } else {
        wcscpy(args, L"/select,\"");
        wcscat(args, wide);
        wcscat(args, L"\"");
    }
    HINSTANCE result = ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
    free(args);
    free(wide);
    if ((INT_PTR)result <= 32) {
        FC_LOGW("ws", "explorer reveal failed for %.128s", path);
        return FC_IO;
    }
    return FC_OK;
#else
    if (!ws_path_exists(path)) return FC_IO;
    bool is_dir = ws_path_is_dir(path);
#if defined(__APPLE__)
    char *argv[4];
    int n = 0;
    argv[n++] = (char *)"open";
    if (open_directory && is_dir) {
        argv[n++] = (char *)path;
    } else {
        argv[n++] = (char *)"-R";
        argv[n++] = (char *)path;
    }
    argv[n] = NULL;
#else
    char parent[FC_PATH_CAP];
    const char *target = path;
    if (!(open_directory && is_dir)) {
        snprintf(parent, sizeof parent, "%s", path);
        size_t len = strlen(parent);
        while (len > 1 && parent[len - 1] == '/') parent[--len] = 0;
        char *slash = strrchr(parent, '/');
        if (!slash) snprintf(parent, sizeof parent, ".");
        else if (slash == parent) parent[1] = 0;
        else *slash = 0;
        target = parent;
    }
    char *argv[3];
    argv[0] = (char *)"xdg-open";
    argv[1] = (char *)target;
    argv[2] = NULL;
#endif
    char output[1024];
    int exit_code = -1, missing = 0;
    fc_result run = fc_process_run(argv[0], argv, NULL, output, sizeof output, 15000,
                                   &exit_code, &missing);
    if (missing) return FC_TOOL_MISSING;
    if (run != FC_OK || exit_code != 0) {
        FC_LOGW("ws", "file manager reveal failed for %.128s: %.200s", path, output);
        return FC_IO;
    }
    return FC_OK;
#endif
}
