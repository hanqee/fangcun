/* workspace_files: reveal in file manager argument mapping, missing-tool
   reporting and non-existent path refusal using a fake open/xdg-open script.
   Compile (macOS, after make):
   clang -std=c99 -O2 -Wall -Wextra -c tests/workspace_files_test.c \
     -o build/workspace_files_test.o
   clang build/workspace_files_test.o build/workspace_files.o build/process.o \
     build/log.o build/toolchain.o build/single_file.o -liconv \
     -o build/workspace_files_test
   Run: build/workspace_files_test <临时目录> */
#include "../src/workspace_files.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static void make_dir(const char *path) {
    assert(!mkdir(path, 0777) || errno == EEXIST);
}

static void write_script(const char *path) {
    write_file(path, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$FC_OPEN_LOG\"\nexit 0\n");
    assert(!chmod(path, 0755));
}

static void read_all(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = fread(out, 1, cap - 1, f);
    out[n] = 0;
    assert(!ferror(f));
    fclose(f);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char ws[FC_PATH_CAP], sub[FC_PATH_CAP], file[FC_PATH_CAP], missing[FC_PATH_CAP];
    char bin[FC_PATH_CAP], empty[FC_PATH_CAP], log[FC_PATH_CAP], script[FC_PATH_CAP];
    assert(snprintf(ws, sizeof ws, "%s/ws", argv[1]) < (int)sizeof ws);
    assert(snprintf(sub, sizeof sub, "%s/sub", ws) < (int)sizeof sub);
    assert(snprintf(file, sizeof file, "%s/hello.txt", ws) < (int)sizeof file);
    assert(snprintf(missing, sizeof missing, "%s/nope.txt", ws) < (int)sizeof missing);
    assert(snprintf(bin, sizeof bin, "%s/bin", argv[1]) < (int)sizeof bin);
    assert(snprintf(empty, sizeof empty, "%s/empty", argv[1]) < (int)sizeof empty);
    assert(snprintf(log, sizeof log, "%s/open.log", argv[1]) < (int)sizeof log);
    assert(snprintf(script, sizeof script, "%s/open", bin) < (int)sizeof script);
    make_dir(ws);
    make_dir(sub);
    make_dir(bin);
    make_dir(empty);
    write_file(file, "hello\n");
    write_script(script);
    assert(snprintf(script, sizeof script, "%s/xdg-open", bin) < (int)sizeof script);
    write_script(script);

    char old_path[FC_PATH_CAP] = "";
    const char *env_path = getenv("PATH");
    if (env_path) snprintf(old_path, sizeof old_path, "%s", env_path);
    char path_env[FC_PATH_CAP * 2];
    assert(snprintf(path_env, sizeof path_env, "%s:%s", bin, old_path) < (int)sizeof path_env);
    assert(!setenv("PATH", path_env, 1));
    assert(!setenv("FC_OPEN_LOG", log, 1));

    char got[FC_PATH_CAP * 2];
    char expected[FC_PATH_CAP * 2];

    /* Revealing a file selects it in its parent folder. */
    assert(fc_ws_reveal(file, false) == FC_OK);
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", file) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));

    /* Revealing a directory also selects it; open_directory opens it directly. */
    assert(fc_ws_reveal(sub, false) == FC_OK);
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", sub) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));

    assert(fc_ws_reveal(sub, true) == FC_OK);
    read_all(log, got, sizeof got);
    assert(snprintf(expected, sizeof expected, "%s\n", sub) < (int)sizeof expected);
    assert(!strcmp(got, expected));

    /* open_directory only opens directories; a file still gets revealed. */
    assert(fc_ws_reveal(file, true) == FC_OK);
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", file) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));

    /* Missing path is refused before launching the helper. */
    assert(!remove(log));
    assert(fc_ws_reveal(missing, false) == FC_IO);
    assert(access(log, F_OK) != 0);

    /* No helper on PATH maps to FC_TOOL_MISSING. */
    assert(!setenv("PATH", empty, 1));
    assert(fc_ws_reveal(file, false) == FC_TOOL_MISSING);
    assert(!setenv("PATH", path_env, 1));
    assert(fc_ws_reveal(file, false) == FC_OK);
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", file) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));

    assert(!setenv("PATH", old_path, 1));
    puts("PASS: workspace reveal maps reveal/open arguments, refuses missing paths and reports a missing file-manager helper");
    return 0;
}
