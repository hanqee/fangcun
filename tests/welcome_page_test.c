/* 0104：欢迎页 1:1 复刻 IDEA 空态的回归测试。断言左导航列宽 276、
   四个导航项（项目/自定义/插件/学习）齐全且顺序正确、行高 43、
   空态标题与两行说明、三张 74×74 纯图标卡片（首卡 accent 描边、
   文字在卡片下方）、齿轮按钮位于导航列左下、"新建单文件"快捷行
   不再渲染、插件/学习占位页与自定义直开选项对话框，以及欢迎帧结束后
   主题 token 与字号完整还原。 */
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

static cui_node *find_text(const char *s) {
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, s)) return &ui->nodes[i];
    return NULL;
}

static cui_node *find_node(cui_id id) {
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].id == id) return &ui->nodes[i];
    return NULL;
}

static void click_center(cui_node *n) {
    cui_input_mouse_move(ui, n->rect.x + n->rect.w / 2, n->rect.y + n->rect.h / 2);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
}

static void click_nav(const char *label) {
    cui_node *t = find_text(label);
    assert(t);
    cui_node *item = &ui->nodes[t->parent];
    click_center(item);
}

int main(void) {
    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    state.prefs.preferences = ui_default_settings();
    state.session.last_message_key = UI_TEXT_COUNT;
    state.ui.welcome_page = true;
    state.prefs.preferences.recent_count = 0;
    cui_set_viewport(ui, 1100, 720, 1.0f);

    /* 记录欢迎帧外的主题 token 与字号，帧后必须原样还原。 */
    cui_theme *th = cui_theme_get(ui);
    cui_color saved_default[5];
    float saved_sizes[4] = { th->text_body, th->nav_h, th->nav_pad, th->radius_surface };
    for (int i = 0; i < 5; i++) saved_default[i] = th->colors[FC_WELCOME_TOKENS[i]];

    for (int i = 0; i < 3; i++) frame();

    /* 1. 左导航列宽 276，品牌标题与版本号在列内。 */
    cui_node *brand = find_node(cui_make_id(ui, "welcome-brand"));
    assert(brand && brand->rect.w > 274 && brand->rect.w < 278);
    assert(find_text(fc_brand_title()));
    assert(find_text(FC_VERSION_STRING));

    /* 2. 四个导航项齐全，纵向顺序＝项目、自定义、插件、学习；行高 43。 */
    const char *navs[4] = { "项目", "自定义", "插件", "学习" };
    float last_y = -1.0f;
    for (int i = 0; i < 4; i++) {
        cui_node *t = find_text(navs[i]);
        assert(t && "welcome nav item missing");
        assert(t->rect.y > last_y && "welcome nav items out of order");
        last_y = t->rect.y;
        cui_node *item = &ui->nodes[t->parent];
        assert(item->rect.h > 41 && item->rect.h < 45);
    }

    /* 3. 空态标题与两行说明（zh 基准表）。 */
    assert(find_text("欢迎访问 方寸C/C++"));
    assert(find_text("从头创建新项目。"));
    assert(find_text("从磁盘或版本控制中打开现有项目。"));

    /* 4. 三张 74×74 纯图标卡片；首卡带 accent 描边（selected，浅色覆写后即 JetBrains 蓝），
       卡片文字渲染在卡片下缘之外。 */
    const char *cards[3] = { "welcome-new-project", "welcome-open", "welcome-clone" };
    const char *card_labels[3] = { "新建项目", "打开", "克隆仓库" };
    for (int i = 0; i < 3; i++) {
        cui_node *c = find_node(cui_make_id(ui, cards[i]));
        assert(c && "welcome card missing");
        assert(c->rect.w > 72 && c->rect.w < 76);
        assert(c->rect.h > 72 && c->rect.h < 76);
        bool accent = c->border_color.r == 0x42 && c->border_color.g == 0x76 && c->border_color.b == 0xE8;
        if (i == 0) assert(accent);
        else assert(!accent);
        cui_node *lbl = find_text(card_labels[i]);
        assert(lbl && "welcome card label missing");
        assert(lbl->rect.y >= c->rect.y + c->rect.h);
    }

    /* 5. 齿轮按钮在导航列左下角（IDEA 口径），"新建单文件"快捷行不再渲染。 */
    bool gear_ok = false;
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, CUI_ICON_SETTINGS) &&
            ui->nodes[i].rect.x < 80.0f && ui->nodes[i].rect.y > 720.0f - 80.0f) gear_ok = true;
    assert(gear_ok && "welcome gear not at bottom-left");
    assert(!find_text("或新建单文件直接开始："));
    assert(!find_text("C 文件"));
    assert(!find_text("C++ 文件"));

    /* 6. 主题 token 与字号在欢迎帧后完整还原。 */
    for (int i = 0; i < 5; i++) {
        assert(th->colors[FC_WELCOME_TOKENS[i]].r == saved_default[i].r);
        assert(th->colors[FC_WELCOME_TOKENS[i]].g == saved_default[i].g);
        assert(th->colors[FC_WELCOME_TOKENS[i]].b == saved_default[i].b);
        assert(th->colors[FC_WELCOME_TOKENS[i]].a == saved_default[i].a);
    }
    assert(th->text_body == saved_sizes[0]);
    assert(th->nav_h == saved_sizes[1]);
    assert(th->nav_pad == saved_sizes[2]);
    assert(th->radius_surface == saved_sizes[3]);

    /* 7. 点"插件"切占位页：卡片消失、占位文本出现；点"项目"切回。 */
    click_nav("插件");
    assert(state.ui.welcome_nav == 1);
    assert(find_text("此页面即将推出。"));
    assert(!find_node(cui_make_id(ui, "welcome-clone")));
    click_nav("学习");
    assert(state.ui.welcome_nav == 2);
    assert(find_text("此页面即将推出。"));
    click_nav("项目");
    assert(state.ui.welcome_nav == 0);
    assert(find_node(cui_make_id(ui, "welcome-new-project")));

    /* 8. 点"自定义"：直接打开选项对话框，导航选中态不变。 */
    state.dlg.open[FC_DIALOG_OPTIONS] = false;
    click_nav("自定义");
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.ui.welcome_nav == 0);
    state.dlg.open[FC_DIALOG_OPTIONS] = false;

    /* 9. 列表态不回退：有最近项目时搜索框与行卡片仍在。 */
    state.prefs.preferences.recent_count = 2;
    snprintf(state.prefs.preferences.recent_folders[0], FC_PATH_CAP, "/tmp/fc_104_alpha");
    snprintf(state.prefs.preferences.recent_folders[1], FC_PATH_CAP, "/tmp/fc_104_beta");
    for (int i = 0; i < 3; i++) frame();
    assert(find_node(cui_make_id(ui, "welcome-search")));
    assert(find_node(cui_make_id(ui, "welcome-row-0")));
    assert(find_node(cui_make_id(ui, "welcome-row-1")));

    puts("PASS: welcome page mirrors the IDEA empty state (276px nav, four 43px items, three 74x74 icon-only cards with labels below and accent-selected first, gear bottom-left, no single-file row, nav pages and palette restore)");
    return 0;
}
