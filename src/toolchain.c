#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "toolchain.h"
#include "process.h"
#include "log.h"
#include "path_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <windows.h>
#endif

#define FC_DIRS_MAX 256

typedef struct { const char *dir; fc_kit_origin origin; } fc_dir;

/* The Fangcun install directory: the directory of the running executable.
   Configuration and user data live under here (config/, user/) so nothing is
   written outside the install directory. */
int fc_install_dir(char *out, size_t cap) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    DWORD n = GetModuleFileNameW(NULL, wide, FC_PATH_CAP);
    if (!n || n >= FC_PATH_CAP) return 0;
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL);
    if (!size) return 0;
#else
    char path[FC_PATH_CAP];
    uint32_t n = sizeof path;
    if (_NSGetExecutablePath(path, &n) || strlen(path) >= cap) return 0;
    memcpy(out, path, strlen(path) + 1);
#endif
    char *slash = strrchr(out, '/'), *back = strrchr(out, '\\');
    if (back && (!slash || back > slash)) slash = back;
    if (!slash) return 0;
    slash[1] = 0;
    return 1;
}

/* The bundled convention: <install directory>/compilers.
   Packagers and users drop unpacked toolchains here so they are discovered
   without configuration. */
int fc_toolchain_bundled_root(char *out, size_t cap) {
    char dir[FC_PATH_CAP];
    if (!fc_install_dir(dir, sizeof dir)) return 0;
    size_t used = strlen(dir);
    if (used + sizeof "compilers" > cap) return 0;
    memcpy(dir + used, "compilers", sizeof "compilers");
    memcpy(out, dir, used + sizeof "compilers");
    return 1;
}

#ifdef _WIN32
#define EXE_SUFFIX ".exe"
#else
#define EXE_SUFFIX ""
#endif

/* Locations that RedPanda-style installs use but that are often missing from
   PATH (reference only; interaction idea, no code taken). */
static const char *const platform_dirs[] = {
#ifdef _WIN32
    "C:\\mingw64\\bin", "C:\\msys64\\mingw64\\bin", "C:\\msys64\\ucrt64\\bin",
    "C:\\TDM-GCC-64\\bin", "C:\\Strawberry\\c\\bin", "C:\\cygwin64\\bin",
    "C:\\Program Files\\LLVM\\bin", "C:\\Program Files\\CMake\\bin",
    "C:\\Program Files\\Git\\cmd", "C:\\Program Files (x86)\\Git\\cmd"
#elif defined(__APPLE__)
    "/usr/bin", "/usr/local/bin", "/opt/homebrew/bin",
    "/Library/Developer/CommandLineTools/usr/bin"
#else
    "/usr/bin", "/usr/local/bin"
#endif
};

typedef struct { const char *cc, *cxx; } family_names;

static const family_names families[] = {
    { "gcc", "g++" },
    { "clang", "clang++" },
    { "cc", "c++" }
};

static int absolute_dir(const char *dir) {
#ifdef _WIN32
    return dir[0] == '\\' || (dir[0] && dir[1] == ':');
#else
    return dir[0] == '/';
#endif
}

static void add_dir(fc_dir dirs[], int *count, const char *dir, size_t len, fc_kit_origin origin) {
    if (!len || len >= FC_PATH_CAP) return;
    /* 0116（批次 C4）：容量满的静默丢弃改为留痕，否则目录多到越界时
       用户只看到"检测不到工具链"。 */
    if (*count >= FC_DIRS_MAX) {
        FC_LOGW("toolchain", "search dir limit reached (%d); ignoring %.128s",
                FC_DIRS_MAX, dir);
        return;
    }
    /* Skip the trailing separator so identical directories compare equal. */
    while (len && (dir[len - 1] == '/' || dir[len - 1] == '\\')) len--;
    if (!len) len = 1;
    for (int i = 0; i < *count; i++) {
        size_t known = strlen(dirs[i].dir);
        if (known == len && !strncmp(dirs[i].dir, dir, len)) return;
    }
    char *copy = malloc(len + 1);
    if (!copy) return;
    memcpy(copy, dir, len);
    copy[len] = 0;
    dirs[(*count)++] = (fc_dir){ copy, origin };
}

