#define _DARWIN_C_SOURCE
#include "../src/single_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void path_to(char *out, size_t cap, const char *dir, const char *name) {
    int n = snprintf(out, cap, "%s/%s", dir, name);
    assert(n > 0 && (size_t)n < cap);
}
static void file_write(const char *path, const char *text) {
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(!fclose(f));
}
static void expect(fc_result got, fc_result want, const char *where) {
    if (got != want) { fprintf(stderr, "%s: %s != %s\n", where, fc_result_name(got), fc_result_name(want)); exit(1); }
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char path[FC_PATH_CAP], other[FC_PATH_CAP];
    fc_document *d = calloc(1, sizeof *d);
    fc_execution *e = calloc(1, sizeof *e);
    assert(d && e);
    for (int lang = 0; lang < 2; ++lang) {
        fc_new(d, lang == 0 ? FC_C : FC_CPP);
        path_to(path, sizeof path, argv[1], lang == 0 ? "空 格/main test.c" : "空 格/main test.cpp");
        expect(fc_build_run(d, "cc", "c++", e), FC_INVALID, "unsaved must not run");
        expect(fc_save(d, path), FC_OK, "new save");
        assert(!d->dirty && d->has_path);
        expect(fc_build_run(d, "cc", "c++", e), FC_OK, "build run");
        assert(e->compile_exit == 0 && e->run_exit == 0);
        assert(strstr(e->run_output, "Hello, Fangcun!"));
        assert(strncmp(e->build_dir, argv[1], strlen(argv[1])) != 0);
        struct stat st; assert(!stat(e->build_dir, &st) && S_ISDIR(st.st_mode));
        char old_binary[FC_PATH_CAP]; path_to(old_binary, sizeof old_binary, e->build_dir, "program");
        assert(!stat(old_binary, &st));
        /* Parse error must not run even though the earlier binary exists. */
        strcpy(d->text, "int main( {\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save invalid syntax");
        expect(fc_build_run(d, "cc", "c++", e), FC_COMPILE_FAILED, "syntax error");
        assert(e->compile_exit != 0 && e->run_exit == -1 && strstr(e->build_output, path));
        assert(stat(old_binary, &st) == 0);
        /* Link error is a distinct compiler-stage failure; never launch. */
        strcpy(d->text, lang == 0 ? "extern int missing(void); int main(void){ return missing(); }\n" :
                  "extern int missing(); int main(){ return missing(); }\n");
        d->dirty = 1; expect(fc_save(d, path), FC_OK, "save link case");
        expect(fc_build_run(d, "cc", "c++", e), FC_COMPILE_FAILED, "link error");
        assert(e->compile_exit != 0 && e->run_exit == -1);
        strcpy(d->text, "int main(void){ return 7; }\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save nonzero");
        expect(fc_build_run(d, "cc", "c++", e), FC_RUN_FAILED, "nonzero exit");
        assert(e->compile_exit == 0 && e->run_exit == 7);
        expect(fc_build_run(d, lang == 0 ? "no-such-fc-compiler" : "cc", lang == 1 ? "no-such-fc-compiler" : "c++", e), FC_TOOL_MISSING, "missing compiler");
        assert(e->run_exit == -1);
        expect(fc_open(d, path), FC_OK, "open existing");
        assert(!d->dirty && strstr(d->text, "return 7"));
        strcpy(d->text, "int main(void){ return 0; }\n"); d->dirty = 1;
        file_write(path, "external edit\n");
        expect(fc_save(d, path), FC_CONFLICT, "external modification");
        expect(fc_build_run(d, "cc", "c++", e), FC_INVALID, "dirty no run");
        expect(fc_open(d, path), FC_OK, "reopen external");
        /* fc_compile builds without executing: a runnable program stays unrun. */
        strcpy(d->text, "int main(void){ return 9; }\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save for compile-only");
        expect(fc_compile(d, "cc", "c++", e), FC_OK, "compile only");
        assert(e->compile_exit == 0 && e->run_exit == -1 && !e->run_output[0]);
        /* A broken source must fail compile-only without touching the run stage. */
        strcpy(d->text, "int main( {\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save broken for compile-only");
        expect(fc_compile(d, "cc", "c++", e), FC_COMPILE_FAILED, "compile-only syntax error");
        assert(e->compile_exit != 0 && e->run_exit == -1);
        expect(fc_open(d, path), FC_OK, "reopen after compile-only");
    }
    fc_new(d, FC_C);
    path_to(other, sizeof other, argv[1], "空 格/existing.c");
    file_write(other, "keep\n");
    expect(fc_save(d, other), FC_CONFLICT, "no overwrite of existing path");
    expect(fc_open(d, "/not-a-real-file.c"), FC_IO, "bad open");
    assert(d->dirty && !d->has_path);
    expect(fc_open(d, other), FC_OK, "open existing c");
    expect(fc_save(d, other), FC_OK, "save unchanged");
    puts("PASS: C/C++ create, open, save, run, syntax/link errors, stale binary, missing compiler, nonzero exit, conflicts, UTF-8/space paths");
    free(d); free(e);
    return 0;
}
