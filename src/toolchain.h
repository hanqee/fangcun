#ifndef FANGCUN_TOOLCHAIN_H
#define FANGCUN_TOOLCHAIN_H

#include "single_file.h"
#include "toolkit.h"

#define FC_SUITES_MAX 24
#define FC_TOOLCHAIN_DIRS_MAX 8

/* 根来源标注：pinned（用户钉住目录）与 bundled（<安装目录>/compilers）先扫，
   系统 PATH 与常见安装位后扫（0005 §四解析顺序）。 */
typedef struct { const char *root; fc_kit_origin origin; } fc_scan_root;

typedef struct {
    fc_kit kits[FC_SUITES_MAX];     /* 按扫描优先级排序，第一套即「自动」 */
    int count;
    char cmake[FC_PATH_CAP];         /* full path; empty when none was found */
    char cmake_version[FC_TOOL_VERSION_MAX];
    char git[FC_PATH_CAP];           /* full path to git; empty when none was found */
    char git_version[FC_TOOL_VERSION_MAX];
} fc_toolchains;

/* Synchronous scan of PATH plus common install locations. Every candidate is
   verified with a short-lived `--version` run before it is reported. Safe to
   call repeatedly (the 重新检测 button rescans). */
void fc_toolchain_detect(fc_toolchains *out);

/* The general form: in addition to PATH and the common locations, every entry
   of roots is searched first — the root itself, its bin/, each direct
   subdirectory and that subdirectory's bin/ (an unpacked llvm-mingw layout is
   found by pointing the root at its parent). Cross compilers with a target
   prefix (x86_64-w64-mingw32-clang …) are reported as separate kits so any
   machine's toolchains can be discovered without hardcoding paths. Root kits
   are listed before PATH kits, so a toolchain placed there wins. */
void fc_toolchain_scan(fc_toolchains *out, const fc_scan_root *roots, int root_count);

/* The bundled convention directory: <install directory>/compilers.
   Returns 1 and fills out when the install directory could be resolved. */
int fc_toolchain_bundled_root(char *out, size_t cap);

/* The Fangcun install directory (directory of the running executable).
   Returns 1 and fills out when it could be resolved. */
int fc_install_dir(char *out, size_t cap);

#endif
