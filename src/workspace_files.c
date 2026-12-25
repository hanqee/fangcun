#define _DARWIN_C_SOURCE
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "workspace_files.h"
#include "process.h"
#include "log.h"

/* 名称规则按 Windows 与 POSIX 的公共安全子集校验：拒绝控制字符、跨平台非法
   字符、首尾空格与结尾点，以及 Windows 保留设备名（不区分大小写，含扩展名）。 */
static bool ws_reserved_stem(const char *name, size_t stem) {
    if (stem == 0 || stem > 7) return false;
    char upper[8];
    for (size_t i = 0; i < stem; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        upper[i] = c;
    }
    upper[stem] = 0;
    if (!strcmp(upper, "CON") || !strcmp(upper, "PRN") || !strcmp(upper, "AUX") ||
        !strcmp(upper, "NUL")) return true;
    if (stem == 4 && (!strncmp(upper, "COM", 3) || !strncmp(upper, "LPT", 3)) &&
        upper[3] >= '1' && upper[3] <= '9') return true;
    return false;
}

fc_ws_name_status fc_ws_check_name(const char *name) {
    if (!name || !name[0]) return FC_WS_NAME_EMPTY;
    size_t len = strlen(name);
    if (len > 255) return FC_WS_NAME_TOO_LONG;
    if (!strcmp(name, ".") || !strcmp(name, "..")) return FC_WS_NAME_DOT;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == 0x7f || c == '/' || c == '\\' || c == '<' || c == '>' ||
            c == ':' || c == '"' || c == '|' || c == '?' || c == '*')
            return FC_WS_NAME_INVALID_CHARS;
    }
    if (name[0] == ' ' || name[len - 1] == ' ' || name[len - 1] == '.')
        return FC_WS_NAME_TRAILING;
    size_t stem = 0;
    while (stem < len && name[stem] != '.') stem++;
    while (stem > 0 && name[stem - 1] == ' ') stem--;
    if (ws_reserved_stem(name, stem)) return FC_WS_NAME_RESERVED;
    return FC_WS_NAME_OK;
}

/* 把 parent 与 name 拼成应用内部路径（统一用 '/'）。仅做字符串拼接，越界检查
   由各平台的父目录归属校验完成。 */
static bool ws_join_child(const char *parent, const char *name, char *out, size_t cap) {
    size_t n = strlen(parent);
    while (n > 1 && (parent[n - 1] == '/' || parent[n - 1] == '\\')) n--;
    int written;
    if (n == 1 && (parent[0] == '/' || parent[0] == '\\')) {
        written = snprintf(out, cap, "%c%s", parent[0], name);
    } else {
        written = snprintf(out, cap, "%.*s/%s", (int)n, parent, name);
    }
    return written > 0 && (size_t)written < cap;
}

/* 拆出路径的父目录与最后一段名称。拒绝无父目录的相对单名以及 "."/".."；
   Windows 盘符根目录（如 C:/foo）的父目录规范为 C:/。 */
static bool ws_split_path(const char *path, char *parent, size_t parent_cap,
                          char *base, size_t base_cap) {
    if (!path || !path[0]) return false;
    char tmp[FC_PATH_CAP];
    size_t len = strlen(path);
    if (len >= sizeof tmp) return false;
    memcpy(tmp, path, len + 1);
    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) tmp[--len] = 0;
    size_t sep = len;
    while (sep > 0 && tmp[sep - 1] != '/' && tmp[sep - 1] != '\\') sep--;
    if (sep == 0 || sep >= len) return false;
    size_t blen = len - sep;
    if (blen >= base_cap) return false;
    memcpy(base, tmp + sep, blen + 1);
    if (!strcmp(base, ".") || !strcmp(base, "..")) return false;
    size_t plen = sep - 1;
    if (plen == 0) {
        if (parent_cap < 2) return false;
        parent[0] = tmp[0];
        parent[1] = 0;
    } else if (plen == 2 && tmp[1] == ':') {
        if (parent_cap < 4 || sep < 3) return false;
        memcpy(parent, tmp, 3);
        parent[3] = 0;
    } else {
        if (plen >= parent_cap) return false;
        memcpy(parent, tmp, plen);
        parent[plen] = 0;
    }
    return true;
}

