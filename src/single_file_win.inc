/* Windows-only implementation included by single_file.c after shared helpers.
   Process execution and fc_wide live in process.c; this file keeps wide-char
   file I/O and the per-build temporary directory handling. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "process.h"
#include "path_utils.h"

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

/* gbk_to_utf8: CP936 → CP_UTF8, otherwise the reverse. Strict: unmappable
   input fails instead of producing '?' placeholders. */
static int fc_transcode(const char *in, size_t in_n, char *out, size_t out_cap,
                        size_t *out_n, int gbk_to_utf8) {
    wchar_t *w = malloc((in_n + 1) * sizeof(wchar_t));
    if (!w) return 0;
    int wn = MultiByteToWideChar(gbk_to_utf8 ? 936 : CP_UTF8, MB_ERR_INVALID_CHARS,
                                 in, (int)in_n, w, (int)in_n);
    if (wn <= 0) { free(w); return 0; }
    int rn = WideCharToMultiByte(gbk_to_utf8 ? CP_UTF8 : 936, WC_NO_BEST_FIT_CHARS,
                                 w, wn, out, (int)out_cap, NULL, NULL);
    free(w);
    if (rn <= 0) return 0;
    *out_n = (size_t)rn;
    return 1;
}

static fc_result win_save_source(const fc_document *doc, const char *path,
                                 const char *bytes, size_t n, int ignore_conflict) {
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
    if (result == FC_OK && doc->has_path && !ignore_conflict) {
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
    }
    if (result == FC_OK && doc->has_path) {
        LARGE_INTEGER zero; zero.QuadPart = 0;
        if (!SetFilePointerEx(h, zero, NULL, FILE_BEGIN) || !SetEndOfFile(h)) result = FC_IO;
    }
    if (result == FC_OK) {
        DWORD wrote = 0;
        if (n && (!WriteFile(h, bytes, (DWORD)n, &wrote, NULL) || wrote != (DWORD)n)) result = FC_IO;
    }
    if (!CloseHandle(h)) result = FC_IO;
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

static fc_result win_build_run(const fc_document *doc, const char *compiler,
                               const fc_build_config *cfg, fc_execution *out, int do_run) {
    if (!fc_build_directory(out->build_dir, sizeof out->build_dir)) return FC_IO;
    char exe[FC_PATH_CAP];
    if (snprintf(exe, sizeof exe, "%s%cprogram.exe", out->build_dir, fc_path_sep()) >= (int)sizeof exe)
        return FC_INVALID;
    char flags_buf[FC_RUN_FLAGS_CAP], libs_buf[FC_RUN_FLAGS_CAP];
    char *tokens[2][80];
    const char *extra = doc->language == FC_C ?
        (cfg ? cfg->extra_cflags : NULL) : (cfg ? cfg->extra_cxxflags : NULL);
    int nflags = split_into(flags_buf, extra, tokens[0], 80);
    int nlibs = split_into(libs_buf, cfg ? cfg->link_libs : NULL, tokens[1], 80);
    char *compile_args[96]; int cargc = 0;
    compile_args[cargc++] = (char *)compiler;
    compile_args[cargc++] = (char *)(doc->language == FC_C ? "-std=c11" : "-std=c++17");
    for (int i = 0; i < nflags; i++) compile_args[cargc++] = tokens[0][i];
    /* 调试档（0005 §10.4，与 POSIX 分支同步）：-g 后写生效；
       -O0 仅在用户没有自带任何 -O* 时补。 */
    if (cfg && cfg->debug) {
        compile_args[cargc++] = (char *)"-g";
        if (!fc_flags_have_opt(extra)) compile_args[cargc++] = (char *)"-O0";
    }
    compile_args[cargc++] = (char *)"-o"; compile_args[cargc++] = exe;
    compile_args[cargc++] = (char *)doc->path;
    for (int i = 0; i < nlibs; i++) compile_args[cargc++] = tokens[1][i];
    compile_args[cargc] = NULL;
    int tool_missing = 0;
    fc_result r = fc_process_run(compiler, compile_args, NULL, NULL, out->build_output,
                                sizeof out->build_output, 10000, &out->compile_exit, &tool_missing);
    /* 0117（批次 D5）：失败清理，成功且 F9 保留；见 single_file.c 同名注释。 */
    if (r != FC_OK) { discard_build_dir(out->build_dir); return r; }
    if (tool_missing) { discard_build_dir(out->build_dir); return FC_TOOL_MISSING; }
    if (out->compile_exit) { discard_build_dir(out->build_dir); return FC_COMPILE_FAILED; }
    if (!do_run) return FC_OK;
    char cwd[FC_PATH_CAP];
    if (cfg && cfg->run_cwd && *cfg->run_cwd) snprintf(cwd, sizeof cwd, "%s", cfg->run_cwd);
    else {
        const char *slash = strrchr(doc->path, '\\');
        const char *other = strrchr(doc->path, '/');
        if (other && (!slash || other > slash)) slash = other;
        if (slash) {
            size_t length = (size_t)(slash - doc->path);
            if (!length) length = 1;
            if (length == 2 && doc->path[1] == ':') length = 3;
            memcpy(cwd, doc->path, length); cwd[length] = 0;
        } else strcpy(cwd, ".");
    }
    char args_buf[FC_RUN_FLAGS_CAP];
    char *rargs[64];
    int nargs = split_into(args_buf, cfg ? cfg->run_args : NULL, rargs, 64);
    char *run_args[66];
    run_args[0] = exe;
    for (int i = 0; i < nargs; i++) run_args[1 + i] = rargs[i];
    run_args[1 + nargs] = NULL;
    r = fc_process_run(exe, run_args, cwd, cfg ? cfg->run_env : NULL, out->run_output,
                      sizeof out->run_output, 10000, &out->run_exit, &tool_missing);
    discard_build_dir(out->build_dir); /* 运行收尾即清理（0117 D5） */
    if (r != FC_OK) return r;
    return out->run_exit ? FC_RUN_FAILED : FC_OK;
}
