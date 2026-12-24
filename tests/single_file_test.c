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
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_INVALID, "unsaved must not run");
        expect(fc_save(d, path), FC_OK, "new save");
        assert(!d->dirty && d->has_path);
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_OK, "build run");
        assert(e->compile_exit == 0 && e->run_exit == 0);
        assert(strstr(e->run_output, "Hello, Fangcun!"));
        assert(strncmp(e->build_dir, argv[1], strlen(argv[1])) != 0);
        struct stat st; assert(!stat(e->build_dir, &st) && S_ISDIR(st.st_mode));
        char old_binary[FC_PATH_CAP]; path_to(old_binary, sizeof old_binary, e->build_dir, "program");
        assert(!stat(old_binary, &st));
        /* Parse error must not run even though the earlier binary exists. */
        strcpy(d->text, "int main( {\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save invalid syntax");
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_COMPILE_FAILED, "syntax error");
        assert(e->compile_exit != 0 && e->run_exit == -1 && strstr(e->build_output, path));
        assert(stat(old_binary, &st) == 0);
        /* Link error is a distinct compiler-stage failure; never launch. */
        strcpy(d->text, lang == 0 ? "extern int missing(void); int main(void){ return missing(); }\n" :
                  "extern int missing(); int main(){ return missing(); }\n");
        d->dirty = 1; expect(fc_save(d, path), FC_OK, "save link case");
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_COMPILE_FAILED, "link error");
        assert(e->compile_exit != 0 && e->run_exit == -1);
        strcpy(d->text, "int main(void){ return 7; }\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save nonzero");
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_RUN_FAILED, "nonzero exit");
        assert(e->compile_exit == 0 && e->run_exit == 7);
        expect(fc_build_run(d, lang == 0 ? "no-such-fc-compiler" : "cc", lang == 1 ? "no-such-fc-compiler" : "c++", NULL, e), FC_TOOL_MISSING, "missing compiler");
        assert(e->run_exit == -1);
        expect(fc_open(d, path, FC_ENC_UTF8), FC_OK, "open existing");
        assert(!d->dirty && strstr(d->text, "return 7"));
        strcpy(d->text, "int main(void){ return 0; }\n"); d->dirty = 1;
        file_write(path, "external edit\n");
        expect(fc_save(d, path), FC_CONFLICT, "external modification");
        expect(fc_build_run(d, "cc", "c++", NULL, e), FC_INVALID, "dirty no run");
        expect(fc_open(d, path, FC_ENC_UTF8), FC_OK, "reopen external");
        /* fc_compile builds without executing: a runnable program stays unrun. */
        strcpy(d->text, "int main(void){ return 9; }\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save for compile-only");
        expect(fc_compile(d, "cc", "c++", NULL, e), FC_OK, "compile only");
        assert(e->compile_exit == 0 && e->run_exit == -1 && !e->run_output[0]);
        /* A broken source must fail compile-only without touching the run stage. */
        strcpy(d->text, "int main( {\n"); d->dirty = 1;
        expect(fc_save(d, path), FC_OK, "save broken for compile-only");
        expect(fc_compile(d, "cc", "c++", NULL, e), FC_COMPILE_FAILED, "compile-only syntax error");
        assert(e->compile_exit != 0 && e->run_exit == -1);
        expect(fc_open(d, path, FC_ENC_UTF8), FC_OK, "reopen after compile-only");
    }
    fc_new(d, FC_C);
    path_to(other, sizeof other, argv[1], "空 格/existing.c");
    file_write(other, "keep\n");
    expect(fc_save(d, other), FC_CONFLICT, "no overwrite of existing path");
    expect(fc_open(d, "/not-a-real-file.c", FC_ENC_UTF8), FC_IO, "bad open");
    assert(d->dirty && !d->has_path);
    expect(fc_open(d, other, FC_ENC_UTF8), FC_OK, "open existing c");
    expect(fc_save(d, other), FC_OK, "save unchanged");

    /* --- 0035: language detection, arbitrary text files, encoding, EOL --- */
    assert(fc_lang_of("a/main.c") == FC_C && fc_lang_of("a/main.cpp") == FC_CPP &&
           fc_lang_of("a/main.cc") == FC_CPP && fc_lang_of("a/util.h") == FC_HEADER &&
           fc_lang_of("a/util.hpp") == FC_HEADER && fc_lang_of("a/notes.txt") == FC_TEXT &&
           fc_lang_of("a/Makefile") == FC_TEXT);
    assert(fc_lang_of("a/readme.md") == FC_MD && fc_lang_of("a/readme.markdown") == FC_MD &&
           fc_lang_of("a/notes.MD") == FC_TEXT); /* case-sensitive */
    assert(!strcmp(fc_editor_lang(FC_C), "c") && !strcmp(fc_editor_lang(FC_HEADER), "cpp") &&
           !strcmp(fc_editor_lang(FC_TEXT), "text") && !strcmp(fc_editor_lang(FC_MD), "text"));
    assert(fc_lang_buildable(FC_C) && fc_lang_buildable(FC_CPP) &&
           !fc_lang_buildable(FC_HEADER) && !fc_lang_buildable(FC_TEXT) &&
           !fc_lang_buildable(FC_MD));

    /* Header opens with cpp highlighting language and refuses to build. */
    char header[FC_PATH_CAP];
    path_to(header, sizeof header, argv[1], "空 格/stale.h");
    file_write(header, "#pragma once\nint add(int a, int b);\n");
    expect(fc_open(d, header, FC_ENC_UTF8), FC_OK, "open header");
    assert(d->language == FC_HEADER && !d->dirty && strstr(d->text, "#pragma once"));
    expect(fc_build_run(d, "cc", "c++", NULL, e), FC_UNSUPPORTED, "header not buildable");
    expect(fc_save(d, header), FC_OK, "save unchanged header");

    /* Plain text file opens and saves. */
    char note[FC_PATH_CAP];
    path_to(note, sizeof note, argv[1], "空 格/README.txt");
    file_write(note, "hello 方寸\n");
    expect(fc_open(d, note, FC_ENC_UTF8), FC_OK, "open text");
    assert(d->language == FC_TEXT && !strcmp(d->text, "hello 方寸\n") && d->encoding == FC_ENC_UTF8);
    expect(fc_build_run(d, "cc", "c++", NULL, e), FC_UNSUPPORTED, "text not buildable");

    /* Markdown file opens, saves and never builds. */
    char md[FC_PATH_CAP];
    path_to(md, sizeof md, argv[1], "空 格/readme.md");
    file_write(md, "# 标题\n\n- [ ] 任务\n");
    expect(fc_open(d, md, FC_ENC_UTF8), FC_OK, "open markdown");
    assert(d->language == FC_MD && !d->dirty && strstr(d->text, "# 标题"));
    expect(fc_build_run(d, "cc", "c++", NULL, e), FC_UNSUPPORTED, "markdown not buildable");
    strcpy(d->text, "# 标题\n\n- [x] 任务\n"); d->dirty = 1;
    expect(fc_save(d, md), FC_OK, "save markdown");
    expect(fc_open(d, md, FC_ENC_UTF8), FC_OK, "reopen markdown");
    assert(strstr(d->text, "- [x] 任务"));

    /* Binary content is rejected and leaves no half-open document. */
    char bin[FC_PATH_CAP];
    path_to(bin, sizeof bin, argv[1], "空 格/blob.bin");
    FILE *bf = fopen(bin, "wb"); assert(bf);
    const char raw[4] = { 'a', 0, 'b', 'c' };
    assert(fwrite(raw, 1, 4, bf) == 4 && !fclose(bf));
    expect(fc_open(d, bin, FC_ENC_UTF8), FC_INVALID, "binary rejected");

    /* CRLF round-trip: in-memory LF, on-disk CRLF preserved. */
    char crlf[FC_PATH_CAP];
    path_to(crlf, sizeof crlf, argv[1], "空 格/win.c");
    file_write(crlf, "int main(void){\r\n  return 0;\r\n}\r\n");
    expect(fc_open(d, crlf, FC_ENC_UTF8), FC_OK, "open crlf");
    assert(d->eol == FC_EOL_CRLF && !strstr(d->text, "\r"));
    d->dirty = 1; strcpy(d->text, "int main(void){\n  return 1;\n}\n");
    expect(fc_save(d, crlf), FC_OK, "save crlf");
    char disk[128];
    FILE *rf = fopen(crlf, "rb"); assert(rf);
    size_t rn = fread(disk, 1, sizeof disk - 1, rf); fclose(rf); disk[rn] = 0;
    assert(!strcmp(disk, "int main(void){\r\n  return 1;\r\n}\r\n"));

    /* UTF-8 BOM is stripped on open. */
    char bom[FC_PATH_CAP];
    path_to(bom, sizeof bom, argv[1], "空 格/bom.h");
    file_write(bom, "﻿#pragma once\n");
    expect(fc_open(d, bom, FC_ENC_UTF8), FC_OK, "open bom");
    assert(!strncmp(d->text, "#pragma once", 12));

    /* GBK round-trip (valid UTF-8 wins; GBK only when UTF-8 fails). */
    char gbk[FC_PATH_CAP];
    path_to(gbk, sizeof gbk, argv[1], "空 格/gbk.txt");
    const char gbk_bytes[] = { (char)0xC4, (char)0xE3, (char)0xBA, (char)0xC3, '\n', 0 };
    file_write(gbk, gbk_bytes);
    expect(fc_open(d, gbk, FC_ENC_GBK), FC_OK, "open gbk");
    assert(d->encoding == FC_ENC_GBK && !strcmp(d->text, "你好\n"));
    d->dirty = 1; strcpy(d->text, "你好世界\n");
    expect(fc_save(d, gbk), FC_OK, "save gbk");
    rf = fopen(gbk, "rb"); assert(rf);
    rn = fread(disk, 1, sizeof disk - 1, rf); fclose(rf);
    const char want_gbk[] = { (char)0xC4, (char)0xE3, (char)0xBA, (char)0xC3,
                              (char)0xCA, (char)0xC0, (char)0xBD, (char)0xE7, '\n' };
    assert(rn == sizeof want_gbk && !memcmp(disk, want_gbk, rn));
    /* Re-reading as GBK with strict UTF-8 detection: the saved GBK is not valid UTF-8. */
    expect(fc_open(d, gbk, FC_ENC_GBK), FC_OK, "reopen gbk");
    assert(d->encoding == FC_ENC_GBK && !strcmp(d->text, "你好世界\n"));

    /* --- 0061: run config end-to-end (flags, libs, args, cwd, env) --- */
    {
        fc_build_config cfg;
        memset(&cfg, 0, sizeof cfg);
        char cfgpath[FC_PATH_CAP];
        path_to(cfgpath, sizeof cfgpath, argv[1], "空 格/cfg.c");
        fc_document *cd = calloc(1, sizeof *cd);
        fc_execution *ce = calloc(1, sizeof *ce);
        assert(cd && ce);
        fc_new(cd, FC_C);
        strcpy(cd->text,
               "#include <stdio.h>\n"
               "#include <stdlib.h>\n"
               "#include <unistd.h>\n"
               "int main(int argc, char **argv) {\n"
               "  char buf[2048];\n"
               "  printf(\"argc=%d flag=%d cwd=%s env=%s\\n\", argc, FC_CFG_ON,\n"
               "         getcwd(buf, sizeof buf), getenv(\"FC_CFG_TEST\"));\n"
               "  return 0;\n"
               "}\n");
        expect(fc_save(cd, cfgpath), FC_OK, "save cfg source");
        /* A bogus link library must reach the link line and fail the build. */
        cfg.extra_cflags = "-DFC_CFG_ON=1";
        cfg.link_libs = "-lno_such_fc_lib";
        expect(fc_build_run(cd, "cc", "c++", &cfg, ce), FC_COMPILE_FAILED, "bad link lib");
        assert(strstr(ce->build_output, "no_such_fc_lib"));
        cfg.link_libs = NULL;
        /* Run args, working dir and env all take effect. */
        cfg.run_args = "one two";
        cfg.run_cwd = argv[1];
        cfg.run_env = "FC_CFG_TEST=injected";
        expect(fc_build_run(cd, "cc", "c++", &cfg, ce), FC_OK, "cfg build run");
        assert(strstr(ce->run_output, "argc=3") && strstr(ce->run_output, "flag=1"));
        assert(strstr(ce->run_output, "cwd=") && strstr(ce->run_output, argv[1]));
        assert(strstr(ce->run_output, "env=injected"));
        /* Compile-only path carries the same flags without executing. */
        expect(fc_compile(cd, "cc", "c++", &cfg, ce), FC_OK, "cfg compile only");
        assert(ce->compile_exit == 0 && ce->run_exit == -1);
        free(cd); free(ce);
    }

    puts("PASS: C/C++ create, open, save, run, syntax/link errors, stale binary, missing compiler, nonzero exit, conflicts, UTF-8/space paths; header/text open, lang detect, binary reject, CRLF+BOM+GBK round-trips; 0061 run config flags/libs/args/cwd/env");
    free(d); free(e);
    return 0;
}
