/* Fixed IDEA-style workspace: real CUI frame geometry and project-entry click.
   Includes the same draw_frame as the app without creating a native window. */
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
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

static bool rect_for_text(const char *s, cui_rect *r) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, s)) { *r = n->rect; return true; }
    }
    return false;
}

static bool rect_for_text_in(const char *s, cui_rect *r, cui_rect in) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, s) &&
            n->rect.x >= in.x - 1 && n->rect.x + n->rect.w <= in.x + in.w + 1) {
            *r = n->rect;
            return true;
        }
    }
    return false;
}

/* 0124：按容器 id 取矩形（与既有 editor-tabs 查法同款，无压作用域）。 */
static bool rect_for_id(const char *id, cui_rect *r) {
    cui_id want = cui_make_id(ui, id);
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].id == want) { *r = ui->nodes[i].rect; return true; }
    return false;
}

/* 0125：按图标字形找 rail 钮矩形。工具条有同名图标（如 PLAY），
   故要求字形节点的祖先链含 project-entry，父节点即按钮本体。 */
static bool rail_rect(const char *glyph, cui_rect *r) {
    cui_id entry = cui_make_id(ui, "project-entry");
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, glyph)) continue;
        int p = n->parent;
        if (p < 0) continue;
        for (int k = p; k >= 0; k = ui->nodes[k].parent)
            if (ui->nodes[k].id == entry) { *r = ui->nodes[p].rect; return true; }
    }
    return false;
}

static cui_rect tab_rect(void) {
    /* 0076：doc tab 文本节点只存 "##" 前的显示名；脏标记是圆点，不再拼 " *" */
    cui_rect r = {0};
    assert(rect_for_text(tab_name(&state, state.session.tabs[0]), &r));
    return r;
}

static cui_rect stripe_rect(void) {
    /* It is the only tall, narrow box starting at the left viewport edge. */
    for (int i = 0; i < ui->node_count; i++) {
        cui_rect r = ui->nodes[i].rect;
        if (r.x < 1 && r.w >= 47 && r.w <= 49 && r.h > 250) return r;
    }
    assert(!"narrow project stripe missing");
    return (cui_rect){0};
}

static void click_entry(void) {
    /* The project icon is the first button in the narrow stripe. */
    cui_rect stripe = stripe_rect();
    float x = stripe.x + stripe.w / 2, y = stripe.y + 26;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
}

static void click_rect(cui_rect r) {
    float x = r.x + r.w / 2, y = r.y + r.h / 2;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
}

static void check(int visible, int output, int zoom, float w, float h) {
    cui_set_viewport(ui, w, h, 1);
    state.ui.project_panel_visible = visible != 0;
    state.ui.bottom_visible = output != 0;
    state.ui.text_zoom_step = zoom;
    for (int i = 0; i < 4; i++) frame();
    assert(stripe_rect().w == 48);
    cui_rect tab = tab_rect(), marker;
    assert(tab.x > (visible ? 200 : 48));
    assert(tab.x + tab.w <= w + 1);
    /* 0076：文档标签页——doc tab 与代码编辑器外框均为直角，
       编辑器 join_tabs 后无外框且底色为 SURFACE，与标签条无缝融合 */
    {
        char title[FC_PATH_CAP + 16];
        snprintf(title, sizeof title, "%s##%u",
                 tab_name(&state, state.session.tabs[0]), state.session.tabs[0]->id);
        cui_push_id(ui, "doc-tabs");                    /* 与 draw_frame 同款作用域 */
        cui_id want_tab = cui_make_id(ui, title);
        cui_pop_id(ui);
        cui_push_id_int(ui, (int)state.session.tabs[0]->id);    /* 与 draw_editor 同款作用域 */
        cui_id want_ed = cui_make_id(ui, "source");
        cui_pop_id(ui);
        int seen_tab = 0, seen_ed = 0;
        cui_rect row = {0};
        for (int i = 0; i < ui->node_count; i++)
            if (ui->nodes[i].id == cui_make_id(ui, "editor-tabs")) { row = ui->nodes[i].rect; break; }
        assert(row.h > 0);
        for (int i = 0; i < ui->node_count; i++) {
            cui_node *n = &ui->nodes[i];
            if (n->id == want_tab) {
                assert(!n->radius.tl && !n->radius.tr);
                assert(n->rect.y == row.y);   /* 0078：flush_top，标签按钮顶到条上沿 */
                seen_tab = 1;
            } else if (n->id == want_ed) {
                assert(!n->radius.tl && !n->radius.tr && !n->radius.br && !n->radius.bl);
                assert(!n->border);
                assert(!memcmp(&n->bg, &ui->theme.colors[CUI_TOKEN_SURFACE], sizeof n->bg));
                seen_ed = 1;
            }
        }
        assert(seen_tab && seen_ed);
    }
    assert(rect_for_text(T(&state, UI_NO_FOLDER), &marker) == (visible != 0));
    if (visible) assert(marker.x >= 48 && marker.x < tab.x);
    assert(state.session.count == 1 && state.session.active == 0 && state.session.tabs[0]->doc.dirty);
    assert(state.ui.bottom_visible == (output != 0));
    if (output) {
        assert(rect_for_text(T(&state, UI_BUILD_TAB), &marker));
        assert(marker.y > tab.y && marker.y + marker.h < h);
    }
}

