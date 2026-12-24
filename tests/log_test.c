#define _DARWIN_C_SOURCE
#include "../src/log.h"
#include "../src/process.h"
#include "../src/single_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *read_back(const char *p) {
    static char buf[262144];
    FILE *rf = fopen(p, "rb");
    if (!rf) { buf[0] = 0; return buf; }
    size_t got = fread(buf, 1, sizeof buf - 1, rf);
    buf[got] = 0;
    fclose(rf);
    return buf;
}

static const char *pad_16k(void) {
    static char pad[16384];
    memset(pad, 'x', sizeof pad - 1);
    pad[sizeof pad - 1] = '\n';
    return pad;
}

/* argv[1]: scratch directory; the binary is expected to live inside it so
   <install dir>/logs resolves there. */
int main(int argc, char **argv) {
    assert(argc == 2);
    char logs[FC_PATH_CAP];
    snprintf(logs, sizeof logs, "%s/logs", argv[1]);
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s/fangcun.log", logs);

    static char out[FC_OUTPUT_CAP];
    int code, missing;
    char *ok_argv[] = { (char *)"/bin/echo", (char *)"hi", NULL };
    char *bad_argv[] = { (char *)"/definitely/not/a/tool", NULL };

    /* 1. Disabled: no directory, no file, process runs stay silent. */
    fc_log_init(0, FC_LOG_INFO);
    assert(!fc_log_enabled());
    assert(fc_process_run("/bin/echo", ok_argv, NULL, NULL, out, sizeof out, 5000, &code, &missing) == FC_OK);
    struct stat st;
    assert(stat(logs, &st) != 0);

    /* 2. Enabled: session marker, process record, level filter, flattening. */
    fc_log_init(1, FC_LOG_INFO);
    assert(fc_log_enabled());
    assert(fc_process_run("/bin/echo", ok_argv, NULL, NULL, out, sizeof out, 5000, &code, &missing) == FC_OK);
    assert(fc_process_run("/definitely/not/a/tool", bad_argv, NULL, NULL, out, sizeof out, 5000, &code, &missing) == FC_OK);
    assert(missing);
    fc_log_write(FC_LOG_DEBUG, "t", "invisible debug line");
    fc_log_write(FC_LOG_INFO, "t", "multi\nline");

    /* build_run records an I build line and its child exec lines. */
    char src[FC_PATH_CAP];
    snprintf(src, sizeof src, "%s/log_prog.c", argv[1]);
    fc_document *d = calloc(1, sizeof *d);
    fc_execution *e = calloc(1, sizeof *e);
    assert(d && e);
    fc_new(d, FC_C);
    assert(fc_save(d, src) == FC_OK);
    assert(fc_build_run(d, "cc", "c++", NULL, e) == FC_OK);
    free(d); free(e);
    fc_log_write(FC_LOG_INFO, "t", "flush point");
    FILE *f = fopen(path, "rb");
    assert(f);
    static char text[65536];
    size_t n = fread(text, 1, sizeof text - 1, f);
    text[n] = 0;
    fclose(f);
    assert(strstr(text, "=== session begin ==="));
    assert(strstr(text, "I proc exec \"/bin/echo\""));
    assert(strstr(text, "E proc exec \"/definitely/not/a/tool\""));
    assert(strstr(text, "\"/bin/echo\" \"hi\"") && strstr(text, "-> ok code=0"));
    assert(strstr(text, "missing=1"));
    assert(!strstr(text, "invisible"));
    assert(!strstr(text, "invisible debug line"));
    assert(strstr(text, "multi line"));
    assert(strstr(text, "I build build+run lang=c compiler=cc"));
    long lines = 0;
    for (const char *p = text; *p; p++) lines += (*p == '\n');
    /* begin + echo + bad + cc + run + build-line + multi + flush-point = 8 */
    assert(lines == 8);

    /* 3. Flush-per-line: data readable while the log is still open. */
    assert(strstr(read_back(path), "session begin"));

    /* 4. Close writes the end marker. */
    fc_log_close();
    assert(!fc_log_enabled());
    assert(strstr(read_back(path), "=== session end ==="));

    /* 5. Rotation: an oversized file is moved to fangcun-1.log on re-init. */
    f = fopen(path, "wb");
    assert(f);
    for (int i = 0; i < 64; i++) assert(fputs(pad_16k(), f) >= 0);
    fclose(f);
    char rotated[FC_PATH_CAP];
    snprintf(rotated, sizeof rotated, "%s/fangcun-1.log", logs);
    assert(stat(rotated, &st) != 0);
    fc_log_init(1, FC_LOG_WARN);
    assert(stat(rotated, &st) == 0 && st.st_size >= 1024 * 1024);
    fc_log_write(FC_LOG_INFO, "t", "filtered by level");
    fc_log_write(FC_LOG_WARN, "t", "kept at warn");
    fc_log_close();
    assert(!strstr(read_back(path), "filtered"));
    assert(strstr(read_back(path), "kept at warn"));
    assert(stat(logs, &st) == 0);
    printf("log_test ok\n");
    return 0;
}