#ifdef _WIN32
static bool ws_attrs_w(const wchar_t *path, DWORD *attrs) {
    DWORD value = GetFileAttributesW(path);
    if (value == INVALID_FILE_ATTRIBUTES) return false;
    if (attrs) *attrs = value;
    return true;
}

static bool ws_attrs(const char *path, DWORD *attrs) {
    wchar_t *wide = fc_wide(path);
    if (!wide) return false;
    bool ok = ws_attrs_w(wide, attrs);
    free(wide);
    return ok;
}

static bool ws_final_wide(const char *path, wchar_t *out, size_t cap) {
    wchar_t *wide = fc_wide(path);
    if (!wide) return false;
    HANDLE h = CreateFileW(wide, FILE_READ_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(wide);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = GetFinalPathNameByHandleW(h, out, (DWORD)cap, VOLUME_NAME_DOS);
    CloseHandle(h);
    return n > 0 && n < (DWORD)cap;
}

/* 在最终路径前缀边界上做大小写不敏感比较，避免 C:\ws 误匹配 C:\ws2。 */
static bool ws_wide_within(const wchar_t *root, const wchar_t *path) {
    size_t rl = wcslen(root);
    while (rl > 0 && (root[rl - 1] == L'\\' || root[rl - 1] == L'/')) rl--;
    if (rl == 0) return false;
    if (_wcsnicmp(root, path, rl) != 0) return false;
    return path[rl] == 0 || path[rl] == L'\\' || path[rl] == L'/';
}

static bool ws_parent_wide(const char *root, const char *parent, wchar_t *root_final,
                           wchar_t *parent_final, size_t cap) {
    DWORD attrs = 0;
    if (!ws_attrs(parent, &attrs) || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) return false;
    if (!ws_final_wide(root, root_final, cap)) return false;
    if (!ws_final_wide(parent, parent_final, cap)) return false;
    return ws_wide_within(root_final, parent_final);
}

static bool ws_join_wide_child(const wchar_t *parent, const wchar_t *name,
                               wchar_t *out, size_t cap) {
    size_t plen = wcslen(parent);
    bool sep = plen > 0 && (parent[plen - 1] == L'\\' || parent[plen - 1] == L'/');
    size_t nlen = wcslen(name);
    size_t need = plen + (sep ? 0 : 1) + nlen + 1;
    if (need > cap) return false;
    memcpy(out, parent, plen * sizeof(wchar_t));
    size_t at = plen;
    if (!sep) out[at++] = L'\\';
    memcpy(out + at, name, (nlen + 1) * sizeof(wchar_t));
    return true;
}

static fc_result ws_remove_wide(const wchar_t *path, int depth) {
    if (depth > 256) return FC_IO;
    DWORD attrs = 0;
    if (!ws_attrs_w(path, &attrs)) return FC_IO;
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
        bool reparse = (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        if (!reparse) {
            size_t len = wcslen(path);
            wchar_t *pattern = malloc((len + 3) * sizeof(wchar_t));
            if (!pattern) return FC_IO;
            memcpy(pattern, path, len * sizeof(wchar_t));
            wcscpy(pattern + len, L"\\*");
            WIN32_FIND_DATAW fd;
            HANDLE find = FindFirstFileW(pattern, &fd);
            free(pattern);
            if (find != INVALID_HANDLE_VALUE) {
                fc_result r = FC_OK;
                do {
                    if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
                    size_t clen = wcslen(fd.cFileName);
                    wchar_t *child = malloc((len + 1 + clen + 1) * sizeof(wchar_t));
                    if (!child) { r = FC_IO; break; }
                    memcpy(child, path, len * sizeof(wchar_t));
                    child[len] = L'\\';
                    memcpy(child + len + 1, fd.cFileName, (clen + 1) * sizeof(wchar_t));
                    r = ws_remove_wide(child, depth + 1);
                    free(child);
                    if (r != FC_OK) break;
                } while (FindNextFileW(find, &fd));
                DWORD last = GetLastError();
                FindClose(find);
                if (r != FC_OK) return r;
                if (last != ERROR_NO_MORE_FILES) return FC_IO;
            } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
                return FC_IO;
            }
        }
        if (!reparse && (attrs & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                                  FILE_ATTRIBUTE_SYSTEM)))
            SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
        return RemoveDirectoryW(path) ? FC_OK : FC_IO;
    }
    if (attrs & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
        SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    return DeleteFileW(path) ? FC_OK : FC_IO;
}

