#ifndef FANGCUN_PROCESS_H
#define FANGCUN_PROCESS_H

#include "single_file.h"

/* Runs argv[0] with argv as the argument vector, captures stdout and stderr
   (combined, cap-1 bytes, NUL-terminated) and the exit code. stdin is an
   empty device. cwd may be NULL for the current directory. env may be NULL
   to inherit the caller's environment, or hold "NAME=value" pairs separated
   by ';' (same-name entries replace, others append). timeout_ms > 0.
   tool_missing receives 1 when the executable itself could not be found
   (POSIX execvp ENOENT -> 127; Windows SearchPathW failure), so callers can
   map it to FC_TOOL_MISSING. Returns FC_OK, FC_IO or FC_TIMED_OUT. */
fc_result fc_process_run(const char *file, char *const argv[], const char *cwd,
                         const char *env, char *output, size_t cap, int timeout_ms,
                         int *exit_code, int *tool_missing);

/* Same as fc_process_run, but every raw output chunk read from the child also
   reaches on_chunk, called synchronously on the calling thread. Use for
   long-running commands whose progress must reach the UI before exit.
   cancel may be NULL; when it points at a nonzero int the child is killed and
   FC_CANCELLED is returned (output collected so far stays valid). */
fc_result fc_process_run_live(const char *file, char *const argv[], const char *cwd,
                              const char *env, char *output, size_t cap, int timeout_ms,
                              int *exit_code, int *tool_missing, const volatile int *cancel,
                              void (*on_chunk)(const char *data, size_t len, void *user),
                              void *user);

#ifdef _WIN32
#include <wchar.h>
/* UTF-8 -> UTF-16 conversion; returns a malloc'd string or NULL. Shared by the
   Windows code paths of this module and its callers. */
wchar_t *fc_wide(const char *utf8);
#endif

#endif
