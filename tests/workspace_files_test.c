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

    /* === 名称校验：空名、点、非法字符、首尾/结尾点、保留设备名、长度 === */
    assert(fc_ws_check_name(NULL) == FC_WS_NAME_EMPTY);
    assert(fc_ws_check_name("") == FC_WS_NAME_EMPTY);
    assert(fc_ws_check_name(".") == FC_WS_NAME_DOT);
    assert(fc_ws_check_name("..") == FC_WS_NAME_DOT);
    const char *bad_names[] = { "a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b",
                                "a>b", "a|b", "a\nb", "a\tb", "a\x7f" };
    for (size_t i = 0; i < sizeof bad_names / sizeof bad_names[0]; i++)
        assert(fc_ws_check_name(bad_names[i]) == FC_WS_NAME_INVALID_CHARS);
    assert(fc_ws_check_name(" lead") == FC_WS_NAME_TRAILING);
    assert(fc_ws_check_name("trail ") == FC_WS_NAME_TRAILING);
    assert(fc_ws_check_name("trail.") == FC_WS_NAME_TRAILING);
    assert(fc_ws_check_name(" ") == FC_WS_NAME_TRAILING);
    const char *reserved_names[] = { "CON", "con", "Con.txt", "prn.c", "AUX", "nul",
                                     "COM1", "com9.txt", "LPT1", "lpt9.log", "CON .txt" };
    for (size_t i = 0; i < sizeof reserved_names / sizeof reserved_names[0]; i++)
        assert(fc_ws_check_name(reserved_names[i]) == FC_WS_NAME_RESERVED);
    const char *good_names[] = { "a", "main.c", "中文 目录", "文件 名.c", ".gitignore",
                                 "a.b.c", "COM0", "COM10", "CONSOLE", "LPT0" };
    for (size_t i = 0; i < sizeof good_names / sizeof good_names[0]; i++)
        assert(fc_ws_check_name(good_names[i]) == FC_WS_NAME_OK);
    char long_name[300];
    memset(long_name, 'a', 255);
    long_name[255] = 0;
    assert(fc_ws_check_name(long_name) == FC_WS_NAME_OK);
    long_name[255] = 'a';
    long_name[256] = 0;
    assert(fc_ws_check_name(long_name) == FC_WS_NAME_TOO_LONG);

    /* === 新建文件/文件夹：成功、重名冲突、非法/越界拒绝 === */
    char outside[FC_PATH_CAP], outside_file[FC_PATH_CAP], linkout[FC_PATH_CAP];
    char created[FC_PATH_CAP], expected2[FC_PATH_CAP], folder[FC_PATH_CAP];
    assert(snprintf(outside, sizeof outside, "%s/outside", argv[1]) < (int)sizeof outside);
    assert(snprintf(outside_file, sizeof outside_file, "%s/keep.txt", outside)
           < (int)sizeof outside_file);
    assert(snprintf(linkout, sizeof linkout, "%s/linkout", ws) < (int)sizeof linkout);
    make_dir(outside);
    write_file(outside_file, "keep\n");
    assert(symlink(outside, linkout) == 0);

    assert(fc_ws_create_file(ws, ws, "新建 文件.c", created, sizeof created) == FC_OK);
    assert(snprintf(expected2, sizeof expected2, "%s/新建 文件.c", ws) < (int)sizeof expected2);
    assert(!strcmp(created, expected2));
    assert(fc_ws_exists(created) && !fc_ws_is_dir(created));
    assert(fc_ws_create_file(ws, ws, "新建 文件.c", created, sizeof created) == FC_CONFLICT);
    assert(fc_ws_create_file(ws, ws, "bad/name.c", created, sizeof created) == FC_INVALID);
    assert(fc_ws_create_file(ws, ws, "CON", created, sizeof created) == FC_INVALID);
    assert(fc_ws_create_file(ws, ws, "tiny.c", created, 4) == FC_INVALID);
    assert(fc_ws_create_file(ws, linkout, "escape.c", created, sizeof created) == FC_INVALID);
    assert(snprintf(expected2, sizeof expected2, "%s/escape.c", outside)
           < (int)sizeof expected2);
    assert(!fc_ws_exists(expected2));
    assert(fc_ws_create_file(ws, outside, "escape2.c", created, sizeof created) == FC_INVALID);
    assert(snprintf(expected2, sizeof expected2, "%s/escape2.c", outside)
           < (int)sizeof expected2);
    assert(!fc_ws_exists(expected2));

    assert(fc_ws_create_folder(ws, ws, "新 目录", folder, sizeof folder) == FC_OK);
    assert(snprintf(expected2, sizeof expected2, "%s/新 目录", ws) < (int)sizeof expected2);
    assert(!strcmp(folder, expected2) && fc_ws_is_dir(folder));
    assert(fc_ws_create_folder(ws, ws, "新 目录", folder, sizeof folder) == FC_CONFLICT);
    assert(fc_ws_create_file(ws, folder, "inner file.c", created, sizeof created) == FC_OK);
    assert(fc_ws_is_dir(folder));

    /* === 重命名：保留内容、同目录冲突、同名无操作、非法与越界拒绝 === */
    write_file(created, "int value = 1;\n");
    char renamed[FC_PATH_CAP];
    assert(fc_ws_rename(ws, created, "改名 后.c", renamed, sizeof renamed) == FC_OK);
    assert(snprintf(expected2, sizeof expected2, "%s/新 目录/改名 后.c", ws)
           < (int)sizeof expected2);
    assert(!strcmp(renamed, expected2));
    assert(!fc_ws_exists(created) && fc_ws_exists(renamed));
    char text[128];
    read_all(renamed, text, sizeof text);
    assert(!strcmp(text, "int value = 1;\n"));

    char a_txt[FC_PATH_CAP], b_txt[FC_PATH_CAP], tmp_out[FC_PATH_CAP];
    assert(snprintf(a_txt, sizeof a_txt, "%s/a.txt", ws) < (int)sizeof a_txt);
    assert(snprintf(b_txt, sizeof b_txt, "%s/b.txt", ws) < (int)sizeof b_txt);
    write_file(a_txt, "A\n");
    write_file(b_txt, "B\n");
    assert(fc_ws_rename(ws, a_txt, "b.txt", tmp_out, sizeof tmp_out) == FC_CONFLICT);
    assert(fc_ws_exists(a_txt) && fc_ws_exists(b_txt));
    assert(fc_ws_rename(ws, a_txt, "a.txt", tmp_out, sizeof tmp_out) == FC_OK);
    assert(fc_ws_exists(a_txt));
    assert(fc_ws_rename(ws, a_txt, "bad/name", tmp_out, sizeof tmp_out) == FC_INVALID);
    assert(fc_ws_exists(a_txt));
    assert(fc_ws_rename(ws, a_txt, "CON", tmp_out, sizeof tmp_out) == FC_INVALID);
    assert(fc_ws_rename(ws, linkout, "linkout2", tmp_out, sizeof tmp_out) == FC_INVALID);
    assert(fc_ws_exists(linkout));
    assert(fc_ws_rename(ws, ws, "ws2", tmp_out, sizeof tmp_out) == FC_INVALID);
    assert(fc_ws_exists(ws));
    char nope[FC_PATH_CAP];
    assert(snprintf(nope, sizeof nope, "%s/no-such.txt", ws) < (int)sizeof nope);
    assert(fc_ws_rename(ws, nope, "x.txt", tmp_out, sizeof tmp_out) == FC_IO);

    char rd[FC_PATH_CAP], rd_file[FC_PATH_CAP], rd_new[FC_PATH_CAP];
    assert(snprintf(rd, sizeof rd, "%s/rd", ws) < (int)sizeof rd);
    assert(snprintf(rd_file, sizeof rd_file, "%s/nested.txt", rd) < (int)sizeof rd_file);
    assert(fc_ws_create_folder(ws, ws, "rd", rd, sizeof rd) == FC_OK);
    write_file(rd_file, "nested\n");
    assert(fc_ws_rename(ws, rd, "rd renamed", rd_new, sizeof rd_new) == FC_OK);
    assert(!fc_ws_exists(rd) && fc_ws_exists(rd_new));
    assert(snprintf(expected2, sizeof expected2, "%s/nested.txt", rd_new)
           < (int)sizeof expected2);
    assert(fc_ws_exists(expected2));

    /* === 删除：文件、递归目录、不跟随符号链接、拒绝工作区外与根自身 === */
    assert(fc_ws_delete(ws, a_txt) == FC_OK);
    assert(!fc_ws_exists(a_txt));
    assert(fc_ws_delete(ws, a_txt) == FC_IO);
    assert(fc_ws_exists(b_txt));

    char delroot[FC_PATH_CAP], del_inner[FC_PATH_CAP], del_nested[FC_PATH_CAP];
    char del_deep[FC_PATH_CAP], del_link[FC_PATH_CAP];
    assert(snprintf(delroot, sizeof delroot, "%s/delroot", ws) < (int)sizeof delroot);
    assert(snprintf(del_inner, sizeof del_inner, "%s/inner file.txt", delroot)
           < (int)sizeof del_inner);
    assert(snprintf(del_nested, sizeof del_nested, "%s/nested", delroot)
           < (int)sizeof del_nested);
    assert(snprintf(del_deep, sizeof del_deep, "%s/deep.txt", del_nested)
           < (int)sizeof del_deep);
    assert(snprintf(del_link, sizeof del_link, "%s/outlink", delroot)
           < (int)sizeof del_link);
    assert(fc_ws_create_folder(ws, ws, "delroot", delroot, sizeof delroot) == FC_OK);
    assert(fc_ws_create_folder(ws, delroot, "nested", del_nested, sizeof del_nested) == FC_OK);
    write_file(del_inner, "inner\n");
    write_file(del_deep, "deep\n");
    assert(symlink(outside, del_link) == 0);
    assert(fc_ws_delete(ws, delroot) == FC_OK);
    assert(!fc_ws_exists(delroot));
    assert(fc_ws_exists(outside_file)); /* 链接目标与外部文件未被跟随删除 */
    assert(fc_ws_exists(outside) && fc_ws_exists(outside_file));

    char del_link2[FC_PATH_CAP];
    assert(snprintf(del_link2, sizeof del_link2, "%s/del_link2", ws) < (int)sizeof del_link2);
    assert(symlink(outside, del_link2) == 0);
    assert(fc_ws_delete(ws, del_link2) == FC_OK);
    assert(!fc_ws_exists(del_link2) && fc_ws_exists(outside_file));

    assert(fc_ws_delete(ws, outside_file) == FC_INVALID);
    assert(fc_ws_exists(outside_file));
    assert(fc_ws_delete(ws, ws) == FC_INVALID);
    assert(fc_ws_exists(ws));
    char root_slash[FC_PATH_CAP + 2];
    assert(snprintf(root_slash, sizeof root_slash, "%s/", ws) < (int)sizeof root_slash);
    assert(fc_ws_delete(ws, root_slash) == FC_INVALID);
    assert(fc_ws_exists(ws));
    char escape_path[FC_PATH_CAP + 32];
    assert(snprintf(escape_path, sizeof escape_path, "%s/../outside", ws)
           < (int)sizeof escape_path);
    assert(fc_ws_delete(ws, escape_path) == FC_INVALID);
    assert(fc_ws_exists(outside_file));
    assert(fc_ws_delete(ws, renamed) == FC_OK);
    assert(!fc_ws_exists(renamed));
    assert(fc_ws_delete(ws, rd_new) == FC_OK);
    assert(!fc_ws_exists(rd_new));

    /* === 移动：跨目录、同目录无操作、冲突、移入自身、越界拒绝、目录随内容 === */
    char mv_dir[FC_PATH_CAP], mv_target[FC_PATH_CAP], mv_file[FC_PATH_CAP], mv_out[FC_PATH_CAP];
    char mv_taken[FC_PATH_CAP], mv_self[FC_PATH_CAP], mv_self_inner[FC_PATH_CAP];
    assert(snprintf(mv_dir, sizeof mv_dir, "%s/mv 目录", ws) < (int)sizeof mv_dir);
    assert(snprintf(mv_target, sizeof mv_target, "%s/目标 dir", ws) < (int)sizeof mv_target);
    assert(snprintf(mv_file, sizeof mv_file, "%s/mv file.c", mv_dir) < (int)sizeof mv_file);
    assert(snprintf(mv_taken, sizeof mv_taken, "%s/taken.c", mv_target) < (int)sizeof mv_taken);
    assert(snprintf(mv_self, sizeof mv_self, "%s/mvdir", ws) < (int)sizeof mv_self);
    assert(snprintf(mv_self_inner, sizeof mv_self_inner, "%s/into", mv_self)
           < (int)sizeof mv_self_inner);
    assert(fc_ws_create_folder(ws, ws, "mv 目录", mv_dir, sizeof mv_dir) == FC_OK);
    assert(fc_ws_create_folder(ws, ws, "目标 dir", mv_target, sizeof mv_target) == FC_OK);
    assert(fc_ws_create_folder(ws, ws, "mvdir", mv_self, sizeof mv_self) == FC_OK);
    assert(fc_ws_create_folder(ws, mv_self, "into", mv_self_inner, sizeof mv_self_inner) == FC_OK);
    write_file(mv_file, "int mv = 1;\n");
    write_file(mv_taken, "taken\n");
    char mv_loser[FC_PATH_CAP];
    assert(snprintf(mv_loser, sizeof mv_loser, "%s/taken.c", mv_dir) < (int)sizeof mv_loser);
    write_file(mv_loser, "loser\n");

    assert(fc_ws_move(ws, mv_file, mv_target, mv_out, sizeof mv_out) == FC_OK);
    assert(snprintf(expected2, sizeof expected2, "%s/mv file.c", mv_target)
           < (int)sizeof expected2);
    assert(!strcmp(mv_out, expected2) && !fc_ws_exists(mv_file) && fc_ws_exists(mv_out));
    read_all(mv_out, text, sizeof text);
    assert(!strcmp(text, "int mv = 1;\n"));

    /* 同目录移动是无操作成功。 */
    assert(fc_ws_move(ws, mv_out, mv_target, mv_file, sizeof mv_file) == FC_OK);
    assert(!strcmp(mv_file, mv_out) && fc_ws_exists(mv_out));

    /* 目标已有同名条目：冲突且不移动。 */
    assert(fc_ws_move(ws, mv_loser, mv_target, mv_out, sizeof mv_out) == FC_CONFLICT);
    assert(fc_ws_exists(mv_loser));
    read_all(mv_taken, text, sizeof text);
    assert(!strcmp(text, "taken\n"));

    /* 目录连同内容移动。 */
    char mv_deep[FC_PATH_CAP], mv_deep_after[FC_PATH_CAP];
    assert(snprintf(mv_deep, sizeof mv_deep, "%s/deep inner.txt", mv_self) < (int)sizeof mv_deep);
    write_file(mv_deep, "deep\n");
    assert(fc_ws_move(ws, mv_self, mv_target, mv_out, sizeof mv_out) == FC_OK);
    assert(snprintf(expected2, sizeof expected2, "%s/mvdir", mv_target) < (int)sizeof expected2);
    assert(!strcmp(mv_out, expected2) && !fc_ws_exists(mv_self));
    assert(snprintf(mv_deep_after, sizeof mv_deep_after, "%s/deep inner.txt", mv_out)
           < (int)sizeof mv_deep_after);
    assert(fc_ws_exists(mv_deep_after));

    /* 目录不能移入自身或其子目录。 */
    assert(fc_ws_move(ws, mv_out, mv_out, mv_file, sizeof mv_file) == FC_INVALID);
    char mv_into[FC_PATH_CAP];
    assert(snprintf(mv_into, sizeof mv_into, "%s/into", mv_out) < (int)sizeof mv_into);
    assert(fc_ws_move(ws, mv_out, mv_into, mv_file, sizeof mv_file) == FC_INVALID);
    assert(fc_ws_exists(mv_out) && fc_ws_exists(mv_into));

    /* 越界拒绝：源是逃逸符号链接、目标目录在工作区外、移动根自身。 */
    assert(fc_ws_move(ws, linkout, mv_target, mv_out, sizeof mv_out) == FC_INVALID);
    assert(fc_ws_exists(linkout));
    assert(fc_ws_move(ws, mv_taken, outside, mv_out, sizeof mv_out) == FC_INVALID);
    assert(fc_ws_exists(mv_taken));
    assert(fc_ws_move(ws, ws, mv_target, mv_out, sizeof mv_out) == FC_INVALID);
    assert(fc_ws_exists(ws));
    char mv_nope[FC_PATH_CAP];
    assert(snprintf(mv_nope, sizeof mv_nope, "%s/mv-nope.txt", ws) < (int)sizeof mv_nope);
    assert(fc_ws_move(ws, mv_nope, mv_target, mv_out, sizeof mv_out) == FC_IO);

    assert(!setenv("PATH", old_path, 1));
    puts("PASS: workspace files validate names, create/rename/move/delete inside the root, refuse conflicts and escapes, move without following symlinks, and delete without following symlinks");
    return 0;
}
