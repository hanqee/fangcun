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

/* --- Interactive process primitive (0081) ---------------------------------
   Spawn with writable stdin and separate non-blocking stdout/stderr pipes,
   for UI-driven sessions (run with input, streaming output, stop button).
   Every call is non-blocking and safe from a worker thread; the only
   exception is fc_proc_write on Windows, which may block while the pipe
   buffer is full - call it from the job thread, never from the UI loop. */
typedef struct fc_proc fc_proc;

/* argv[0] must be file. cwd/env semantics match fc_process_run. Windows
   pre-probes with SearchPathW: a missing tool returns FC_OK with
   *tool_missing=1 and *out=NULL. POSIX cannot probe without racing a real
   127 exit, so it defers to the fc_process_run convention: the child exits
   with code 127 from poll. On success *out owns all handles; release with
   fc_proc_free. */
fc_result fc_proc_spawn(const char *file, char *const argv[], const char *cwd,
                        const char *env, int *tool_missing, fc_proc **out);

/* Move up to cap-1 readable bytes from stream (0=stdout, 1=stderr) into dst
   (always NUL-terminated) and return the byte count; 0 means "nothing yet or
   closed". */
size_t fc_proc_read(fc_proc *p, int stream, char *dst, size_t cap);

/* Push to the child's stdin: returns bytes accepted (may be less than len),
   0 when the buffer is momentarily full, -1 when stdin is closed or the
   child is gone. Caller keeps the remainder queued. */
int fc_proc_write(fc_proc *p, const char *data, size_t len);
void fc_proc_close_stdin(fc_proc *p);

/* 0 while running; 1 once exited (*exit_code filled, 128+signal style for
   POSIX signals); -1 when the handle is unusable. */
int fc_proc_poll(fc_proc *p, int *exit_code);

/* Kill the whole child process group (POSIX) / job object (Windows), reap,
   and remember the death. Idempotent; poll afterwards returns 1. */
void fc_proc_kill(fc_proc *p);

/* Kill if still running, then release every handle. Safe with NULL. */
void fc_proc_free(fc_proc *p);

#endif
