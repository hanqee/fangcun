#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "toolchain.h"
#include "process.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#else
#include <windows.h>
#endif

#define FC_DIRS_MAX 64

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
    "C:\\Program Files\\LLVM\\bin", "C:\\Program Files\\CMake\\bin"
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

static void add_dir(const char *dirs[], int *count, const char *dir, size_t len) {
    if (!len || len >= FC_PATH_CAP || *count >= FC_DIRS_MAX) return;
    /* Skip the trailing separator so identical directories compare equal. */
    while (len && (dir[len - 1] == '/' || dir[len - 1] == '\\')) len--;
    if (!len) len = 1;
    for (int i = 0; i < *count; i++) {
        size_t known = strlen(dirs[i]);
        if (known == len && !strncmp(dirs[i], dir, len)) return;
    }
    char *copy = malloc(len + 1);
    if (!copy) return;
    memcpy(copy, dir, len);
    copy[len] = 0;
    dirs[(*count)++] = copy;
}

static void collect_dirs(const char *dirs[], int *count) {
    *count = 0;
    const char *path = getenv("PATH");
    if (path) {
        const char *sep = strchr(path, ';') ? ";" : ":"; /* Windows-style PATH */
        size_t sep_len = strlen(sep);
        const char *p = path;
        for (;;) {
            const char *next = strstr(p, sep);
            size_t len = next ? (size_t)(next - p) : strlen(p);
            if (absolute_dir(p)) add_dir(dirs, count, p, len);
            if (!next) break;
            p = next + sep_len;
        }
    }
    for (size_t i = 0; i < sizeof platform_dirs / sizeof platform_dirs[0]; i++)
        add_dir(dirs, count, platform_dirs[i], strlen(platform_dirs[i]));
}

static void free_dirs(const char *dirs[], int count) {
    for (int i = 0; i < count; i++) free((void *)dirs[i]);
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

/* Runs `<path> --version` and keeps the first line; a compiler that cannot
   answer within the timeout is not reported as usable. */
static int probe_version(const char *path, char *version, size_t cap) {
    char output[512];
    char *args[] = { (char *)path, (char *)"--version", NULL };
    int code = -1, missing = 0;
    if (fc_process_run(path, args, NULL, output, sizeof output, 3000, &code, &missing) != FC_OK)
        return 0;
    if (missing || code != 0) return 0;
    size_t len = strcspn(output, "\n");
    if (len >= cap) len = cap - 1;
    while (len && (output[len - 1] == '\r' || output[len - 1] == ' ')) len--;
    memcpy(version, output, len);
    version[len] = 0;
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

void fc_toolchain_detect(fc_toolchains *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    const char *dirs[FC_DIRS_MAX];
    int dir_count = 0;
    collect_dirs(dirs, &dir_count);
    for (int d = 0; d < dir_count && out->count < FC_SUITES_MAX; d++) {
        /* gcc and clang in the same directory are the same compiler when their
           banners match (the macOS shims); keep only the first of those. */
        char seen_family[2][8] = { { 0 }, { 0 } };
        char seen_version[2][FC_TOOL_VERSION_MAX] = { { 0 }, { 0 } };
        int seen = 0;
        for (size_t f = 0; f < sizeof families / sizeof families[0] && out->count < FC_SUITES_MAX; f++) {
            char cc[FC_PATH_CAP];
            if (!join_tool_path(cc, sizeof cc, dirs[d], families[f].cc) || !tool_exists(cc)) continue;
            char version[FC_TOOL_VERSION_MAX];
            if (!probe_version(cc, version, sizeof version)) continue;
            const char *family = family_of(version);
            int duplicate = 0;
            for (int s = 0; s < seen; s++)
                if (!strcmp(seen_family[s], family) && !strcmp(seen_version[s], version)) duplicate = 1;
            if (duplicate) continue;
            fc_suite *suite = &out->suites[out->count++];
            snprintf(suite->family, sizeof suite->family, "%s", family);
            snprintf(suite->version, sizeof suite->version, "%s", version);
            snprintf(suite->cc, sizeof suite->cc, "%s", cc);
            if (seen < 2) {
                snprintf(seen_family[seen], sizeof seen_family[seen], "%s", family);
                snprintf(seen_version[seen], sizeof seen_version[seen], "%s", version);
                seen++;
            }
            char cxx[FC_PATH_CAP];
            if (join_tool_path(cxx, sizeof cxx, dirs[d], families[f].cxx) && tool_exists(cxx) &&
                strlen(cxx) < sizeof suite->cxx)
                snprintf(suite->cxx, sizeof suite->cxx, "%s", cxx);
        }
    }
    for (int d = 0; d < dir_count; d++) {
        char cmake[FC_PATH_CAP];
        if (!join_tool_path(cmake, sizeof cmake, dirs[d], "cmake") || !tool_exists(cmake)) continue;
        if (probe_version(cmake, out->cmake_version, sizeof out->cmake_version)) {
            snprintf(out->cmake, sizeof out->cmake, "%s", cmake);
            break;
        }
    }
    free_dirs(dirs, dir_count);
}
