/* 0083 S4：Agent 面板模型切换先确认后落地——复用重建弹窗、取消零改动、
   确认后销毁会话并清 agent_block_count（原路径漏清）；面板默认收起初值。 */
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
    bool hit = false;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        /* 取最靠下的同名节点：选择器收起后列表项可能残留一帧在显示区上方 */
        if (n->text && !strcmp(n->text, s) && (!hit || n->rect.y > r->y)) { *r = n->rect; hit = true; }
    }
    return hit;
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

/* 在面板里把模型选到 name：点开选择器，再点列表项。
   确认弹窗会打断选择器的收起动画，弹层内部开合态可能残留一次点击，故重试。 */
static void pick_model(const char *name) {
    cui_rect r;
    assert(item_rect(state.prefs.preferences.models[state.agent.agent_model_sel].name, &r));
    for (int attempt = 0; attempt < 3; attempt++) {
        click_rect(r);
        for (int i = 0; i < 5; i++) frame();
        if (rect_for_text(name, &r)) break;
    }
    assert(item_rect(name, &r));
    click_rect(r);
    for (int i = 0; i < 5; i++) frame();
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

    /* 7.1 的默认收起是 fangcun_main 启动初值（无头不可达），由截图冒烟核验；
       此处显式展开面板以渲染模型选择器。 */
    state.ui.agent_panel_visible = true;
    state.prefs.preferences.model_count = 2;
    snprintf(state.prefs.preferences.models[0].name,
             sizeof state.prefs.preferences.models[0].name, "%s", "m0");
    snprintf(state.prefs.preferences.models[1].name,
             sizeof state.prefs.preferences.models[1].name, "%s", "m1");
    state.prefs.preferences.default_model = 0;
    state.agent.agent_model_sel = 0;
    state.agent.agent = fc_agent_start("openai", "https://example.invalid/v1",
                                       "k", "m0", "s", 0);
    assert(state.agent.agent);
    state.agent.agent_block_count = 1;
    cui_set_viewport(ui, 1400, 800, 1);
    for (int i = 0; i < 4; i++) frame();

    /* 7.2：有活会话的切换先弹确认，状态一律不动 */
    pick_model("m1");
    assert(state.dlg.open[FC_DIALOG_AGENT_REBUILD]);
    assert(state.dlg.agent_switch_pending == 2);
    assert(state.agent.agent != NULL);
    assert(state.agent.agent_model_sel == 0);
    assert(state.agent.agent_block_count == 1);

    /* 取消＝中止切换：会话、选择、消息块全保持 */
    cui_rect btn;
    assert(item_rect(T(&state, UI_CANCEL), &btn));
    click_rect(btn);
    for (int i = 0; i < 5; i++) frame();
    assert(!state.dlg.open[FC_DIALOG_AGENT_REBUILD]);
    assert(state.dlg.agent_switch_pending == 0);
    assert(state.agent.agent != NULL);
    assert(state.agent.agent_model_sel == 0);
    assert(state.agent.agent_block_count == 1);

    /* 再切换并确认：销毁会话、切到 m1、清空漏掉的 block_count 与 sid */
    pick_model("m1");
    assert(state.dlg.open[FC_DIALOG_AGENT_REBUILD]);
    assert(state.dlg.agent_switch_pending == 2);
    assert(item_rect(T(&state, UI_COMPILER_OK), &btn));
    click_rect(btn);
    for (int i = 0; i < 5; i++) frame();
    assert(!state.dlg.open[FC_DIALOG_AGENT_REBUILD]);
    assert(state.dlg.agent_switch_pending == 0);
    assert(state.agent.agent == NULL);
    assert(state.agent.agent_model_sel == 1);
    assert(state.agent.agent_block_count == 0);
    assert(state.agent.agent_sid[0] == 0);

    /* 无活会话时切换直接落地，不弹确认 */
    pick_model("m0");
    assert(!state.dlg.open[FC_DIALOG_AGENT_REBUILD]);
    assert(state.dlg.agent_switch_pending == 0);
    assert(state.agent.agent_model_sel == 0);

    puts("PASS: agent model switch confirm");
    return 0;
}