static void collect_dirs(fc_dir dirs[], int *count) {
    /* Callers seed the list (extra roots first) before adding PATH and the
       common install locations; add_dir de-duplicates. PATH and the common
       locations are always "system" origin. */
    const char *path = getenv("PATH");
    if (path) {
        const char *sep = strchr(path, ';') ? ";" : ":"; /* Windows-style PATH */
        size_t sep_len = strlen(sep);
        const char *p = path;
        for (;;) {
            const char *next = strstr(p, sep);
            size_t len = next ? (size_t)(next - p) : strlen(p);
            if (absolute_dir(p)) add_dir(dirs, count, p, len, FC_KIT_SYSTEM);
            if (!next) break;
            p = next + sep_len;
        }
    }
    for (size_t i = 0; i < sizeof platform_dirs / sizeof platform_dirs[0]; i++)
        add_dir(dirs, count, platform_dirs[i], strlen(platform_dirs[i]), FC_KIT_SYSTEM);
}

static void free_dirs(const fc_dir dirs[], int count) {
    for (int i = 0; i < count; i++) free((void *)dirs[i].dir);
}

static int join_tool_path(char *out, size_t cap, const char *dir, const char *name) {
    size_t len = strlen(dir);
    const char *sep = (dir[len - 1] == '/' || dir[len - 1] == '\\') ? "" :
                      (strchr(dir, '\\') ? "\\" : "/");
    int n = snprintf(out, cap, "%s%s%s" EXE_SUFFIX, dir, sep, name);
    return n > 0 && (size_t)n < cap;
}

static int tool_exists(const char *path) {
#ifdef _WIN32
    wchar_t *wide = fc_wide(path);
    if (!wide) return 0;
    DWORD attr = GetFileAttributesW(wide);
    free(wide);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode) && !access(path, X_OK);
#endif
}

/* Runs `<path> --version`; keeps the first line as the version banner and the
   first `Target: ` line (clang-style banners) as the target. A compiler that
   cannot answer within the timeout is not reported as usable. */
static int probe_version(const char *path, char *version, size_t cap,
                         char *target, size_t target_cap) {
    char output[512];
    char *args[] = { (char *)path, (char *)"--version", NULL };
    int code = -1, missing = 0;
    if (fc_process_run(path, args, NULL, NULL, output, sizeof output, 3000, &code, &missing) != FC_OK)
        return 0;
    if (missing || code != 0) return 0;
    size_t len = strcspn(output, "\n");
    if (len >= cap) len = cap - 1;
    while (len && (output[len - 1] == '\r' || output[len - 1] == ' ')) len--;
    memcpy(version, output, len);
    version[len] = 0;
    if (target && target_cap) {
        /* The target line distinguishes cross compilers that share one clang
           version number but answer for different triples. */
        const char *t = NULL;
        for (const char *p = output; (p = strstr(p, "\nTarget: ")); p++) t = p + 9;
        if (!t && strstr(output, "Target: ") == output) t = output + 8;
        if (t) {
            size_t tn = strcspn(t, "\n");
            if (tn >= target_cap) tn = target_cap - 1;
            while (tn && (t[tn - 1] == '\r' || t[tn - 1] == ' ')) tn--;
            memcpy(target, t, tn);
            target[tn] = 0;
        } else target[0] = 0;
    }
    return len > 0;
}

/* ASCII case-insensitive search; every relevant banner is plain ASCII. */
static const char *find_ci(const char *haystack, const char *needle) {
    size_t n = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < n && p[i]) {
            char a = p[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
            if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
            if (a != b) break;
            i++;
        }
        if (i == n) return p;
    }
    return NULL;
}

/* The banner, not the executable name, decides the family: /usr/bin/gcc on
   macOS is a clang shim and must show up as Clang. */
static const char *family_of(const char *version) {
    if (find_ci(version, "clang")) return "Clang";
    return "GCC";
}

/* Candidate C-compiler name list for one prefix: clang before gcc when both
   exist under the same target triple (llvm-mingw keeps both spellings). */
static const char *const cc_endings[] = { "-clang", "-gcc" };
static const char *const cxx_endings[] = { "-clang++", "-g++" };

static int ends_with(const char *s, const char *suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return n > m && !strcmp(s + n - m, suffix);
}

