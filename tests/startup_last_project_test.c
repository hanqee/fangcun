/* “启动时打开上次项目”：判定条件（开关/最近列表为空/路径缺失/普通文件）、
   自动打开后恢复每项目工作区状态、失效时无副作用回退，以及选项外观页开关的
   渲染、点击切换与设置文件持久化。包含真实 CUI 帧驱动点击。
   Compile (macOS, after make; includes cui.c, so do not link build/cui.o):
   clang -std=c99 -O2 -Wall -Wextra -Ithird_party/cui -Ithird_party/cjson \
     -c tests/startup_last_project_test.c -o build/startup_last_project_test.o
   clang build/startup_last_project_test.o build/single_file.o build/process.o \
     build/log.o build/project.o build/ui_settings.o build/font_support.o \
     build/shortcuts.o build/toolchain.o build/git.o build/agent.o \
     build/workspace_state.o build/workspace_files.o build/cJSON.o \
     -o build/startup_last_project_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -liconv -pthread
   Run: build/startup_last_project_test <临时目录> */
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
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static cui_ctx *ui;
static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static void make_dir(const char *path) {
    assert(!mkdir(path, 0777) || errno == EEXIST);
}

static cui_rect label_rect(const char *text) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, text)) return n->rect;
    }
    assert(0 && "label not found");
    cui_rect zero = {0};
    return zero;
}

