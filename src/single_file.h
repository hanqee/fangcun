#ifndef FANGCUN_SINGLE_FILE_H
#define FANGCUN_SINGLE_FILE_H

#include <stddef.h>
#include <stdint.h>

#define FC_TEXT_CAP (256 * 1024)
#define FC_OUTPUT_CAP 32768
#define FC_PATH_CAP 4096
#define FC_RUN_FLAGS_CAP 512   /* whitespace-separated flag strings */
#define FC_RUN_ENV_CAP 1024    /* "NAME=value" pairs separated by ';' */

typedef enum { FC_C, FC_CPP, FC_HEADER, FC_TEXT, FC_MD } fc_language;
typedef enum { FC_ENC_UTF8 = 0, FC_ENC_GBK = 1 } fc_encoding;
typedef enum { FC_EOL_LF = 0, FC_EOL_CRLF = 1 } fc_eol;
typedef enum { FC_OK, FC_INVALID, FC_IO, FC_CONFLICT, FC_TOO_LARGE,
               FC_TOOL_MISSING, FC_COMPILE_FAILED, FC_RUN_FAILED,
               FC_TIMED_OUT, FC_CMAKE_MISSING, FC_UNSUPPORTED,
               FC_CANCELLED } fc_result; /* ui_result_text maps by value: append-only */

typedef struct {
    char path[FC_PATH_CAP];
    char text[FC_TEXT_CAP];   /* always UTF-8, LF newlines in memory */
    uint64_t disk_hash;       /* hash of the bytes last read from / written to disk */
    fc_language language;
    fc_encoding encoding;     /* on-disk encoding of the last read/write */
    fc_eol eol;               /* on-disk newline style of the last read/write */
    int has_path;
    int dirty;
} fc_document;

typedef struct {
    fc_result result;
    int compile_exit;
    int run_exit;
    char build_output[FC_OUTPUT_CAP];
    char run_output[FC_OUTPUT_CAP];
    char build_dir[FC_PATH_CAP];
    int debug;                /* 血统（0005 §10.4）：1＝构建时启用调试档 */
} fc_execution;

/* Build/run overrides shared by single-file and project modes. Every field may
   be NULL/empty: empty flags keep the default command, empty run_cwd keeps the
   mode default (single file: source dir, project: project dir), empty run_env
   inherits the caller's environment. Flag and library strings are whitespace
   separated; run_args likewise. */
typedef struct {
    const char *extra_cflags;
    const char *extra_cxxflags;
    const char *link_libs;
    const char *run_args;
    const char *run_cwd;
    const char *run_env;
    int debug;                /* 1＝调试档（0005 §10.4）：追加 -g；用户未给 -O* 时再补 -O0 */
} fc_build_config;

/* True when the whitespace-separated flag string contains any -O optimization
   switch — the debug profile only appends -O0 when the user picked none. */
int fc_flags_have_opt(const char *flags);
/* 0116（批次 C1）：额外 flags／链接库三个用户串含双引号即拒绝构建，
   返回界面文案；无问题返回 NULL。引号在项目侧会破坏 CMake 缓存值、
   在单文件侧被空白切分拆烂，统一显式失败而非静默跳过。 */
const char *fc_flag_quote_check(const fc_build_config *cfg);

const char *fc_template_text(fc_language language);
/* Editor language key for cui_code_editor: "c", "cpp" or "text". */
const char *fc_editor_lang(fc_language language);
/* Only C/C++ sources can be compiled or run. */
int fc_lang_buildable(fc_language language);
/* Map a path to its language by extension; unknown extensions are FC_TEXT. */
fc_language fc_lang_of(const char *path);
void fc_new(fc_document *doc, fc_language language);
/* Open any text file (binary content is rejected). default_encoding applies
   when the bytes are not valid UTF-8; the document keeps its detected
   encoding and newline style for saving. */
fc_result fc_open(fc_document *doc, const char *path, fc_encoding default_encoding);
/* Save with the document's on-disk encoding and newline style. */
fc_result fc_save(fc_document *doc, const char *path);
/* Same as fc_save but overwrites even when the disk copy changed since load
   (user picked "keep my version" on a conflict). */
fc_result fc_save_over(fc_document *doc, const char *path);
struct fc_proc;
/* Spawn an already-built binary with writable stdin and separated pipes
   (0081 run-with-input flow). run_args splits on whitespace; the child's cwd
   is cfg->run_cwd when set, else cwd_default (may be NULL). fc_proc_* in
   process.h drives the session. */
fc_result fc_run_spawn(const char *binary, const char *cwd_default,
                       const fc_build_config *cfg, struct fc_proc **out);

fc_result fc_build_run(fc_document *doc, const char *cc, const char *cxx,
                      const fc_build_config *cfg, fc_execution *out);
fc_result fc_compile(fc_document *doc, const char *cc, const char *cxx,
                     const fc_build_config *cfg, fc_execution *out);
/* Like fc_compile but streams compiler output through on_chunk (calling
   thread) and aborts with FC_CANCELLED when *cancel turns nonzero before
   the compiler finishes. Out keeps everything collected so far. */
fc_result fc_compile_live(fc_document *doc, const char *cc, const char *cxx,
                          const fc_build_config *cfg, fc_execution *out,
                          const volatile int *cancel,
                          void (*on_chunk)(const char *data, size_t len, void *user), void *user);
const char *fc_result_name(fc_result result);

#endif