/* Lists one directory's cross-compiler names (no "." / ".."), "*.exe" stripped
   on Windows. Listing every entry would truncate arbitrarily — the OS entry
   order is a hash order on macOS — so only names shaped like a C compiler
   (<triple>-clang / <triple>-gcc) are kept; returns how many were stored. */
static int list_compiler_names(const char *dir, char names[][96], int max) {
    int count = 0;
#ifdef _WIN32
    char pattern[FC_PATH_CAP];
    size_t len = strlen(dir);
    if (len + 3 >= sizeof pattern) return 0;
    memcpy(pattern, dir, len);
    memcpy(pattern + len, "\\*", 3);
    wchar_t *wide = fc_wide(pattern);
    if (!wide) return 0;
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(wide, &fd);
    free(wide);
    if (find == INVALID_HANDLE_VALUE) return 0;
    do {
        if (fd.cFileName[0] == L'.') continue;
        char utf8[128];
        if (!WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, utf8, sizeof utf8, NULL, NULL))
            continue;
        size_t n = strlen(utf8);
        if (n > 5 && !_stricmp(utf8 + n - 4, ".exe")) utf8[n -= 4] = 0;
        if (!ends_with(utf8, cc_endings[0]) && !ends_with(utf8, cc_endings[1])) continue;
        if (n >= 96 || count >= max) continue;
        memcpy(names[count++], utf8, n + 1);
    } while (FindNextFileW(find, &fd));
    FindClose(find);
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)) && count < max) {
        if (e->d_name[0] == '.') continue;
        size_t n = strlen(e->d_name);
        if (n >= 96) continue;
        if (!ends_with(e->d_name, cc_endings[0]) && !ends_with(e->d_name, cc_endings[1])) continue;
        memcpy(names[count++], e->d_name, n + 1);
    }
    closedir(d);
#endif
    return count;
}

static int join_prefixed(char *out, size_t cap, const char *dir, const char *prefix, const char *ending) {
    char name[128];
    if (snprintf(name, sizeof name, "%s%s%s", prefix, ending, EXE_SUFFIX) >= (int)sizeof name) return 0;
    return join_tool_path(out, cap, dir, name);
}


/* Distinct target-triple prefixes found among the names, sorted so the suite
   list is stable across runs. */
typedef struct { char prefix[80]; int clang, gcc; } fc_prefix;

static int by_prefix(const void *a, const void *b) {
    return strcmp(((const fc_prefix *)a)->prefix, ((const fc_prefix *)b)->prefix);
}

static int collect_prefixes(char names[][96], int name_count, fc_prefix *out, int max) {
    int count = 0;
    for (int i = 0; i < name_count && count < max; i++) {
        const char *name = names[i];
        const char *ending = NULL;
        int clang = 0;
        if (ends_with(name, cc_endings[0])) { ending = cc_endings[0]; clang = 1; }
        else if (ends_with(name, cc_endings[1])) ending = cc_endings[1];
        if (!ending) continue;
        size_t plen = (size_t)(strlen(name) - strlen(ending));
        int found = -1;
        for (int k = 0; k < count; k++)
            if (strlen(out[k].prefix) == plen && !strncmp(out[k].prefix, name, plen)) { found = k; break; }
        if (found < 0) {
            memcpy(out[count].prefix, name, plen);
            out[count].prefix[plen] = 0;
            out[count].clang = out[count].gcc = 0;
            found = count++;
        }
        if (clang) out[found].clang = 1;
        else out[found].gcc = 1;
    }
    qsort(out, count, sizeof *out, by_prefix);
    return count;
}

/* One scanned directory keeps at most this many banners for deduplication. */
#define FC_BANNERS_MAX 12

typedef struct {
    char family[8];
    char version[FC_TOOL_VERSION_MAX];
    char target[FC_TOOL_TARGET_MAX];
} fc_banner;

static int banner_known(const fc_banner *banners, int n, const char *family,
                        const char *version, const char *target) {
    for (int i = 0; i < n; i++)
        if (!strcmp(banners[i].family, family) && !strcmp(banners[i].version, version) &&
            !strcmp(banners[i].target, target)) return 1;
    return 0;
}

/* The make beside a suite's C compiler: MinGW-w64 ships mingw32-make, MSYS
   ships make, POSIX systems make/gmake. Existence alone is enough — CMake
   validates usability at configure time. */
