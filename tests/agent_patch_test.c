/* ide_apply_patch 补丁后长度超过原文件时的堆越界回归（Win11 实机静默崩溃根因）。
   旧实现拿结果缓冲 cap 当文件缓冲上限：old 短、new 长且总长 <cap 时，
   memmove 直接写穿 malloc(size+1) 的堆块，UCRT 检出堆破坏后 __fastfail，
   进程无声消失且绕过异常过滤器日志。建议加 -fsanitize=address 运行。
   编译（macOS，仿 statusbar_gitlog_test）：
   clang -std=c99 -g -fsanitize=address -Ithird_party/cui -Ithird_party/cjson \
     -I. tests/agent_patch_test.c build/{single_file,process,log,project,ui_settings,\
     font_support,shortcuts,toolchain,git,agent,workspace_state,workspace_files,cJSON}.o \
     -o build/agent_patch_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -framework Foundation \
     -liconv -pthread
   运行：build/agent_patch_test <临时目录> */
#define CUI_NO_APP
#include "../third_party/cui/cui.c"
cui_app *cui_app_create(const cui_app_desc *d) { (void)d; return NULL; }
void cui_app_destroy(cui_app *a) { (void)a; }
bool cui_app_file_dialog(cui_app *a, const cui_file_dialog_opts *o, char *p, size_t c) { (void)a; (void)o; (void)p; (void)c; return false; }
void cui_app_follow_system_theme(cui_app *a, bool f) { (void)a; (void)f; }
bool cui_app_frame(cui_app *a) { (void)a; return true; }
void cui_app_quit(cui_app *a) { (void)a; }
void cui_app_set_frame_callback(cui_app *a, void (*fn)(cui_ctx *, void *), void *d) { (void)a; (void)fn; (void)d; }
void cui_app_set_title(cui_app *a, const char *t) { (void)a; (void)t; }
cui_ctx *cui_app_ui(cui_app *a) { (void)a; return NULL; }
#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char ws[FC_PATH_CAP], file[FC_PATH_CAP];

static void write_file(const char *content) {
    FILE *f = fopen(file, "wb");
    assert(f);
    fwrite(content, 1, strlen(content), f);
    fclose(f);
}

static char *read_file(void) {
    FILE *f = fopen(file, "rb");
    assert(f);
    static char buf[16384];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

/* 手工拼 args JSON，避免测试里再依赖被测量对象的转义逻辑。 */
static void patch(const char *rel, const char *old, const char *new, char *out, size_t cap) {
    cJSON *a = cJSON_CreateObject();
    cJSON_AddStringToObject(a, "path", rel);
    cJSON_AddStringToObject(a, "old", old);
    cJSON_AddStringToObject(a, "new", new);
    char *js = cJSON_PrintUnformatted(a);
    char root[FC_PATH_CAP];
    snprintf(root, sizeof root, "%s", ws);
    cJSON_Delete(a);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    snprintf(state.session.workspace, sizeof state.session.workspace, "%s", root);
    agent_execute_tool(&state, "ide_apply_patch", js, out, cap);
    free(js);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(ws, sizeof ws, "%s", argv[1]);
    snprintf(file, sizeof file, "%s/src", ws);
    { char dir[FC_PATH_CAP]; snprintf(dir, sizeof dir, "mkdir -p \"%s\"", file); assert(system(dir) == 0); }
    snprintf(file, sizeof file, "%s/src/main.c", ws);

    char out[4096];

    /* 用例 1（崩溃本体）：new 远长于 old，补丁后总长仍远小于结果缓冲 cap。
       旧实现在此写穿 size+1 的堆块。 */
    write_file("int main(){return 0;}\n");
    char big[512];
    memset(big, 'x', sizeof big - 1);
    big[sizeof big - 1] = 0;
    char grow[700];
    snprintf(grow, sizeof grow, "puts(\"%s\");", big);
    patch("src/main.c", "return 0;", grow, out, sizeof out);
    assert(!strncmp(out, "patched ", 8));
    assert(strstr(read_file(), grow) && "grown patch body missing");
    assert(strstr(read_file(), "int main(){puts(\"xxx"));
    assert(strstr(read_file(), "}\n"));

    /* 用例 2：new 短于 old（收缩）也要正确。 */
    write_file("int main(){puts(\"hello world hello world\");}\n");
    patch("src/main.c", "hello world hello world", "hi", out, sizeof out);
    assert(!strncmp(out, "patched ", 8));
    assert(!strcmp(read_file(), "int main(){puts(\"hi\");}\n"));

    /* 用例 3：old 为空即新建。 */
    snprintf(file, sizeof file, "%s/src/new.c", ws);
    patch("src/new.c", "", "// created\n", out, sizeof out);
    assert(!strncmp(out, "created ", 8));
    assert(!strcmp(read_file(), "// created\n"));

    /* 用例 4（0116 C2）：同串多处全部替换，响应带真实命中数。 */
    snprintf(file, sizeof file, "%s/src/main.c", ws);
    write_file("int main(){call(1);call(2);call(3);}\n");
    patch("src/main.c", "call(", "work(", out, sizeof out);
    assert(!strncmp(out, "patched ", 8));
    assert(strstr(out, "(3 occurrences replaced)"));
    assert(!strcmp(read_file(), "int main(){work(1);work(2);work(3);}\n"));

    /* 用例 5：0 命中不落盘，报错点名文件。 */
    write_file("int main(){return 0;}\n");
    patch("src/main.c", "call(", "work(", out, sizeof out);
    assert(!strncmp(out, "error: old text not found", 25));
    assert(!strcmp(read_file(), "int main(){return 0;}\n"));

    /* 用例 6：目录只读导致写失败时原文件字节不动——旧实现 fopen(full,"wb")
       会先把原文件截断破坏，随后 fwrite 才失败。 */
    write_file("int main(){return 0;}\n");
    char srcdir[FC_PATH_CAP];
    snprintf(srcdir, sizeof srcdir, "%s/src", ws);
    assert(chmod(srcdir, 0500) == 0);
    patch("src/main.c", "return 0;", "return 1;", out, sizeof out);
    assert(chmod(srcdir, 0700) == 0);
    assert(!strncmp(out, "error: cannot write", 19));
    assert(!strcmp(read_file(), "int main(){return 0;}\n"));

    /* 用例 7（0117 D8）：反斜杠形式的 ".." 逃逸拒绝。旧实现段界只切 '/'，
       "a\..\..\evil" 拼接后逃出工作区；正斜杠路径是既有基线不受影响。 */
    patch("a\\..\\..\\evil", "return 0;", "return 1;", out, sizeof out);
    assert(!strncmp(out, "error: path outside the workspace", 33));
    assert(!strcmp(read_file(), "int main(){return 0;}\n") && "escape must not touch anything");
    patch("a/../../evil", "return 0;", "return 1;", out, sizeof out);
    assert(!strncmp(out, "error: path outside the workspace", 33));
    patch("src/main.c", "return 0;", "return 3;", out, sizeof out);
    assert(!strncmp(out, "patched ", 8));
    assert(strstr(read_file(), "return 3;"));

    puts("PASS: ide_apply_patch grows the buffer instead of overrunning it");
    return 0;
}
