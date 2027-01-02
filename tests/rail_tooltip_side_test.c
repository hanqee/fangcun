/* 0131：左侧 rail 按钮的工具提示改放按钮右侧；其余控件仍在上方。
   复用真实 draw_frame（CUI_NO_APP），注入鼠标悬停并测量提示浮层矩形。 */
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
#include <math.h>
#include <stdio.h>
#include <string.h>

static cui_ctx *ui;

static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

/* 按图标字形找 rail 钮矩形（同 main_layout_test：祖先链须含 project-entry）。 */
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

static bool glyph_rect(const char *glyph, cui_rect *r) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, glyph)) continue;
        int p = n->parent;
        if (p < 0) continue;
        *r = ui->nodes[p].rect;
        return true;
    }
    return false;
}

/* 悬停到矩形中心并跑够冷延时（0.55s ≈ 34 帧）。 */
static void hover(cui_rect r, int frames) {
    cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2);
    for (int i = 0; i < frames; i++) frame();
}

/* 提示浮层矩形：cui__tooltip_render 的浮层根 id 固定为 0x7001718u。 */
static bool tooltip_rect(cui_rect *r) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->id == 0x7001718u && n->rect.w > 0) { *r = n->rect; return true; }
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
    state.ui.sidebar_ratio = 0.22f;
    state.ui.agent_ratio = 0.70f;
    new_file(&state, FC_C);
    cui_set_viewport(ui, 1200, 780, 1);
    for (int i = 0; i < 4; i++) frame();

    /* 1) rail 顶部按钮：提示出现在按钮右侧、纵向居中。 */
    cui_rect btn;
    assert(rail_rect(CUI_ICON_FOLDER_OPEN, &btn));
    hover(btn, 60);
    cui_rect tip;
    assert(tooltip_rect(&tip));
    assert(tip.x >= btn.x + btn.w - 1);
    assert(fabs((tip.y + tip.h / 2) - (btn.y + btn.h / 2)) < 4.0f);

    /* 2) 移到 rail 下半区按钮（同侧语义，热延时）：仍在右侧。 */
    cui_rect btn2;
    assert(rail_rect(CUI_ICON_SPARKLES, &btn2));
    hover(btn2, 10);
    assert(tooltip_rect(&tip));
    assert(tip.x >= btn2.x + btn2.w - 1);

    /* 3) 非贴左缘控件（工具条保存钮）：提示仍走上下方位。
       工具条贴近顶缘时库内会翻到下方，故只断言不在按钮右侧。 */
    cui_rect save;
    assert(glyph_rect(CUI_ICON_SAVE, &save));
    assert(save.x >= 48);
    hover(save, 10);
    assert(tooltip_rect(&tip));
    assert(tip.x < save.x + save.w - 1);

    puts("PASS");
    return 0;
}