static void find_make(const char *cc_path, char *out, size_t cap) {
    out[0] = 0;
    char dir[FC_PATH_CAP];
    size_t len = strlen(cc_path);
    if (len >= sizeof dir) return;
    memcpy(dir, cc_path, len + 1);
    char *sep = strrchr(dir, '/'), *back = strrchr(dir, '\\');
    if (back && (!sep || back > sep)) sep = back;
    if (!sep || sep == dir) return;
    *sep = 0;
#ifdef _WIN32
    static const char *const names[] = { "mingw32-make", "make" };
#else
    static const char *const names[] = { "make", "gmake" };
#endif
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        char cand[FC_PATH_CAP];
        if (join_tool_path(cand, sizeof cand, dir, names[i]) && tool_exists(cand)) {
            snprintf(out, cap, "%s", cand);
            return;
        }
    }
}

/* A companion tool beside the suite's C compiler (dir derived from cc_path). */
static void find_companion(const char *cc_path, const char *name, char *out, size_t cap) {
    out[0] = 0;
    char dir[FC_PATH_CAP];
    size_t len = strlen(cc_path);
    if (len >= sizeof dir) return;
    memcpy(dir, cc_path, len + 1);
    char *sep = strrchr(dir, '/'), *back = strrchr(dir, '\\');
    if (back && (!sep || back > sep)) sep = back;
    if (!sep || sep == dir) return;
    *sep = 0;
    char cand[FC_PATH_CAP];
    if (join_tool_path(cand, sizeof cand, dir, name) && tool_exists(cand))
        snprintf(out, cap, "%s", cand);
}

/* The kit root: a "<something>/bin" scan directory reports its parent, so a
   dropped-in mingw64/ tree is addressed by its root, not by the bin dir. */
static void kit_root(const char *dir, char *out, size_t cap) {
    size_t len = strlen(dir);
    while (len && (dir[len - 1] == '/' || dir[len - 1] == '\\')) len--;
    const char *last = dir + len;
    while (last > dir && last[-1] != '/' && last[-1] != '\\') last--;
    size_t blen = (size_t)(dir + len - last);
    char bname[8];
    if (blen >= sizeof bname) { snprintf(out, cap, "%.*s", (int)len, dir); return; }
    memcpy(bname, last, blen);
    bname[blen] = 0;
    int is_bin = blen == 3 && find_ci(bname, "bin") == bname;
    if (is_bin) {
        /* strip the bin component */
        size_t cut = len - blen;
        while (cut && (dir[cut - 1] == '/' || dir[cut - 1] == '\\')) cut--;
        if (snprintf(out, cap, "%.*s", (int)cut, dir) >= (int)cap) out[cap - 1] = 0;
        if (!out[0]) snprintf(out, cap, "%.*s", (int)len, dir);
    } else {
        snprintf(out, cap, "%.*s", (int)len, dir);
    }
}

static void add_suite(fc_toolchains *out, const char *dir, fc_kit_origin origin,
                      const char *cc_path, const char *version,
                      const char *target, const char *cxx_path) {
    fc_kit *kit = &out->kits[out->count++];
    snprintf(kit->family, sizeof kit->family, "%s", family_of(version));
    snprintf(kit->version, sizeof kit->version, "%s", version);
    snprintf(kit->target, sizeof kit->target, "%s", target);
    snprintf(kit->cc, sizeof kit->cc, "%s", cc_path);
    if (cxx_path) snprintf(kit->cxx, sizeof kit->cxx, "%s", cxx_path);
    else kit->cxx[0] = 0;
    find_make(cc_path, kit->make, sizeof kit->make);
    find_companion(cc_path, "ninja", kit->ninja, sizeof kit->ninja);
    find_companion(cc_path, "gdb", kit->gdb, sizeof kit->gdb);
    kit_root(dir, kit->root, sizeof kit->root);
    kit->origin = origin;
    kit->probe_state = FC_KIT_PROBE_OK; /* the banner probe just succeeded */
    fc_kit_refresh(kit);
}

static void add_banner(fc_banner *banners, int *n, const char *family,
                       const char *version, const char *target) {
    if (*n >= FC_BANNERS_MAX) return;
    snprintf(banners[*n].family, sizeof banners[*n].family, "%s", family);
    snprintf(banners[*n].version, sizeof banners[*n].version, "%s", version);
    snprintf(banners[*n].target, sizeof banners[*n].target, "%s", target);
    (*n)++;
}

