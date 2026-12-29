/* 0077: the code editor's right-click context menu — popup anchoring, the
   select-all command path through cui_code_editor_exec, disabled Undo with an
   empty history, and suppression over the gutter and outside the text. */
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

/* The editor's interactive lines node (id = "source" ^ the editor's line salt),
   inside the active tab's id scope, same as draw_editor builds it. */
static cui_rect lines_rect(void) {
    cui_push_id_int(ui, (int)state.session.tabs[0]->id);
    cui_id id = cui_make_id(ui, "source") ^ 0xED1B0D1u;
    cui_pop_id(ui);
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].id == id) return ui->nodes[i].rect;
    assert(!"editor lines node missing");
    return (cui_rect){0};
}

static cui__ed_state *ed_state(void) {
    cui_push_id_int(ui, (int)state.session.tabs[0]->id);
    cui__ed_state *s = cui__ed_get(ui, "source");
    cui_pop_id(ui);
    return s;
}

static void rclick(float x, float y) {
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, false); frame();
}

static void click_rect(cui_rect r) {
    float x = r.x + r.w / 2, y = r.y + r.h / 2;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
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
    new_file(&state, FC_C);
    cui_set_viewport(ui, 1200, 780, 1);
    for (int i = 0; i < 4; i++) frame();

    cui_rect r;
    assert(!rect_for_text(T(&state, UI_CTX_COPY), &r));   /* 无右键不弹菜单 */

    cui_rect ed = lines_rect();
    assert(ed.w > 250 && ed.h > 120);
    float tx = ed.x + ed.w * 0.4f, ty = ed.y + 16;

    /* 右键命中正文：菜单弹出且条目齐全，纵向排列 */
    rclick(tx, ty);
    cui_rect undo, redo, cut, copy, sel, find, wrap;
    assert(rect_for_text(T(&state, UI_CTX_UNDO), &undo));
    assert(rect_for_text(T(&state, UI_CTX_REDO), &redo));
    assert(rect_for_text(T(&state, UI_CTX_CUT), &cut));
    assert(rect_for_text(T(&state, UI_CTX_COPY), &copy));
    assert(rect_for_text(T(&state, UI_CTX_SELECT_ALL), &sel));
    assert(rect_for_text(T(&state, UI_CTX_FIND), &find));
    assert(rect_for_text(T(&state, UI_SOFT_WRAP_LABEL), &wrap));
    assert(undo.y < copy.y && copy.y < sel.y && sel.y < find.y && find.y < wrap.y);

    /* 点“全选”：先等浮层动画落位再取 rect；pending 命令在下一帧走键盘同款路径 */
    for (int i = 0; i < 15; i++) frame();
    assert(rect_for_text(T(&state, UI_CTX_SELECT_ALL), &sel));
    click_rect(sel);
    frame();
    cui__ed_state *st = ed_state();
    assert(st->ed.anchor == 0);
    assert(st->ed.cursor == (int)strlen(state.session.tabs[0]->doc.text));
    for (int i = 0; i < 15; i++) frame();   /* 退出动画放完再确认菜单收起 */
    assert(!rect_for_text(T(&state, UI_CTX_COPY), &r));    /* 命令后菜单收起 */

    /* 全选后在选区内右键：光标语义取 VSCode，选区保留；“撤销”无历史被禁用，
       点击不改状态 */
    rclick(tx, ty + 40);
    st = ed_state();   /* 状态表可能在后续帧扩容，指针每轮重新取 */
    assert(st->ed.anchor == 0 &&
           st->ed.cursor == (int)strlen(state.session.tabs[0]->doc.text));
    for (int i = 0; i < 15; i++) frame();
    assert(rect_for_text(T(&state, UI_CTX_UNDO), &undo));
    int before = ed_state()->ed.cursor;
    click_rect(undo);
    frame();
    assert(ed_state()->ed.cursor == before);

    /* 用一次区外左键收起可能残留的浮层，等退出动画放完再验行号槽与编辑区外不弹菜单 */
    click_rect((cui_rect){ ed.x + ed.w * 0.4f, ed.y + ed.h + 8, 4, 4 });
    for (int i = 0; i < 15; i++) frame();
    rclick(ed.x + 4, ty);
    for (int i = 0; i < 3; i++) frame();
    assert(!rect_for_text(T(&state, UI_CTX_COPY), &r));

    /* 编辑区之外（底部面板一带）的右键也不弹 */
    rclick(ed.x + ed.w * 0.4f, ed.y + ed.h + 8);
    for (int i = 0; i < 3; i++) frame();
    assert(!rect_for_text(T(&state, UI_CTX_COPY), &r));

    /* 0092：构建输出含本篇诊断时，gutter 圆点绘制路径走通（headless 只验不崩、
       既有节点仍在）。 */
    {
        editor_tab *tab = state.session.tabs[0];
        snprintf(tab->doc.path, sizeof tab->doc.path, "/ws/main.c");
        tab->doc.has_path = 1;
        snprintf(tab->execution.build_output, sizeof tab->execution.build_output,
                 "/ws/main.c:1:1: error: expected ';'\n/ws/main.c:2: warning: x\n");
        cui_diag_mark m[8];
        int n = collect_diag_marks(tab->execution.build_output, "", tab->doc.path, m, 8);
        assert(n == 2 && m[0].line == 1 && m[0].severity == 0 &&
               m[1].line == 2 && m[1].severity == 1);
        for (int i = 0; i < 3; i++) frame();
        assert(lines_rect().w > 250);   /* 编辑区正常渲染 */
    }

    remove_tab(&state, 0);
    cui_destroy(ui);
    puts("PASS: editor right-click menu (popup, select-all, disabled undo, gutter/outside suppression)");
    return 0;
}
