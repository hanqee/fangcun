#ifndef FANGCUN_PROJECT_H
#define FANGCUN_PROJECT_H

#include "single_file.h"

#define FC_PROJECT_NAME_MAX 64

typedef enum { FC_PROJECT_APP = 0, FC_PROJECT_LIB = 1 } fc_project_type;

typedef struct {
    char dir[FC_PATH_CAP];     /* absolute parent directory the project goes into */
    char name[FC_PROJECT_NAME_MAX];
    fc_project_type type;
    fc_language language;
    int shared_lib;            /* 0 static (default), 1 shared; library projects only */
} fc_project_desc;

typedef struct {
    fc_result result;
    int configure_exit;        /* cmake configure step; -1 not run */
    int build_exit;            /* cmake --build step; -1 not run */
    int run_exit;              /* program exit; -1 not run */
    char output[FC_OUTPUT_CAP]; /* configure + build output */
    char run_output[FC_OUTPUT_CAP];
    int debug;                 /* 血统（0005 §10.4）：1＝构建时启用调试档 */
} fc_project_execution;

/* Validates a project name: first char letter or underscore, then
   [A-Za-z0-9_-], at most FC_PROJECT_NAME_MAX-1 chars, no Windows reserved
   device name (case-insensitive). Returns FC_OK or FC_INVALID. */
fc_result fc_project_name_valid(const char *name);

/* True when <dir>/<name> already exists (occupied or empty target). */
int fc_project_target_exists(const char *dir, const char *name);

/* True when the built executable exists under <dir>/build or one of the
   per-configuration subdirectories used by multi-config generators; used to
   tell an executable project from a library one after building. */
int fc_project_binary_exists(const char *dir, const char *name);

/* Wizard preview: validates like fc_project_create and writes the relative
   file list (one per line, creation order) into preview. Returns FC_OK or
   FC_INVALID. The full target path itself is composed by the caller. */
fc_result fc_project_preview(const fc_project_desc *desc, char *preview, size_t cap);

/* True when dir contains a CMakeLists.txt directly in it. */
int fc_project_is_valid(const char *dir);

/* Creates the project from an exclusive empty directory. Writes the created
   file paths into report (one per line, truncated to report_cap-1) so the
   wizard can preview what exists even when a later step fails; files already
   written are NOT removed on failure (the report tells the user what exists).
   Returns FC_OK, FC_INVALID (bad name), FC_CONFLICT (target exists/not empty),
   FC_IO, FC_TOO_LARGE (path would not fit). */
fc_result fc_project_create(const fc_project_desc *desc, char *report, size_t report_cap);

/* Configures (cmake -S -B) and builds (cmake --build). cmake is the executable
   name or path; generator may be NULL/empty for the platform default
   (MinGW Makefiles on Windows, Unix Makefiles elsewhere). cc/cxx may be
   NULL/empty to leave compiler selection to CMake. make, when non-empty and
   the generator is a Makefiles or Ninja one, is passed as CMAKE_MAKE_PROGRAM
   so a toolchain outside PATH still configures (for Ninja the caller hands
   the kit's ninja binary in this slot). cfg may be NULL; extra
   flags and libraries reach CMake as cache variables (CMAKE_C_FLAGS,
   CMAKE_CXX_FLAGS, CMAKE_EXE_LINKER_FLAGS). timeout_ms per spawned process.
   Configures into <dir>/build (created by CMake). */
fc_result fc_project_build(const char *dir, const char *cmake, const char *generator,
                           const char *cc, const char *cxx, const char *make,
                           const fc_build_config *cfg,
                           fc_project_execution *out, int timeout_ms);

/* Same as fc_project_build, but consults *cancel between output polls during
   both spawned steps: when it turns nonzero the current child is killed and
   FC_CANCELLED is returned (output collected so far stays valid). cancel may
   be NULL, which behaves like fc_project_build. */
fc_result fc_project_build_live(const char *dir, const char *cmake, const char *generator,
                                const char *cc, const char *cxx, const char *make,
                                const fc_build_config *cfg,
                                fc_project_execution *out, int timeout_ms,
                                const volatile int *cancel);

/* Resolves the built target <name> under <dir>/build, probing the build root
   and the per-configuration subdirectories (Debug/Release/RelWithDebInfo/
   MinSizeRel) used by multi-config generators; returns the first existing
   binary. When nothing is built yet, composes <dir>/build/<name>[.exe].
   FC_OK or FC_TOO_LARGE; callers check existence with
   fc_project_binary_exists. */
fc_result fc_project_binary(const char *dir, const char *name, char *out, size_t cap);

/* Runs the built target <name> from <dir>/build. cfg may be NULL; run_args
   extend the argument vector, run_cwd overrides the working directory (default:
   dir), run_env injects "NAME=value" environment pairs. The executable must
   exist (built first). */
fc_result fc_project_run(const char *dir, const char *name, const fc_build_config *cfg,
                         fc_project_execution *out, int timeout_ms);

#endif