/* Scans one directory: the unprefixed families first, then every prefixed
   cross compiler. A banner already seen in this directory is skipped, which
   folds both the macOS gcc-shims and an MSYS2 directory's gcc.exe +
   x86_64-w64-mingw32-gcc.exe pair into one suite while keeping llvm-mingw's
   per-target triples apart (their Target lines differ). */
static void scan_dir(const char *dir, fc_kit_origin origin, fc_toolchains *out) {
    fc_banner banners[FC_BANNERS_MAX];
    int banner_count = 0;
    for (size_t f = 0; f < sizeof families / sizeof families[0] && out->count < FC_SUITES_MAX; f++) {
        char cc[FC_PATH_CAP];
        if (!join_tool_path(cc, sizeof cc, dir, families[f].cc) || !tool_exists(cc)) continue;
        char version[FC_TOOL_VERSION_MAX], target[FC_TOOL_TARGET_MAX];
        if (!probe_version(cc, version, sizeof version, target, sizeof target)) continue;
        if (banner_known(banners, banner_count, family_of(version), version, target)) continue;
        add_banner(banners, &banner_count, family_of(version), version, target);
        char cxx[FC_PATH_CAP];
        const char *cxx_path = NULL;
        if (join_tool_path(cxx, sizeof cxx, dir, families[f].cxx) && tool_exists(cxx))
            cxx_path = cxx;
        add_suite(out, dir, origin, cc, version, target, cxx_path);
    }
    char names[128][96];
    int name_count = list_compiler_names(dir, names, 128);
    fc_prefix prefixes[64];
    int prefix_count = collect_prefixes(names, name_count, prefixes, 64);
    for (int p = 0; p < prefix_count && out->count < FC_SUITES_MAX; p++) {
        char cc[FC_PATH_CAP], version[FC_TOOL_VERSION_MAX], target[FC_TOOL_TARGET_MAX];
        int probed = 0;
        for (size_t k = 0; k < sizeof cc_endings / sizeof cc_endings[0] && !probed; k++) {
            if (k == 0 && !prefixes[p].clang) continue;
            if (k == 1 && !prefixes[p].gcc) continue;
            if (!join_prefixed(cc, sizeof cc, dir, prefixes[p].prefix, cc_endings[k]) ||
                !tool_exists(cc) ||
                !probe_version(cc, version, sizeof version, target, sizeof target)) continue;
            probed = 1;
        }
        if (!probed) continue;
        if (banner_known(banners, banner_count, family_of(version), version, target)) continue;
        add_banner(banners, &banner_count, family_of(version), version, target);
        char cxx[FC_PATH_CAP];
        const char *cxx_path = NULL;
        for (size_t k = 0; k < sizeof cxx_endings / sizeof cxx_endings[0] && !cxx_path; k++) {
            if (!join_prefixed(cxx, sizeof cxx, dir, prefixes[p].prefix, cxx_endings[k]) ||
                !tool_exists(cxx)) continue;
            cxx_path = cxx;
        }
        add_suite(out, dir, origin, cc, version, target, cxx_path);
    }
}

/* Expands one extra root to: the root, its bin/, every direct subdirectory and
   each subdirectory's bin/ — the shapes a manually unpacked toolchain takes. */
static void add_root_dirs(fc_dir dirs[], int *count, const char *root, fc_kit_origin origin) {
    char path[FC_PATH_CAP];
    add_dir(dirs, count, root, strlen(root), origin);
    if (snprintf(path, sizeof path, "%s%cbin", root, fc_path_sep()) < (int)sizeof path)
        add_dir(dirs, count, path, strlen(path), origin);
#ifdef _WIN32
    snprintf(path, sizeof path, "%s", root);
    size_t len = strlen(path);
    if (len && path[len - 1] != '\\') path[len++] = '\\';
    if (len + 2 < sizeof path) { path[len] = '*'; path[len + 1] = 0; }
    else return;
    wchar_t *wide = fc_wide(path);
    if (!wide) return;
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(wide, &fd);
    free(wide);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        char utf8[128];
        if (!WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, utf8, sizeof utf8, NULL, NULL))
            continue;
        char sub[FC_PATH_CAP], bin[FC_PATH_CAP];
        if (snprintf(sub, sizeof sub, "%s%c%s", root, fc_path_sep(), utf8) < (int)sizeof sub)
            add_dir(dirs, count, sub, strlen(sub), origin);
        if (snprintf(bin, sizeof bin, "%s%c%s%cbin", root, fc_path_sep(), utf8, fc_path_sep()) < (int)sizeof bin)
            add_dir(dirs, count, bin, strlen(bin), origin);
    } while (FindNextFileW(find, &fd));
    FindClose(find);