/* Walk up from the title text to the first ancestor flush with the right
   edge: that is the panel container itself. */
static cui_rect agent_panel_rect(const char *title, float w) {
    int i = -1;
    for (int n = 0; n < ui->node_count; n++)
        if (ui->nodes[n].text && !strcmp(ui->nodes[n].text, title)) { i = n; break; }
    assert(i >= 0);
    cui_rect t = ui->nodes[i].rect;
    for (;;) {
        /* the first flush-right ancestor of the title is the panel itself;
           narrow windows compress the panes, so no width floor here */
        cui_rect r = ui->nodes[i].rect;
        if (r.x + r.w >= w - 1 && r.x <= t.x && r.x + r.w >= t.x + t.w) return r;
        i = ui->nodes[i].parent;
        assert(i >= 0);
    }
}

/* Agent panel: docked right of the editor, and its visibility toggles.
   TRAE-style top bar: title left, icon tools right (new/history/search/
   save/close); the old bottom session row is gone. */
static void check_agent(int visible, float w, float h) {
    cui_set_viewport(ui, w, h, 1);
    state.ui.agent_panel_visible = visible != 0;
    for (int i = 0; i < 4; i++) frame();
    cui_rect title, tab = tab_rect();
    bool has = rect_for_text(T(&state, UI_AGENT_TITLE), &title);
    assert(has == (visible != 0));
    if (visible) {
        cui_rect panel = agent_panel_rect(T(&state, UI_AGENT_TITLE), w);
        assert(panel.x > tab.x + tab.w - 1);   /* panel starts right of the editor */
        assert(panel.x + panel.w <= w + 1);   /* inside the viewport */
        assert(title.x >= panel.x && title.x + title.w <= panel.x + panel.w + 1);
        cui_rect send;
        assert(rect_for_text(T(&state, UI_AGENT_SEND), &send));
        assert(send.x >= panel.x && send.x + send.w <= panel.x + panel.w + 1);
        assert(send.y > title.y);
        /* 顶栏右侧五个图标按钮，且横排位于标题右侧（图标字形与标签页
           关闭按钮重名，只在面板矩形内查找） */
        const char *tools[5] = { CUI_ICON_PLUS, CUI_ICON_HISTORY, CUI_ICON_SEARCH,
                                 CUI_ICON_SAVE, CUI_ICON_X };
        for (int i = 0; i < 5; i++) {
            cui_rect r;
            assert(rect_for_text_in(tools[i], &r, panel));
            assert(r.x > title.x && r.y < send.y);
        }
        /* 底部旧会话操作行已移除（原下拉占位文案不再出现） */
        cui_rect gone;
        assert(!rect_for_text(T(&state, UI_AGENT_SESSIONS), &gone));
    }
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
    new_file(&state, FC_C);
    check(1, 0, 0, 1200, 780);
    {   /* 左侧工具条：文件夹在顶部，Agent 图标钉在最底部 */
        cui_rect stripe = stripe_rect(), f, ag;
        assert(rect_for_text_in(CUI_ICON_FOLDER_OPEN, &f, stripe));
        assert(rect_for_text_in(CUI_ICON_SPARKLES, &ag, stripe));
        assert(f.y < ag.y);
        assert(ag.y + ag.h > stripe.y + stripe.h - 60);
    }
    {   /* 非仓库不画 Git 图标；is_repo 为真时分支与历史两图标依序出现（0073 回归） */
        cui_rect stripe = stripe_rect(), r;
        assert(!rect_for_text_in(CUI_ICON_GIT_BRANCH, &r, stripe));
        assert(!rect_for_text_in(CUI_ICON_HISTORY, &r, stripe));
        state.git.git_state.is_repo = true;
        frame();
        cui_rect f, br, hist, ag;
        stripe = stripe_rect();
        assert(rect_for_text_in(CUI_ICON_FOLDER_OPEN, &f, stripe));
        assert(rect_for_text_in(CUI_ICON_GIT_BRANCH, &br, stripe));
        assert(rect_for_text_in(CUI_ICON_HISTORY, &hist, stripe));
        assert(rect_for_text_in(CUI_ICON_SPARKLES, &ag, stripe));
        assert(f.y < br.y && br.y < hist.y && hist.y < ag.y);
        state.git.git_state.is_repo = false;
    }
    check_agent(1, 1200, 780);
    {   /* 顶栏历史按钮开合浮层（TRAE 风格会话入口） */
        cui_rect panel = agent_panel_rect(T(&state, UI_AGENT_TITLE), 1200), r;
        assert(rect_for_text_in(CUI_ICON_HISTORY, &r, panel));
        click_rect(r);
        assert(cui_popover_is_open(ui, "agent-hist-pop"));
        click_rect(r);
        assert(!cui_popover_is_open(ui, "agent-hist-pop"));
        assert(rect_for_text_in(CUI_ICON_SEARCH, &r, panel));
        click_rect(r);
        assert(cui_popover_is_open(ui, "agent-search-pop"));
        click_rect(r);
        assert(!cui_popover_is_open(ui, "agent-search-pop"));
    }
    check_agent(0, 1200, 780);
    check_agent(1, 932, 581);
    {   /* status bar indent widget renders with the default tab size */
        cui_rect r;
        assert(rect_for_text("4 空格", &r) && r.w > 0);
    }
    float open_tab_x = tab_rect().x;
    click_entry();
    assert(!state.ui.project_panel_visible);
    for (int i = 0; i < 3; i++) frame();
    float closed_tab_x = tab_rect().x;
    assert(open_tab_x - closed_tab_x > 150);
    assert(state.ui.sidebar_ratio == 0.22f);
    click_entry();
    assert(state.ui.project_panel_visible);
    for (int i = 0; i < 3; i++) frame();
    assert(tab_rect().x > closed_tab_x + 150);
    check(0, 1, 0, 1200, 780);
    check(1, 1, 0, 1200, 780);
    check(0, 0, 5, 678, 540);
    check(1, 0, 5, 678, 540);
    check(0, 1, 5, 932, 581);
    check(1, 1, 5, 932, 581);
    {   /* 0124：面板间距。窄条↔左面板为行 gap，精确等于设定值；
           工作区↔底部面板分居 content-v 两格，把手两侧各让 gap，
           间距随设定线性增大（差值＝2×Δgap，不锁把手宽度）。 */
        state.prefs.preferences.panel_gap = 0;
        check(1, 1, 0, 1200, 780);
        cui_rect stripe = stripe_rect(), panel, bottom, content;
        assert(rect_for_id("project-panel", &panel));
        assert(panel.x == stripe.x + stripe.w);
        assert(rect_for_id("workspace-layout", &content));
        assert(rect_for_id("bottom-panel", &bottom));
        float stack_gap0 = bottom.y - (content.y + content.h);
        state.prefs.preferences.panel_gap = 8;
        check(1, 1, 0, 1200, 780);
        stripe = stripe_rect();
        assert(rect_for_id("project-panel", &panel));
        assert(rect_for_id("workspace-layout", &content));
        assert(rect_for_id("bottom-panel", &bottom));
        assert(panel.x == stripe.x + stripe.w + 8);
        assert(bottom.y - (content.y + content.h) == stack_gap0 + 16);
        state.prefs.preferences.panel_gap = 6;
    }
    {   /* 0125：rail 下半区钮按页签切换底部工具窗——收起态点开、
           同页签再点收起、异页签点切页不收起。终端钮会起真实会话，不点。 */
        check(1, 0, 0, 1200, 780);
        cui_rect build, run;
        assert(rail_rect(CUI_ICON_PACKAGE, &build));
        assert(rail_rect(CUI_ICON_PLAY, &run));
        click_rect(build);
        assert(state.ui.bottom_visible && state.ui.bottom_tab == 0);
        click_rect(build);
        assert(!state.ui.bottom_visible);
        check(1, 1, 0, 1200, 780);
        state.ui.bottom_tab = 1;
        click_rect(build);
        assert(state.ui.bottom_visible && state.ui.bottom_tab == 0);
        click_rect(run);
        assert(state.ui.bottom_visible && state.ui.bottom_tab == 1);
    }
    remove_tab(&state, 0);
    {   /* 0078：无标签时 editor-tabs 行整体不构建，空态区顶到工具条下方 */
        for (int i = 0; i < 3; i++) frame();
        cui_id row = cui_make_id(ui, "editor-tabs");
        for (int i = 0; i < ui->node_count; i++)
            assert(ui->nodes[i].id != row);
    }
    cui_destroy(ui);
    puts("PASS: project entry click/toggle, flexible editor width, output and small zoom layouts");
    return 0;
}
