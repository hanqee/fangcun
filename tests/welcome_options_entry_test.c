/* 0107：欢迎页齿轮/"所有设置..."入口必须走 open_options 正式入口。
   绕过入口时草稿未快照（全零），ui_validate_settings 恒失败，
   表现为"应用/确定"皆无效果、选项窗关不掉。
   编译（macOS，先 make 出对象；自带 CUI_NO_APP 打桩，故不得链 build/cui.o）：
   见 .temp/run_tests2.sh 的 NO_CUI 分支。
   运行：build/t_welcome_options_entry_test <临时目录> */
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
#include <string.h>

static cui_ctx *ui;
static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_welcome_frame(ui, NULL);
    cui_end_frame(ui);
}

static bool rect_for_text(const char *s, cui_rect *r) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, s)) { *r = n->rect; return true; }
    }
    return false;
}

static bool item_rect(const char *s, cui_rect *r) {
    for (int i = 0; i < 20; i++) {
        if (rect_for_text(s, r)) return true;
        frame();
    }
    return rect_for_text(s, r);
}

static void click_rect(cui_rect r) {
    float x = r.x + r.w / 2, y = r.y + r.h / 2;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
}

int main(int argc, char **argv) {
    assert(argc > 1);
    char cfg[FC_PATH_CAP];
    snprintf(cfg, sizeof cfg, "%s/ui-settings.json", argv[1]);
    remove(cfg);

    cui_ctx_desc desc;
    memset(&desc, 0, sizeof desc);
    ui = cui_create(&desc);
    assert(ui);
    cui_set_viewport(ui, 1100, 720, 1.0f);

    memset(&state, 0, sizeof state);
    state.session.active = -1;
    state.session.pending_close = -1;
    state.session.last_message_key = UI_TEXT_COUNT;
    state.prefs.preferences = ui_default_settings();
    strcpy(state.session.toolchains.kits[0].cc, "/usr/bin/cc");
    strcpy(state.session.toolchains.kits[0].cxx, "/usr/bin/c++");
    strcpy(state.session.toolchains.kits[0].version, "stub 1.0");
    strcpy(state.session.toolchains.cmake, "/usr/bin/cmake");
    state.session.toolchains.count = 1;
    snprintf(state.prefs.preferences_path, sizeof state.prefs.preferences_path, "%s", cfg);
    state.prefs.preferences_ready = true;
    state.ui.welcome_nav = 3;   /* 自定义页：齿轮与"所有设置..."都在这里 */

    for (int i = 0; i < 4; i++) frame();

    /* 1) 自定义页"所有设置..."入口：草稿须为 prefs 的快照，不得是全零残留 */
    cui_rect all;
    assert(item_rect(T(&state, UI_CS_ALL_SETTINGS), &all));
    click_rect(all);
    for (int i = 0; i < 5; i++) frame();
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.dlg.draft.tab_size == state.prefs.preferences.tab_size);
    assert(state.dlg.draft.tab_size > 0);

    /* 2) 页脚"应用"：改主题后点击应整表回写并落盘，窗口保持打开 */
    cui_rect light, apply, ok;
    assert(item_rect(T(&state, UI_LIGHT), &light));
    click_rect(light);
    assert(item_rect(T(&state, UI_COMPILER_APPLY), &apply));
    click_rect(apply);
    for (int i = 0; i < 3; i++) frame();
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);        /* 应用不关窗 */
    assert(state.prefs.preferences.theme == UI_THEME_LIGHT);
    ui_settings disk;
    assert(ui_load_settings(cfg, &disk) && disk.theme == UI_THEME_LIGHT);

    /* 1b) 0108：导航树扁平——编辑器无子行；点进去后正文合并呈现，面包屑单级 */
    cui_rect ed, sub;
    assert(item_rect(T(&state, UI_EDITOR_PAGE), &ed));
    assert(!rect_for_text(T(&state, UI_EDITOR_GENERAL), &sub));   /* 无"常规"子行 */
    assert(!rect_for_text(T(&state, UI_SECTION_FONT), &sub));     /* 无"字体"子行 */
    assert(!rect_for_text(T(&state, UI_EDITOR_EOL), &sub));      /* 无"编码换行"子行 */
    click_rect(ed);
    for (int i = 0; i < 5; i++) frame();
    assert(state.dlg.options_page == 2);
    assert(rect_for_text(T(&state, UI_SECTION_FONT), &sub));       /* 字体小节并入正文 */
    assert(rect_for_text(T(&state, UI_TAB_WIDTH_LABEL), &sub));   /* Tab 宽度仍在 */
    assert(rect_for_text(T(&state, UI_UTF8_LABEL), &sub));        /* 默认编码仍在 */
    {
        int n = 0;
        for (int i = 0; i < ui->node_count; i++)
            if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, T(&state, UI_EDITOR_PAGE))) n++;
        assert(n == 2);                                           /* 导航行＋面包屑，无"› 子页"级联 */
    }

    /* 3) 页脚"确定"：提交成功即关窗 */
    assert(item_rect(T(&state, UI_COMPILER_OK), &ok));
    click_rect(ok);
    for (int i = 0; i < 3; i++) frame();
    assert(!state.dlg.open[FC_DIALOG_OPTIONS]);

    puts("PASS: welcome options entry");
    return 0;
}