#else
    DIR *d = opendir(root);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        struct stat st;
        char sub[FC_PATH_CAP], bin[FC_PATH_CAP];
        if (snprintf(sub, sizeof sub, "%s%c%s", root, fc_path_sep(), e->d_name) >= (int)sizeof sub) continue;
        if (stat(sub, &st) || !S_ISDIR(st.st_mode)) continue;
        add_dir(dirs, count, sub, strlen(sub), origin);
        if (snprintf(bin, sizeof bin, "%s%cbin", sub, fc_path_sep()) < (int)sizeof bin)
            add_dir(dirs, count, bin, strlen(bin), origin);
    }
    closedir(d);
#endif
}

void fc_toolchain_scan(fc_toolchains *out, const fc_scan_root *roots, int root_count) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    fc_dir dirs[FC_DIRS_MAX];
    int dir_count = 0;
    /* Extra roots (the bundled compilers/ convention and the user's configured
       folders) are scanned before PATH and the common install locations, so a
       toolchain placed next to the IDE wins over one already on PATH. */
    for (int i = 0; i < root_count && dir_count < FC_DIRS_MAX; i++)
        if (roots[i].root && roots[i].root[0]) add_root_dirs(dirs, &dir_count, roots[i].root, roots[i].origin);
    collect_dirs(dirs, &dir_count);
    int d;
    for (d = 0; d < dir_count && out->count < FC_SUITES_MAX; d++)
        scan_dir(dirs[d].dir, dirs[d].origin, out);
    /* 0116（批次 C4）：套件表撞上限时，剩余目录静默跳过改为留痕。 */
    if (out->count >= FC_SUITES_MAX && d < dir_count)
        FC_LOGW("toolchain",
                "kit limit reached (%d); %d later dirs skipped",
                FC_SUITES_MAX, dir_count - d);
    for (d = 0; d < dir_count; d++) {
        char cmake[FC_PATH_CAP];
        if (!join_tool_path(cmake, sizeof cmake, dirs[d].dir, "cmake") || !tool_exists(cmake)) continue;
        if (probe_version(cmake, out->cmake_version, sizeof out->cmake_version, NULL, 0)) {
            snprintf(out->cmake, sizeof out->cmake, "%s", cmake);
            break;
        }
    }
    /* Git: probe on PATH first, then common install dirs. */
    for (int d = 0; d < dir_count && !out->git[0]; d++) {
        char git_path[FC_PATH_CAP];
        if (!join_tool_path(git_path, sizeof git_path, dirs[d].dir, "git") || !tool_exists(git_path)) continue;
        if (probe_version(git_path, out->git_version, sizeof out->git_version, NULL, 0)) {
            snprintf(out->git, sizeof out->git, "%s", git_path);
        }
    }
    fc_kit_assign_ids(out->kits, out->count);
    FC_LOGI("toolchain", "detect: kits=%d cmake=%s git=%s dirs=%d", out->count,
            out->cmake[0] ? out->cmake : "-", out->git[0] ? out->git : "-", dir_count);
    for (int i = 0; i < out->count; i++)
        FC_LOGI("toolchain", "kit %d: %s cc=%s cxx=%s make=%s ninja=%s gdb=%s", i, out->kits[i].family,
                out->kits[i].cc, out->kits[i].cxx,
                out->kits[i].make[0] ? out->kits[i].make : "-",
                out->kits[i].ninja[0] ? out->kits[i].ninja : "-",
                out->kits[i].gdb[0] ? out->kits[i].gdb : "-");
    free_dirs(dirs, dir_count);
}

void fc_toolchain_detect(fc_toolchains *out) {
    fc_toolchain_scan(out, NULL, 0);
}
