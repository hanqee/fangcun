/* Layout bounds: dialog bodies scroll and clip instead of overflowing the
   window (round 3, screenshot 4). At max zoom every interactive node's visible
   area stays inside the viewport and the footer stays fully visible. */
#define CUI_NO_APP
#include "../third_party/cui/cui.c"
/* main.c only reaches these through fangcun_app_main, which this test never
   calls; the stubs satisfy the linker without a platform app. */
cui_app *cui_app_create(const cui_app_desc *d) { (void)d; return 0; }
void cui_app_destroy(cui_app *a) { (void)a; }
bool cui_app_file_dialog(cui_app *a, const cui_file_dialog_opts *o, char *p, size_t c) { (void)a; (void)o; (void)p; (void)c; return 0; }
void cui_app_follow_system_theme(cui_app *a, bool f) { (void)a; (void)f; }
bool cui_app_frame(cui_app *a) { (void)a; return 1; }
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

static const float VW = 1200, VH = 780;

/* Effective visible rect: the node itself intersected with every clipping
   ancestor. Empty means hidden (scrolled/clip-folded); a nonempty result may
   still lie outside the viewport, which is what the caller checks. */
static int effective_rect(cui_ctx *ui, cui_node *n, cui_rect *out) {
    cui_rect r = n->rect;
    for (int p = n->parent; p >= 0; p = ui->nodes[p].parent) {
        cui_node *a = &ui->nodes[p];
        if (!(a->flags & (CUI_NF_CLIP | CUI_NF_SCROLL_X | CUI_NF_SCROLL_Y))) continue;
        if (r.x < a->rect.x) { r.w -= a->rect.x - r.x; r.x = a->rect.x; }
        if (r.y < a->rect.y) { r.h -= a->rect.y - r.y; r.y = a->rect.y; }
        if (r.x + r.w > a->rect.x + a->rect.w) r.w = a->rect.x + a->rect.w - r.x;
        if (r.y + r.h > a->rect.y + a->rect.h) r.h = a->rect.y + a->rect.h - r.y;
        if (r.w <= 0 || r.h <= 0) { *out = r; return 0; }
    }
    *out = r;
    return r.w > 0 && r.h > 0;
}

static int run_page(int kind, int zoom) {
    cui_ctx_desc desc;
    memset(&desc, 0, sizeof desc);
    cui_ctx *ui = cui_create(&desc);
    assert(ui);
    cui_set_viewport(ui, VW, VH, 1.0f);
    memset(&state, 0, sizeof state);
    state.active = -1;
    state.pending_close = -1;
    state.last_message_key = UI_TEXT_COUNT;
    state.preferences = ui_default_settings();
    strcpy(state.toolchains.suites[0].cc, "/usr/bin/clang");
    strcpy(state.toolchains.suites[0].cxx, "/usr/bin/clang++");
    strcpy(state.toolchains.suites[0].version, "Apple clang version 17 (test)");
    strcpy(state.toolchains.suites[0].target, "arm64-apple-darwin24");
    strcpy(state.toolchains.cmake, "/opt/homebrew/bin/cmake");
    strcpy(state.toolchains.cmake_version, "cmake version 4.0 (test)");
    state.toolchains.count = 1;
    sync_dialog_choices(&state);
    new_file(&state, FC_C);
    state.text_zoom_step = zoom;
    if (kind >= 0) {
        state.new_page_open = true;
        state.new_kind = kind;
    } else {
        state.options_dialog_open = true;
        state.options_page = kind == -2;
    }
    int interactive_bad = 0, body_scrolls = 0, footer_ok = 0;
    const char *cancel = ui_text(state.preferences.language, UI_CANCEL);
    /* The new page footer offers 创建, the options pages offer 应用. */
    const char *confirm = ui_text(state.preferences.language, kind >= 0 ? UI_CREATE : UI_COMPILER_APPLY);
    float cancel_bottom = 0, confirm_bottom = 0;
    for (int frame = 0; frame < 6; frame++) {
        cui_begin_frame(ui, 1.0f / 60);
        apply_text_scale(&state, ui);
        draw_frame(ui, NULL);
        cui_end_frame(ui);
    }
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        cui_rect vis;
        if (n->flags & CUI_NF_SCROLL_Y) {
            /* The tab bar scrolls without clipping; the dialog body column
               (scroll_y + clip) is the one the fix added. */
            assert(n->rect.y >= -0.5f && n->rect.x >= -0.5f &&
                   n->rect.x + n->rect.w <= VW + 0.5f && n->rect.y + n->rect.h <= VH + 0.5f);
            if (n->flags & CUI_NF_CLIP) body_scrolls++;
        }
        if (n->flags & CUI_NF_INTERACTIVE) {
            int visible = effective_rect(ui, n, &vis);
            if (visible && (vis.x < -0.5f || vis.y < -0.5f ||
                            vis.x + vis.w > VW + 0.5f || vis.y + vis.h > VH + 0.5f))
                interactive_bad++;
        }
        if (n->text && !strcmp(n->text, cancel)) { cancel_bottom = n->rect.y + n->rect.h; footer_ok |= 1; }
        if (n->text && !strcmp(n->text, confirm)) { confirm_bottom = n->rect.y + n->rect.h; footer_ok |= 2; }
    }
    /* The footer must exist and sit fully inside the viewport. */
    if (footer_ok != 3) interactive_bad++;
    else if (cancel_bottom > VH + 0.5f || confirm_bottom > VH + 0.5f) interactive_bad++;
    assert(body_scrolls == 1);       /* the dialog body's clip+scroll column */
    cui_destroy(ui);
    return interactive_bad;
}

int main(void) {
    int failures = 0;
    for (int zoom = 0; zoom <= 5; zoom += 5)
        for (int kind = 0; kind < 4; kind++) {
            int bad = run_page(kind, zoom);
            if (bad) printf("new page kind %d zoom %d: %d node(s) escape the viewport\n", kind, zoom, bad);
            failures += bad;
        }
    for (int zoom = 0; zoom <= 5; zoom += 5)
        for (int page = 0; page < 2; page++) {
            int bad = run_page(page ? -2 : -1, zoom);
            if (bad) printf("options page %d zoom %d: %d node(s) escape the viewport\n", page, zoom, bad);
            failures += bad;
        }
    if (failures) { printf("FAIL: %d layout escape(s)\n", failures); return 1; }
    puts("PASS: dialog bodies clip+scroll; interactive nodes and footers stay inside the viewport at default and max zoom");
    return 0;
}