static void click_rect(cui_rect r) {
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    frame();
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char ws[FC_PATH_CAP], src[FC_PATH_CAP], main_c[FC_PATH_CAP], gone[FC_PATH_CAP];
    char note[FC_PATH_CAP], cfg[FC_PATH_CAP];
    assert(snprintf(ws, sizeof ws, "%s/ws", argv[1]) < (int)sizeof ws);
    assert(snprintf(src, sizeof src, "%s/src", ws) < (int)sizeof src);
    assert(snprintf(main_c, sizeof main_c, "%s/main.c", src) < (int)sizeof main_c);
    assert(snprintf(gone, sizeof gone, "%s/gone", ws) < (int)sizeof gone);
    assert(snprintf(note, sizeof note, "%s/notes.txt", ws) < (int)sizeof note);
    assert(snprintf(cfg, sizeof cfg, "%s/ui-settings.json", argv[1]) < (int)sizeof cfg);
    make_dir(ws);
    make_dir(src);
    write_file(main_c, "int main(void) { return 0; }\n");
    write_file(note, "note\n");

    /* 预置上次项目的工作区状态：一个打开的 main.c 标签 + 自定义布局。 */
    app_state *seed = calloc(1, sizeof *seed);
    assert(seed);
    seed->session.active = seed->session.pending_close = -1;
    seed->prefs.preferences = ui_default_settings();
    seed->session.last_message_key = UI_TEXT_COUNT;
    apply_workspace(seed, ws);
    open_path(seed, main_c);
    seed->ui.sidebar_ratio = 0.33f;
    seed->ui.project_panel_visible = true;
    ws_persist(seed);
    for (int i = 0; i < seed->session.count; i++) free(seed->session.tabs[i]);
    free(seed);

    /* === 判定：关闭开关 / 最近列表为空 / 路径缺失 / 首项是普通文件时都不打开且无副作用 === */
    app_state *a = calloc(1, sizeof *a);
    assert(a);
    a->session.active = a->session.pending_close = -1;
    a->prefs.preferences = ui_default_settings();
    a->session.last_message_key = UI_TEXT_COUNT;
    assert(a->prefs.preferences.open_last_project == 1);
    assert(!startup_open_last_project(a)); /* 最近列表为空 */
    snprintf(a->prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", ws);
    a->prefs.preferences.recent_count = 1;
    a->prefs.preferences.open_last_project = 0;
    assert(!startup_open_last_project(a)); /* 开关关闭 */
    assert(!a->session.workspace[0] && a->session.count == 0);
    a->prefs.preferences.open_last_project = 1;
    snprintf(a->prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", gone);
    assert(!startup_open_last_project(a)); /* 路径不存在 */
    snprintf(a->prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", note);
    assert(!startup_open_last_project(a)); /* 不是目录 */
    snprintf(a->prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", gone);
    snprintf(a->prefs.preferences.recent_folders[1], FC_PATH_CAP, "%s", ws);
    a->prefs.preferences.recent_count = 2;
    assert(!startup_open_last_project(a)); /* 只认最近首项，不回退到更旧的条目 */
    assert(!a->session.workspace[0]);
    assert(a->prefs.preferences.recent_count == 2 && !strcmp(a->prefs.preferences.recent_folders[0], gone));

    /* === 有效首项：自动打开并恢复工作区状态；最近列表保持去重后的原序 === */
    ui_note_recent_folder(&a->prefs.preferences, ws); /* ws 从第 2 位提到首位 */
    assert(!strcmp(a->prefs.preferences.recent_folders[0], ws));
    a->ui.welcome_page = true;
    assert(startup_open_last_project(a));
    assert(!strcmp(a->session.workspace, ws));
    assert(!a->ui.welcome_page);
    assert(a->session.count == 1 && a->session.tabs[0]->doc.has_path && !strcmp(a->session.tabs[0]->doc.path, main_c));
    assert(a->ui.sidebar_ratio == 0.33f && a->ui.project_panel_visible);
    assert(a->prefs.preferences.recent_count == 2 && !strcmp(a->prefs.preferences.recent_folders[0], ws));
    while (a->session.count) remove_tab(a, a->session.count - 1);
    free(a);

    /* === 选项对话框外观页：显示“启动”分段与开关，点击切换并写入设置文件 === */
    assert(snprintf(state.prefs.preferences_path, sizeof state.prefs.preferences_path, "%s", cfg)
           < (int)sizeof state.prefs.preferences_path);
    state.prefs.preferences_ready = true;
    state.prefs.preferences = ui_default_settings();
    state.prefs.preferences.open_last_project = 1;
    state.session.active = state.session.pending_close = -1;
    state.session.last_message_key = UI_TEXT_COUNT;
    state.ui.welcome_page = true;
    state.dlg.open[FC_DIALOG_OPTIONS] = true;
    state.dlg.options_page = 0;
    state.dlg.draft = state.prefs.preferences; /* open_options 的整表快照等价 */
    assert(ui_save_settings(cfg, state.prefs.preferences));

    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    cui_set_viewport(ui, 1200, 780, 1.0f);
    for (int i = 0; i < 3; i++) frame();

    cui_rect section = label_rect(T(&state, UI_SECTION_STARTUP));
    cui_rect sw = label_rect(T(&state, UI_OPEN_LAST_PROJECT));
    assert(section.w > 0 && section.h > 0 && sw.w > 0 && sw.h > 0);
    assert(sw.y >= section.y && sw.y - section.y < 60.0f); /* 开关位于“启动”分段下 */

    /* 0083 S1 草稿式：点开关只动草稿，prefs 与文件都不回写 */
    click_rect(sw);
    assert(state.dlg.draft.open_last_project == 0);
    assert(state.prefs.preferences.open_last_project == 1);
    ui_settings loaded;
    assert(ui_load_settings(cfg, &loaded) && loaded.open_last_project == 1);

    /* “应用”＝回写＋落盘一次，窗口保持打开 */
    click_rect(label_rect(T(&state, UI_COMPILER_APPLY)));
    assert(state.prefs.preferences.open_last_project == 0);
    assert(ui_load_settings(cfg, &loaded) && loaded.open_last_project == 0);
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);

    /* 再拨回开关，“确定”＝应用成功才关窗 */
    click_rect(label_rect(T(&state, UI_OPEN_LAST_PROJECT)));
    click_rect(label_rect(T(&state, UI_COMPILER_OK)));
    assert(!state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.prefs.preferences.open_last_project == 1);
    assert(ui_load_settings(cfg, &loaded) && loaded.open_last_project == 1);

    cui_destroy(ui);
    puts("PASS: startup opens last existing project and restores workspace state, falls back on disabled/missing/non-directory, and options draft toggles apply/OK with cancel-safe persistence");
    return 0;
}