static fc_result ws_create_win(const char *root, const char *parent, const char *name,
                               bool dir, char *out_path, size_t out_cap) {
    char built[FC_PATH_CAP];
    if (!ws_join_child(parent, name, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    wchar_t root_final[FC_PATH_CAP], parent_final[FC_PATH_CAP], target[FC_PATH_CAP];
    if (!ws_parent_wide(root, parent, root_final, parent_final, FC_PATH_CAP))
        return FC_INVALID;
    wchar_t *name_w = fc_wide(name);
    if (!name_w) return FC_INVALID;
    if (!ws_join_wide_child(parent_final, name_w, target, FC_PATH_CAP)) {
        free(name_w);
        return FC_INVALID;
    }
    free(name_w);
    fc_result r = FC_OK;
    if (dir) {
        if (!CreateDirectoryW(target, NULL)) {
            DWORD err = GetLastError();
            r = (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS) ? FC_CONFLICT : FC_IO;
        }
    } else {
        HANDLE h = CreateFileW(target, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            r = (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS) ? FC_CONFLICT : FC_IO;
        } else {
            CloseHandle(h);
        }
    }
    if (r == FC_OK) snprintf(out_path, out_cap, "%s", built);
    return r;
}

static fc_result ws_rename_win(const char *root, const char *path, const char *new_name,
                               char *out_path, size_t out_cap) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP], built[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    if (!ws_join_child(parent, new_name, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    wchar_t root_final[FC_PATH_CAP], parent_final[FC_PATH_CAP];
    wchar_t *src_final = NULL, *base_w = NULL, *name_w = NULL;
    wchar_t old_w[FC_PATH_CAP], new_w[FC_PATH_CAP];
    fc_result r = FC_INVALID;
    if (!ws_parent_wide(root, parent, root_final, parent_final, FC_PATH_CAP)) goto done_rename;
    src_final = malloc(FC_PATH_CAP * sizeof(wchar_t));
    if (!src_final) { r = FC_IO; goto done_rename; }
    if (!ws_final_wide(path, src_final, FC_PATH_CAP)) { r = FC_IO; goto done_rename; }
    if (!ws_wide_within(root_final, src_final) ||
        _wcsicmp(root_final, src_final) == 0) {
        r = FC_INVALID;
        goto done_rename;
    }
    base_w = fc_wide(base);
    name_w = fc_wide(new_name);
    if (!base_w || !name_w) goto done_rename;
    if (!ws_join_wide_child(parent_final, base_w, old_w, FC_PATH_CAP) ||
        !ws_join_wide_child(parent_final, name_w, new_w, FC_PATH_CAP))
        goto done_rename;
    DWORD src_attrs = 0;
    if (!ws_attrs_w(old_w, &src_attrs)) { r = FC_IO; goto done_rename; }
    if (!wcscmp(base_w, name_w)) {
        snprintf(out_path, out_cap, "%s", built);
        r = FC_OK;
        goto done_rename;
    }
    DWORD dst_attrs = 0;
    if (ws_attrs_w(new_w, &dst_attrs)) {
        bool same = false;
        if (_wcsicmp(base_w, name_w) == 0) {
            wchar_t dst_final[FC_PATH_CAP];
            same = ws_final_wide(built, dst_final, FC_PATH_CAP) &&
                   _wcsicmp(dst_final, src_final) == 0;
        }
        if (!same) {
            r = FC_CONFLICT;
            goto done_rename;
        }
    }
    if (!MoveFileExW(old_w, new_w, 0)) {
        DWORD err = GetLastError();
        r = (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS ||
             err == ERROR_ACCESS_DENIED) ? FC_CONFLICT : FC_IO;
        if (err == ERROR_ACCESS_DENIED) {
            DWORD probe = 0;
            if (!ws_attrs_w(new_w, &probe)) r = FC_IO;
        }
        goto done_rename;
    }
    snprintf(out_path, out_cap, "%s", built);
    r = FC_OK;
done_rename:
    free(base_w);
    free(name_w);
    free(src_final);
    return r;
}

static fc_result ws_move_win(const char *root, const char *path, const char *dest_dir,
                             char *out_path, size_t out_cap) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP], built[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    if (!ws_join_child(dest_dir, base, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    wchar_t root_final[FC_PATH_CAP], parent_final[FC_PATH_CAP], dest_final[FC_PATH_CAP];
    wchar_t *src_final = NULL, *base_w = NULL;
    wchar_t old_w[FC_PATH_CAP], new_w[FC_PATH_CAP];
    fc_result r = FC_INVALID;
    if (!ws_parent_wide(root, parent, root_final, parent_final, FC_PATH_CAP)) goto done_move;
    if (!ws_parent_wide(root, dest_dir, root_final, dest_final, FC_PATH_CAP)) goto done_move;
    src_final = malloc(FC_PATH_CAP * sizeof(wchar_t));
    if (!src_final) { r = FC_IO; goto done_move; }
    if (!ws_final_wide(path, src_final, FC_PATH_CAP)) { r = FC_IO; goto done_move; }
    if (!ws_wide_within(root_final, src_final) ||
        _wcsicmp(root_final, src_final) == 0) {
        r = FC_INVALID;
        goto done_move;
    }
    base_w = fc_wide(base);
    if (!base_w) goto done_move;
    if (!ws_join_wide_child(parent_final, base_w, old_w, FC_PATH_CAP) ||
        !ws_join_wide_child(dest_final, base_w, new_w, FC_PATH_CAP))
        goto done_move;
    DWORD src_attrs = 0;
    if (!ws_attrs_w(old_w, &src_attrs)) { r = FC_IO; goto done_move; }
    if (_wcsicmp(parent_final, dest_final) == 0) {
        snprintf(out_path, out_cap, "%s", built);   /* 同目录移动视为无操作 */
        r = FC_OK;
        goto done_move;
    }
    if ((src_attrs & FILE_ATTRIBUTE_DIRECTORY) &&
        (_wcsicmp(src_final, dest_final) == 0 || ws_wide_within(src_final, dest_final))) {
        r = FC_INVALID;                              /* 目录不能移入自身子目录 */
        goto done_move;
    }
    DWORD dst_attrs = 0;
    if (ws_attrs_w(new_w, &dst_attrs)) { r = FC_CONFLICT; goto done_move; }
    /* MOVEFILE_COPY_ALLOWED：跨卷时系统复制后删除源，不同于改名的同卷限制。 */
    if (!MoveFileExW(old_w, new_w, MOVEFILE_COPY_ALLOWED)) {
        DWORD err = GetLastError();
        r = (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS) ? FC_CONFLICT : FC_IO;
        goto done_move;
    }
    snprintf(out_path, out_cap, "%s", built);
    r = FC_OK;
done_move:
    free(base_w);
    free(src_final);
    return r;
}

static fc_result ws_delete_win(const char *root, const char *path) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    wchar_t root_final[FC_PATH_CAP], parent_final[FC_PATH_CAP], target[FC_PATH_CAP];
    if (!ws_parent_wide(root, parent, root_final, parent_final, FC_PATH_CAP))
        return FC_INVALID;
    wchar_t *base_w = fc_wide(base);
    if (!base_w) return FC_INVALID;
    bool ok = ws_join_wide_child(parent_final, base_w, target, FC_PATH_CAP);
    free(base_w);
    if (!ok) return FC_INVALID;
    DWORD attrs = 0;
    if (!ws_attrs_w(target, &attrs)) return FC_IO;
    return ws_remove_wide(target, 0);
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

static bool ws_canonical(const char *path, char *out, size_t cap, bool require_dir) {
    char buf[FC_PATH_CAP];
    if (!path || !path[0] || !realpath(path, buf)) return false;
    size_t len = strlen(buf);
    while (len > 1 && buf[len - 1] == '/') buf[--len] = 0;
    if (require_dir) {
        struct stat st;
        if (stat(buf, &st) || !S_ISDIR(st.st_mode)) return false;
    }
    if (!out || len >= cap) return false;
    memcpy(out, buf, len + 1);
    return true;
}

static bool ws_within_root(const char *root, const char *path) {
    size_t rl = strlen(root);
    if (rl == 1 && root[0] == '/') return path[0] == '/';
    if (strncmp(path, root, rl) != 0) return false;
    return path[rl] == 0 || path[rl] == '/';
}

static bool ws_resolve_parent(const char *root, const char *parent, char *root_real,
                              char *parent_real, size_t cap) {
    if (!root || !root[0] || !parent || !parent[0]) return false;
    if (!ws_canonical(root, root_real, cap, true)) return false;
    if (!ws_canonical(parent, parent_real, cap, true)) return false;
    return ws_within_root(root_real, parent_real);
}

static fc_result ws_create_posix(const char *root, const char *parent, const char *name,
                                 bool dir, char *out_path, size_t out_cap) {
    char built[FC_PATH_CAP];
    if (!ws_join_child(parent, name, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    char root_real[FC_PATH_CAP], parent_real[FC_PATH_CAP];
    if (!ws_resolve_parent(root, parent, root_real, parent_real, FC_PATH_CAP))
        return FC_INVALID;
    int pfd = open(parent, O_RDONLY | O_DIRECTORY);
    if (pfd < 0) return FC_IO;
    fc_result r = FC_OK;
    if (dir) {
        if (mkdirat(pfd, name, 0777) != 0)
            r = errno == EEXIST ? FC_CONFLICT : FC_IO;
    } else {
        int fd = openat(pfd, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0666);
        if (fd < 0) r = errno == EEXIST ? FC_CONFLICT : FC_IO;
        else close(fd);
    }
    close(pfd);
    if (r == FC_OK) snprintf(out_path, out_cap, "%s", built);
    return r;
}

static fc_result ws_rename_posix(const char *root, const char *path, const char *new_name,
                                 char *out_path, size_t out_cap) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP], built[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    if (!ws_join_child(parent, new_name, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    char root_real[FC_PATH_CAP], parent_real[FC_PATH_CAP], src_real[FC_PATH_CAP];
    if (!ws_resolve_parent(root, parent, root_real, parent_real, FC_PATH_CAP))
        return FC_INVALID;
    /* 拒绝指向工作区外的符号链接；目标条目本身仍在父目录内按链接项更名。 */
    if (!ws_canonical(path, src_real, sizeof src_real, false)) return FC_IO;
    if (!ws_within_root(root_real, src_real) || !strcmp(root_real, src_real))
        return FC_INVALID;
    int pfd = open(parent, O_RDONLY | O_DIRECTORY);
    if (pfd < 0) return FC_IO;
    struct stat src_st, dst_st;
    if (fstatat(pfd, base, &src_st, AT_SYMLINK_NOFOLLOW) != 0) {
        close(pfd);
        return FC_IO;
    }
    fc_result r = FC_OK;
    if (!strcmp(base, new_name)) {
        snprintf(out_path, out_cap, "%s", built);
        close(pfd);
        return FC_OK;
    }
    bool target_exists = fstatat(pfd, new_name, &dst_st, AT_SYMLINK_NOFOLLOW) == 0;
    if (target_exists &&
        !(src_st.st_dev == dst_st.st_dev && src_st.st_ino == dst_st.st_ino)) {
        r = FC_CONFLICT;
    } else if (renameat(pfd, base, pfd, new_name) != 0) {
        int err = errno;
        r = (err == EEXIST || err == ENOTEMPTY) ? FC_CONFLICT : FC_IO;
    }
    close(pfd);
    if (r == FC_OK) snprintf(out_path, out_cap, "%s", built);
    return r;
}

static fc_result ws_move_posix(const char *root, const char *path, const char *dest_dir,
                               char *out_path, size_t out_cap) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP], built[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    if (!ws_join_child(dest_dir, base, built, sizeof built)) return FC_INVALID;
    if (!out_path || out_cap == 0 || strlen(built) >= out_cap) return FC_INVALID;
    char root_real[FC_PATH_CAP], parent_real[FC_PATH_CAP], src_real[FC_PATH_CAP];
    if (!ws_resolve_parent(root, parent, root_real, parent_real, FC_PATH_CAP))
        return FC_INVALID;
    /* 拒绝指向工作区外的符号链接；链接项本身仍可移动。 */
    if (!ws_canonical(path, src_real, sizeof src_real, false)) return FC_IO;
    if (!ws_within_root(root_real, src_real) || !strcmp(root_real, src_real))
        return FC_INVALID;
    char dest_real[FC_PATH_CAP];
    if (!ws_canonical(dest_dir, dest_real, sizeof dest_real, true)) return FC_INVALID;
    if (!ws_within_root(root_real, dest_real) || !strcmp(dest_real, src_real))
        return FC_INVALID;
    int srcfd = open(parent, O_RDONLY | O_DIRECTORY);
    if (srcfd < 0) return FC_IO;
    int dstfd = open(dest_dir, O_RDONLY | O_DIRECTORY);
    if (dstfd < 0) { close(srcfd); return FC_IO; }
    struct stat src_st, dst_st;
    fc_result r = FC_OK;
    if (fstatat(srcfd, base, &src_st, AT_SYMLINK_NOFOLLOW) != 0) {
        r = FC_IO;
    } else if (!strcmp(parent_real, dest_real)) {
        r = FC_OK;                                   /* 同目录移动视为无操作 */
    } else if (S_ISDIR(src_st.st_mode) && ws_within_root(src_real, dest_real)) {
        r = FC_INVALID;                              /* 目录不能移入自身子目录 */
    } else if (fstatat(dstfd, base, &dst_st, AT_SYMLINK_NOFOLLOW) == 0) {
        r = FC_CONFLICT;                             /* 目标目录已有同名条目 */
    } else if (renameat(srcfd, base, dstfd, base) != 0) {
        int err = errno;
        /* EXDEV（跨卷）按 FC_IO 报告，不做复制回退。 */
        r = (err == EEXIST || err == ENOTEMPTY) ? FC_CONFLICT : FC_IO;
    }
    close(srcfd);
    close(dstfd);
    if (r == FC_OK) snprintf(out_path, out_cap, "%s", built);
    return r;
}

static fc_result ws_remove_entry(int parent_fd, const char *name, int depth) {
    if (depth > 256) return FC_IO;
    struct stat st;
    if (fstatat(parent_fd, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return FC_IO;
    if (S_ISDIR(st.st_mode)) {
        /* O_NOFOLLOW 防止在 fstatat 与 openat 之间被替换为符号链接而逃出。 */
        int fd = openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (fd < 0) return FC_IO;
        DIR *dir = fdopendir(fd);
        if (!dir) { close(fd); return FC_IO; }
        fc_result r = FC_OK;
        struct dirent *de;
        while ((de = readdir(dir))) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            r = ws_remove_entry(dirfd(dir), de->d_name, depth + 1);
            if (r != FC_OK) break;
        }
        closedir(dir);
        if (r != FC_OK) return r;
        return unlinkat(parent_fd, name, AT_REMOVEDIR) == 0 ? FC_OK : FC_IO;
    }
    /* 文件与符号链接都只删除目录项本身，不跟随链接。 */
    return unlinkat(parent_fd, name, 0) == 0 ? FC_OK : FC_IO;
}

static fc_result ws_delete_posix(const char *root, const char *path) {
    char parent[FC_PATH_CAP], base[FC_PATH_CAP];
    if (!ws_split_path(path, parent, sizeof parent, base, sizeof base)) return FC_INVALID;
    char root_real[FC_PATH_CAP], parent_real[FC_PATH_CAP];
    if (!ws_resolve_parent(root, parent, root_real, parent_real, FC_PATH_CAP))
        return FC_INVALID;
    int pfd = open(parent, O_RDONLY | O_DIRECTORY);
    if (pfd < 0) return FC_IO;
    fc_result r = ws_remove_entry(pfd, base, 0);
    close(pfd);
    return r;
}
#endif

bool fc_ws_exists(const char *path) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    return ws_attrs(path, NULL);
#else
    struct stat st;
    return lstat(path, &st) == 0;
#endif
}

bool fc_ws_is_dir(const char *path) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    DWORD attrs = 0;
    return ws_attrs(path, &attrs) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

fc_result fc_ws_create_file(const char *root, const char *parent, const char *name,
                            char *out_path, size_t out_cap) {
    if (!root || !root[0] || !parent || !parent[0] ||
        fc_ws_check_name(name) != FC_WS_NAME_OK) return FC_INVALID;
#ifdef _WIN32
    return ws_create_win(root, parent, name, false, out_path, out_cap);
#else
    return ws_create_posix(root, parent, name, false, out_path, out_cap);
#endif
}

fc_result fc_ws_create_folder(const char *root, const char *parent, const char *name,
                              char *out_path, size_t out_cap) {
    if (!root || !root[0] || !parent || !parent[0] ||
        fc_ws_check_name(name) != FC_WS_NAME_OK) return FC_INVALID;
#ifdef _WIN32
    return ws_create_win(root, parent, name, true, out_path, out_cap);
#else
    return ws_create_posix(root, parent, name, true, out_path, out_cap);
#endif
}

fc_result fc_ws_rename(const char *root, const char *path, const char *new_name,
                       char *out_path, size_t out_cap) {
    if (fc_ws_check_name(new_name) != FC_WS_NAME_OK) return FC_INVALID;
#ifdef _WIN32
    return ws_rename_win(root, path, new_name, out_path, out_cap);
#else
    return ws_rename_posix(root, path, new_name, out_path, out_cap);
#endif
}

fc_result fc_ws_move(const char *root, const char *path, const char *dest_dir,
                     char *out_path, size_t out_cap) {
    if (!root || !root[0] || !path || !path[0] || !dest_dir || !dest_dir[0])
        return FC_INVALID;
#ifdef _WIN32
    return ws_move_win(root, path, dest_dir, out_path, out_cap);
#else
    return ws_move_posix(root, path, dest_dir, out_path, out_cap);
#endif
}

fc_result fc_ws_delete(const char *root, const char *path) {
#ifdef _WIN32
    return ws_delete_win(root, path);
#else
    return ws_delete_posix(root, path);
#endif
}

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
    fc_result run = fc_process_run(argv[0], argv, NULL, NULL, output, sizeof output, 15000,
                                   &exit_code, &missing);
    if (missing) return FC_TOOL_MISSING;
    if (run != FC_OK || exit_code != 0) {
        FC_LOGW("ws", "file manager reveal failed for %.128s: %.200s", path, output);
        return FC_IO;
    }
    return FC_OK;
#endif
}
