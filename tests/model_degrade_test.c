/* 0083 S6（3.5）：模型校验失败后的降级保存——"忽略校验仍保存"写草稿带
   unverified 位、列表行出警示、随应用落盘且重载保真；旧文件无键回落 false。 */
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

static void click_text(const char *s) {
    cui_rect r;
    for (int i = 0; i < 20; i++) {
        if (rect_for_text(s, &r)) break;
        frame();
    }
    assert(rect_for_text(s, &r));
    float x = r.x + r.w / 2, y = r.y + r.h / 2;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
}

int main(int argc, char **argv) {
    const char *cfg = argc > 1 ? argv[1] : "/tmp/fc_model_degrade.json";
    char cfgpath[1024];
    snprintf(cfgpath, sizeof cfgpath, "%s/settings.json", cfg);

    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    state.prefs.preferences = ui_default_settings();
    state.prefs.preferences.model_count = 0;
    state.prefs.preferences.default_model = -1;
    state.session.last_message_key = UI_TEXT_COUNT;
    new_file(&state, FC_C);

    /* 打开选项窗模型页，摆出"校验已失败"的表单态 */
    state.dlg.draft = state.prefs.preferences;
    state.dlg.open[FC_DIALOG_OPTIONS] = true;
    state.dlg.options_page = 4;
    state.dlg.dialog_edit_index = FC_MODEL_MAX;
    state.dlg.dialog_model_provider = FC_AGENT_OPENAI;
    snprintf(state.dlg.dialog_model_name, sizeof state.dlg.dialog_model_name, "%s", "degrade-m");
    snprintf(state.dlg.dialog_model_id, sizeof state.dlg.dialog_model_id, "%s", "gpt-x");
    snprintf(state.dlg.dialog_model_key, sizeof state.dlg.dialog_model_key, "%s", "sk-x");
    snprintf(state.dlg.dialog_model_url, sizeof state.dlg.dialog_model_url, "%s", "");
    snprintf(state.dlg.dialog_model_ctx, sizeof state.dlg.dialog_model_ctx, "%d", 200000);
    state.dlg.model_check_failed = true;
    cui_set_viewport(ui, 1200, 800, 1);
    for (int i = 0; i < 4; i++) frame();

    /* 降级钮出现并可点：写草稿带 unverified，表单收起、失败态复位 */
    click_text(T(&state, UI_MODEL_SAVE_IGNORE));
    assert(state.dlg.draft.model_count == 1);
    assert(state.dlg.draft.models[0].unverified);
    assert(state.dlg.dialog_edit_index == -1);
    assert(!state.dlg.model_check_failed);

    /* 列表行出警示文字 */
    for (int i = 0; i < 4; i++) frame();
    cui_rect badge;
    assert(rect_for_text(T(&state, UI_MODEL_UNVERIFIED), &badge));

    /* 应用＝校验通过直接提交（无活会话不弹重建确认），prefs 带位 */
    options_apply(&state, ui, false);
    assert(state.prefs.preferences.model_count == 1);
    assert(state.prefs.preferences.models[0].unverified);

    /* 落盘→重载保真 */
    assert(ui_save_settings(cfgpath, state.prefs.preferences));
    ui_settings back = ui_default_settings();
    assert(ui_load_settings(cfgpath, &back));
    assert(back.model_count == 1 && back.models[0].unverified);

    /* 旧式文件（无 unverified 键）＝回落 false：写出端仅 true 才落键，
       存一份 false 的即天然无键 */
    {
        char legacy[1100];
        snprintf(legacy, sizeof legacy, "%s/legacy.json", cfg);
        ui_settings v = state.prefs.preferences;
        v.models[0].unverified = false;
        assert(ui_save_settings(legacy, v));
        ui_load_settings(legacy, &back);
        assert(back.model_count == 1 && !back.models[0].unverified);
    }

    /* 校验通过路径（轮询成功直调）：unverified 必须为 false */
    state.dlg.draft = state.prefs.preferences;
    state.dlg.draft.model_count = 0;
    state.dlg.dialog_edit_index = FC_MODEL_MAX;
    state.dlg.dialog_model_provider = FC_AGENT_OPENAI;
    state.dlg.dialog_model_name[0] = 0;
    snprintf(state.dlg.dialog_model_id, sizeof state.dlg.dialog_model_id, "%s", "gpt-y");
    snprintf(state.dlg.dialog_model_key, sizeof state.dlg.dialog_model_key, "%s", "sk-y");
    model_form_commit(&state, false);
    assert(state.dlg.draft.model_count == 1 && !state.dlg.draft.models[0].unverified);

    puts("PASS: model offline degrade save");
    return 0;
}
