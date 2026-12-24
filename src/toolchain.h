#ifndef FANGCUN_TOOLCHAIN_H
#define FANGCUN_TOOLCHAIN_H

#include "single_file.h"

#define FC_SUITES_MAX 24
#define FC_TOOL_VERSION_MAX 96
#define FC_TOOL_TARGET_MAX 32
#define FC_TOOLCHAIN_DIRS_MAX 8

typedef struct {
    char family[8];                     /* "GCC" or "Clang" */
    char version[FC_TOOL_VERSION_MAX];  /* first line of `--version` */
    char target[FC_TOOL_TARGET_MAX];    /* the `--version` Target line; empty when the tool prints none */
    char cc[FC_PATH_CAP];               /* full path to the C compiler */
    char cxx[FC_PATH_CAP];              /* full path to the C++ compiler; may be empty */
    char make[FC_PATH_CAP];             /* make/gmake/mingw32-make beside the cc; may be empty */
} fc_suite;

typedef struct {
    fc_suite suites[FC_SUITES_MAX];
    int count;
    char cmake[FC_PATH_CAP];            /* full path; empty when none was found */
    char cmake_version[FC_TOOL_VERSION_MAX];
    char git[FC_PATH_CAP];              /* full path to git; empty when none was found */
    char git_version[FC_TOOL_VERSION_MAX];
} fc_toolchains;

/* Synchronous scan of PATH plus common install locations. Every candidate is
   verified with a short-lived `--version` run before it is reported. Safe to
   call repeatedly (the 重新检测 button rescans). */
void fc_toolchain_detect(fc_toolchains *out);

/* The general form: in addition to PATH and the common locations, every entry
   of extra_roots is searched — the root itself, its bin/, each direct
   subdirectory and that subdirectory's bin/ (an unpacked llvm-mingw layout is
   found by pointing the root at its parent). Cross compilers with a target
   prefix (x86_64-w64-mingw32-clang …) are reported as separate suites so any
   machine's toolchains can be discovered without hardcoding paths. Extra roots
   are scanned before PATH, so a toolchain placed there wins over one already
   on PATH. */
void fc_toolchain_detect_ex(fc_toolchains *out, const char *const *extra_roots, int extra_count);

/* The bundled convention directory: <install directory>/compilers.
   Returns 1 and fills out when the install directory could be resolved. */
int fc_toolchain_bundled_root(char *out, size_t cap);

/* The Fangcun install directory (directory of the running executable).
   Returns 1 and fills out when it could be resolved. */
int fc_install_dir(char *out, size_t cap);

#endif
