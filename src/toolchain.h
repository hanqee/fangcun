#ifndef FANGCUN_TOOLCHAIN_H
#define FANGCUN_TOOLCHAIN_H

#include "single_file.h"

#define FC_SUITES_MAX 12
#define FC_TOOL_VERSION_MAX 96

typedef struct {
    char family[8];                     /* "GCC" or "Clang" */
    char version[FC_TOOL_VERSION_MAX];  /* first line of `--version` */
    char cc[FC_PATH_CAP];               /* full path to the C compiler */
    char cxx[FC_PATH_CAP];              /* full path to the C++ compiler; may be empty */
} fc_suite;

typedef struct {
    fc_suite suites[FC_SUITES_MAX];
    int count;
    char cmake[FC_PATH_CAP];            /* full path; empty when none was found */
    char cmake_version[FC_TOOL_VERSION_MAX];
} fc_toolchains;

/* Synchronous scan of PATH plus common install locations. Every candidate is
   verified with a short-lived `--version` run before it is reported. Safe to
   call repeatedly (the 重新检测 button rescans). */
void fc_toolchain_detect(fc_toolchains *out);

#endif
