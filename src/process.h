#ifndef FANGCUN_PROCESS_H
#define FANGCUN_PROCESS_H

#include "single_file.h"

/* Runs argv[0] with argv as the argument vector, captures stdout and stderr
   (combined, cap-1 bytes, NUL-terminated) and the exit code. stdin is an
   empty device. cwd may be NULL for the current directory. timeout_ms > 0.
   tool_missing receives 1 when the executable itself could not be found
   (POSIX execvp ENOENT -> 127; Windows SearchPathW failure), so callers can
   map it to FC_TOOL_MISSING. Returns FC_OK, FC_IO or FC_TIMED_OUT. */
fc_result fc_process_run(const char *file, char *const argv[], const char *cwd,
                         char *output, size_t cap, int timeout_ms, int *exit_code,
                         int *tool_missing);

#ifdef _WIN32
#include <wchar.h>
/* UTF-8 -> UTF-16 conversion; returns a malloc'd string or NULL. Shared by the
   Windows code paths of this module and its callers. */
wchar_t *fc_wide(const char *utf8);
#endif

#endif
