/* 0093: 输出面板自动滚动——CUI 方寸补丁 cui_textarea_scroll 按 id 推只读文本区，
   不依赖焦点；越界值由下一帧钳制到内容底部。headless 驱动 draw_frame 验证。 */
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

/* 找到滚动绘制且文本含 marker 的多行文本域节点（即输出文本区）。 */
static cui_node *ta_node(const char *marker) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->paint != cui__paint_scrollable_edit) continue;
        cui__edit_paint *p = n->paint_data;
        if (p && p->buf && p->multiline && strstr(p->buf, marker)) return n;
    }
    return NULL;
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
    state.ui.bottom_ratio = 0.32f;
    state.ui.bottom_visible = true;
    state.ui.bottom_tab = 0;
    state.session.project_mode = true;
    state.session.output_autoscroll = true;
    snprintf(state.session.workspace, sizeof state.session.workspace, "/proj");

    /* 伪造一个正在流式输出的构建任务（pump 每帧把 bout 镜像到 project_exec）。 */
    g_job.active = 1;
    g_job.phase = JOB_BUILD;
    g_job.project_mode = 1;
    size_t len = 0;
    for (int i = 1; i <= 300; i++)
        len += (size_t)snprintf(g_job.bout + len, FC_OUTPUT_CAP - len,
                                "line %03d of streaming build output\n", i);
    g_job.bout_len = len;

    /* 焦点不在文本区（也不在别处）：旧实现此时不滚动，补丁后仍贴尾。 */
    for (int i = 0; i < 3; i++) frame();
    assert(ui->focus == 0);
    cui_node *n = ta_node("line 001 of");
    assert(n && "build-output textarea node missing");
    cui__edit_paint *p = n->paint_data;
    float total = p->line_count * p->line_h;
    assert(total > n->rect.h + 100.0f);            /* 内容远超可视高度 */
    float bottom = total - n->rect.h;
    assert(p->scroll_y >= bottom - 1.0f &&          /* 贴到最后一条 */
           p->scroll_y <= bottom + 1.0f);           /* 1e9 已被钳制，未越界 */

    /* 关闭自动滚动后不再贴尾：把滚轮回拨模拟回看，输出继续存在也不动。 */
    state.session.output_autoscroll = false;
    {   /* 用滚轮事件把文本区往上滚一段（指针悬停在区域内即可，无需焦点） */
        cui_rect r = n->rect;
        cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2);
        frame();
        cui_input_scroll(ui, 0.0f, 40.0f);   /* +dy 向上 */
        frame();
        frame();
    }
    n = ta_node("line 001 of");
    p = n->paint_data;
    assert(p->scroll_y < bottom - 1.0f);     /* 停在上方，未再贴尾 */

    /* 不存在的 id 无副作用。 */
    cui_textarea_scroll(ui, "no-such-textarea", 123.0f);
    frame();

    g_job.active = 0;
    g_job.phase = JOB_IDLE;
    cui_destroy(ui);
    printf("PASS: textarea autoscroll (focus-free, clamped, checkbox off pauses)\n");
    return 0;
}
