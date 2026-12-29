/* Markdown tab: untitled label, editor+preview split geometry, toggle off.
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

/* The tab-bar toggle button shares the preview header text; the header is
   the last match, rendered after the button. */
static bool rect_for_text_last(const char *s, cui_rect *r) {
    bool found = false;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, s)) { *r = n->rect; found = true; }
    }
    return found;
}

/* The tab-bar toggle button shares the preview header text, so count both. */
static int count_text(const char *s) {
    int n = 0;
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, s)) n++;
    return n;
}

/* The editor pane: a wide box sitting left of the preview header. */
static bool editor_pane_left_of(cui_rect preview) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_rect r = ui->nodes[i].rect;
        if (r.w > 250 && r.h > 200 && r.x + r.w <= preview.x + 1 && r.x < preview.x)
            return true;
    }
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

    new_file(&state, FC_MD);
    assert(state.session.count == 1 && state.session.tabs[0]->doc.language == FC_MD);
    assert(state.session.tabs[0]->doc.dirty && strstr(state.session.tabs[0]->doc.text, "# Markdown"));
    cui_set_viewport(ui, 1200, 780, 1);
    for (int i = 0; i < 4; i++) frame();
    cui_rect tab;
    assert(rect_for_text(T(&state, UI_UNTITLED_MD), &tab));
    assert(count_text(T(&state, UI_MD_PREVIEW)) == 0); /* 0076: 切换按钮改为眼睛图标，无文案 */
    cui_rect eye;
    assert(rect_for_text(CUI_ICON_EYE, &eye));         /* 标签条右侧的预览切换图标在位 */

    /* Preview on: the editor stays and the preview pane docks right of it. */
    set_md_preview(&state, state.session.tabs[0], true);
    for (int i = 0; i < 4; i++) frame();
    cui_rect preview;
    assert(rect_for_text_last(T(&state, UI_MD_PREVIEW), &preview));
    assert(count_text(T(&state, UI_MD_PREVIEW)) == 1); /* 仅预览面板标题 */
    assert(rect_for_text(T(&state, UI_UNTITLED_MD), &tab));
    assert(editor_pane_left_of(preview));
    assert(preview.x > 48 && preview.x + preview.w <= 1201);

    /* A second md tab keeps its own preview flag. */
    new_file(&state, FC_MD);
    assert(state.session.count == 2 && !state.session.tabs[1]->md_preview);
    set_md_preview(&state, state.session.tabs[1], true);
    state.session.active = 1;
    for (int i = 0; i < 4; i++) frame();
    assert(rect_for_text(T(&state, UI_UNTITLED_MD), &tab));
    assert(state.session.tabs[0]->md_preview && state.session.tabs[1]->md_preview);

    /* Toggle off restores the plain editor. */
    state.session.tabs[1]->md_preview = false;
    for (int i = 0; i < 4; i++) frame();
    assert(count_text(T(&state, UI_MD_PREVIEW)) == 0);
    remove_tab(&state, 1);
    remove_tab(&state, 0);
    cui_destroy(ui);
    puts("PASS: Markdown tab label, template, editor+preview split geometry, per-tab toggle");
    return 0;
}
