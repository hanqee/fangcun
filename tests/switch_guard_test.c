/* 0080 交互安全点修的 headless 回归：
   1) request_switch_workspace 脏标签先挂起确认，取消不改现场；
      确认后旧标签清空，新项目 workspace.json 不含旧项目路径（8.2/8.3）。
   2) create_from_page 同路径重选为无操作。
   3) fc_save 撞磁盘改动报 FC_CONFLICT，fc_save_over 按用户裁决强制覆盖（6.1）。
   4) ide_apply_patch 写盘后同步标签：干净标签重载，脏标签保留并提示（6.1）。
   编译（macOS，先 make 出对象；自带 CUI_NO_APP 打桩，故不得链 build/cui.o）：
   clang -std=c99 -O2 -Wall -Wextra -Wno-unused-function -Ithird_party/cui \
     -Ithird_party/cjson -Isrc -I. tests/switch_guard_test.c \
     build/{single_file,process,log,project,ui_settings,i18n,i18n_zh,i18n_en,\
     font_support,shortcuts,toolchain,git,agent_adam}.o build/adam/*.o \
     build/{workspace_state,workspace_files,cJSON}.o \
     -o build/switch_guard_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -framework Foundation -liconv -pthread
   运行：build/switch_guard_test <临时目录> */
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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static char *read_file(const char *path) {
    static char buf[65536];
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char dir_a[FC_PATH_CAP], dir_b[FC_PATH_CAP];
    char file_a[FC_PATH_CAP], json_b[FC_PATH_CAP];
    assert(snprintf(dir_a, sizeof dir_a, "%s/projA", argv[1]) < (int)sizeof dir_a);
    assert(snprintf(dir_b, sizeof dir_b, "%s/projB", argv[1]) < (int)sizeof dir_b);
    assert(snprintf(file_a, sizeof file_a, "%s/a.c", dir_a) < (int)sizeof file_a);
    assert(snprintf(json_b, sizeof json_b, "%s/.fangcun/workspace.json", dir_b) < (int)sizeof json_b);
    assert(!mkdir(dir_a, 0777) || errno == EEXIST);
    assert(!mkdir(dir_b, 0777) || errno == EEXIST);
    write_file(file_a, "int main(void){return 0;}\n");

    app_state *a = calloc(1, sizeof *a);
    assert(a);
    a->session.active = a->session.pending_close = -1;
    a->dlg.disk_conflict_tab = a->dlg.reload_tab_index = -1;
    a->prefs.preferences = ui_default_settings();
    a->session.last_message_key = UI_TEXT_COUNT;

    /* --- 1. 切换守护：脏标签先确认，取消不改现场 --- */
    apply_workspace(a, dir_a);
    open_path(a, file_a);
    strcpy(a->session.tabs[0]->doc.text, "int main(void){return 1;}\n"); /* 模拟编辑器改动 */
    a->session.tabs[0]->doc.dirty = 1;
    request_switch_workspace(a, dir_b, 0);
    assert(a->dlg.confirm_ws_switch && !strcmp(a->session.workspace, dir_a)); /* 挂起而非切换 */
    assert(a->session.count == 1 && a->session.tabs[0]->doc.dirty);
    /* 模拟取消：仅清标志与目标，工作区与标签原位。 */
    a->dlg.confirm_ws_switch = false;
    a->dlg.ws_switch_target[0] = 0;
    assert(!strcmp(a->session.workspace, dir_a) && a->session.count == 1 && a->session.tabs[0]->doc.dirty);
    /* 模拟“全部放弃并切换”（弹窗 DANGER 分支的续作）。 */
    a->dlg.ws_switch_post = 0;
    snprintf(a->dlg.ws_switch_target, sizeof a->dlg.ws_switch_target, "%s", dir_b);
    finish_workspace_switch(a);
    assert(!strcmp(a->session.workspace, dir_b) && a->session.count == 0); /* 脏标签已清空 */
    /* 污染检查（8.3）：B 的 workspace.json 不得出现 A 的路径或文件名。 */
    {
        char *js = read_file(json_b);
        assert(js && !strstr(js, dir_a) && !strstr(js, "a.c"));
    }

    /* --- 2. 重选当前文件夹为无操作 --- */
    request_switch_workspace(a, dir_b, 0);
    assert(!a->dlg.confirm_ws_switch && !strcmp(a->session.workspace, dir_b));

    /* --- 3. 保存冲突与强制覆盖（fc_save_over） --- */
    char file_b[FC_PATH_CAP];
    assert(snprintf(file_b, sizeof file_b, "%s/b.c", dir_b) < (int)sizeof file_b);
    write_file(file_b, "int b(void){return 0;}\n");
    open_path(a, file_b);
    editor_tab *tab = a->session.tabs[a->session.active];
    assert(!tab->doc.dirty);
    strcpy(tab->doc.text, "int b(void){return 2;}\n");
    tab->doc.dirty = 1;
    write_file(file_b, "int b(void){return 9;}\n"); /* 磁盘被外部改动 */
    a->dlg.disk_conflict = false;
    save_file(a); /* save_file 走冲突弹窗路径 */
    assert(a->dlg.disk_conflict && a->dlg.disk_conflict_tab == a->session.active);
    assert(tab->doc.dirty); /* 冲突时不落盘 */
    /* “保留我的版本”分支的等效动作： */
    assert(fc_save_over(&tab->doc, file_b) == FC_OK);
    assert(!tab->doc.dirty);
    assert(strstr(read_file(file_b), "return 2;"));
    /* 外部再改动后干净重载路径正常。 */
    write_file(file_b, "int b(void){return 5;}\n");
    strcpy(tab->doc.text, "int b(void){return 6;}\n");
    tab->doc.dirty = 1;
    a->dlg.confirm_reload = false;
    a->dlg.reload_tab_index = -1;
    request_reload(a);
    assert(a->dlg.confirm_reload && tab->doc.dirty); /* 脏标签先确认 */
    a->dlg.confirm_reload = false;
    assert(reload_tab(a, tab) && !tab->doc.dirty);
    assert(strstr(tab->doc.text, "return 5;"));

    /* --- 4. ide_apply_patch 写盘后同步标签 --- */
    /* 干净标签：补丁后编辑器立即可见新内容。 */
    a->session.active = 0;
    assert(!tab->doc.dirty);
    agent_execute_tool(a, "ide_apply_patch",
                       "{\"path\":\"b.c\",\"old\":\"return 5;\",\"new\":\"return 7;\"}",
                       a->session.message, sizeof a->session.message);
    assert(strstr(tab->doc.text, "return 7;") && !tab->doc.dirty);
    /* 脏标签：保留用户改动并提示裁决。 */
    strcpy(tab->doc.text, "int b(void){return 8;}\n");
    tab->doc.dirty = 1;
    agent_execute_tool(a, "ide_apply_patch",
                       "{\"path\":\"b.c\",\"old\":\"return 7;\",\"new\":\"return 3;\"}",
                       a->session.message, sizeof a->session.message);
    assert(strstr(tab->doc.text, "return 8;") && tab->doc.dirty);
    assert(a->session.last_message_key == UI_AGENT_PATCHED_DIRTY);
    assert(strstr(read_file(file_b), "return 3;")); /* 磁盘仍是补丁结果 */

    while (a->session.count) remove_tab(a, a->session.count - 1);
    free(a);
    puts("PASS: switch guard, cancel/discard, no cross-workspace pollution, "
         "same-folder no-op, save conflict arbitration, reload prompt, agent patch tab sync");
    return 0;
}
