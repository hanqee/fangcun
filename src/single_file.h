#ifndef FANGCUN_SINGLE_FILE_H
#define FANGCUN_SINGLE_FILE_H

#include <stddef.h>
#include <stdint.h>

#define FC_TEXT_CAP (256 * 1024)
#define FC_OUTPUT_CAP 32768
#define FC_PATH_CAP 4096

typedef enum { FC_C, FC_CPP } fc_language;
typedef enum { FC_OK, FC_INVALID, FC_IO, FC_CONFLICT, FC_TOO_LARGE,
               FC_TOOL_MISSING, FC_COMPILE_FAILED, FC_RUN_FAILED,
               FC_TIMED_OUT, FC_CMAKE_MISSING, FC_UNSUPPORTED } fc_result;

typedef struct {
    char path[FC_PATH_CAP];
    char text[FC_TEXT_CAP];
    uint64_t disk_hash;
    fc_language language;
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
} fc_execution;

const char *fc_template_text(fc_language language);
void fc_new(fc_document *doc, fc_language language);
fc_result fc_open(fc_document *doc, const char *path);
fc_result fc_save(fc_document *doc, const char *path);
fc_result fc_build_run(fc_document *doc, const char *cc, const char *cxx, fc_execution *out);
fc_result fc_compile(fc_document *doc, const char *cc, const char *cxx, fc_execution *out);
const char *fc_result_name(fc_result result);

#endif
