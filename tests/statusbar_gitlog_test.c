/* 复现：打开底部面板（现为构建输出／运行输出／提交记录统一的工具窗口）后，
   状态栏内容漂离视口底部。与 main_layout_test 同一套路：headless CUI ＋ 真实 draw_frame。 */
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
static float vw = 2000, vh = 1312;

static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

/* 状态栏容器是根节点的最后一个子节点；栏内文字自身留有余量，
   不能代表贴底位置，故直接断言容器。 */
static void check_statusbar_pinned(const char *tag) {
    for (int i = 0; i < 4; i++) frame();
    cui_rect r = {0};
    bool found = false;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->parent == 0 && n->next == -1) { r = n->rect; found = true; }
    }
    if (!found) { printf("FAIL %s: no last root child\n", tag); exit(1); }
    printf("%s: status bar at x=%.0f y=%.0f %.0fx%.0f (viewport %.0fx%.0f)\n",
           tag, r.x, r.y, r.w, r.h, vw, vh);
    /* 错位时状态栏会被吸进主区域行，最后一个根子变成通高的大容器；
       真正的状态栏是贴底的窄条，两者用高度区分。 */
    assert(r.h <= 60 && "status bar absorbed into main area");
    assert(r.x == 0 && r.w >= vw - 2 && "status bar drifted sideways");
    assert(r.y + r.h >= vh - 2 && "status bar drifted up");
}

/* 底部工具窗口的标签栏里是否出现了某个标签文案。 */
static bool has_bottom_tab(const char *text) {
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, text)) return true;
    return false;
}

int main(void) {
    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    state.prefs.preferences = ui_default_settings();
    state.session.last_message_key = UI_TEXT_COUNT;
    state.ui.sidebar_ratio = 0.22f;
    state.ui.agent_ratio = 0.70f;
    state.ui.bottom_ratio = 0.68f;
    new_file(&state, FC_CPP);
    snprintf(state.session.workspace, sizeof state.session.workspace, "%s", "/tmp/fc_statusbar_ws");
    state.git.git_state.is_repo = true;
    state.ui.bottom_visible = true;
    state.ui.bottom_tab = 2;
    state.ui.project_panel_visible = false;
    state.ui.agent_panel_visible = true;
    cui_set_viewport(ui, vw, vh, 1);
    check_statusbar_pinned("bottom panel on commit log");
    /* 统一后：同一个底部窗口内并列三个标签，切换标签不改变窗口占位。 */
    assert(has_bottom_tab(T(&state, UI_BUILD_TAB)));
    assert(has_bottom_tab(T(&state, UI_RUN_TAB)));
    assert(has_bottom_tab(T(&state, UI_GIT_LOG_PANEL)));

    /* 切到构建输出标签：状态栏仍贴底。 */
    state.ui.bottom_tab = 0;
    check_statusbar_pinned("bottom panel on build output");

    /* 对照：关闭底部窗口应始终正常 */
    state.ui.bottom_visible = false;
    check_statusbar_pinned("bottom panel closed");

    /* 小视口同样检查 */
    state.ui.bottom_visible = true;
    state.ui.bottom_tab = 2;
    vw = 1200; vh = 780;
    cui_set_viewport(ui, vw, vh, 1);
    check_statusbar_pinned("small viewport");

    cui_destroy(ui);
    puts("PASS: status bar stays pinned with the unified bottom panel");
    return 0;
}
