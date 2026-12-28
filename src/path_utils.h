#ifndef FANGCUN_PATH_UTILS_H
#define FANGCUN_PATH_UTILS_H

#include <stdbool.h>
#include <string.h>

/* Returns the platform-native path separator: '\\' on Windows, '/' elsewhere. */
static inline char fc_path_sep(void) {
#ifdef _WIN32
    return '\\';
#else
    return '/';
#endif
}

/* Normalizes all '/' and '\\' in path to the platform-native separator.
   Called in-place; the buffer must be large enough for the result. */
static inline void fc_path_normalize(char *path) {
    if (!path || !*path) return;
    char sep = fc_path_sep();
    for (char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') *p = sep;
    }
}

#endif
