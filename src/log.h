#ifndef FANGCUN_LOG_H
#define FANGCUN_LOG_H

/* Diagnostic file log for field debugging on target machines. Disabled by
   default: nothing is created until fc_log_init runs with enabled=1. Every
   line is flushed immediately so a crash cannot swallow recent history. */

typedef enum { FC_LOG_ERROR = 0, FC_LOG_WARN, FC_LOG_INFO, FC_LOG_DEBUG } fc_log_level;

/* Open (or re-open) the log. When enabled, the file lives at
   <install dir>/logs/fangcun.log, falling back to the system temp directory
   when the install dir is unwritable; a >1 MiB previous file is rotated,
   keeping two generations. Calling again while active re-initializes. */
void fc_log_init(int enabled, fc_log_level level);
/* Append the session-end marker and close; safe when inactive. */
void fc_log_close(void);
int fc_log_enabled(void);
/* Active log file path, "" when inactive. */
const char *fc_log_path(void);

void fc_log_set_level(fc_log_level level);
fc_log_level fc_log_get_level(void);
/* "error"/"warn"/"info"/"debug" and the reverse; -1 for unknown names. */
const char *fc_log_level_name(fc_log_level level);
int fc_log_level_from_name(const char *name);

/* One line per call: "YYYY-MM-DD HH:MM:SS.mmm L module message". Newlines and
   other control characters inside the formatted message are replaced so a
   record never spans lines. Silently dropped while disabled. */
void fc_log_write(fc_log_level level, const char *module, const char *fmt, ...);

#define FC_LOGE(mod, ...) fc_log_write(FC_LOG_ERROR, mod, __VA_ARGS__)
#define FC_LOGW(mod, ...) fc_log_write(FC_LOG_WARN, mod, __VA_ARGS__)
#define FC_LOGI(mod, ...) fc_log_write(FC_LOG_INFO, mod, __VA_ARGS__)
#define FC_LOGD(mod, ...) fc_log_write(FC_LOG_DEBUG, mod, __VA_ARGS__)

/* Reveal the directory holding the log file in the OS file manager; 1=ok. */
int fc_log_open_folder(void);

#endif
