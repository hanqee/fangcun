/* 0103 第三批：无头界面测试的 debug_ui 桩。直驱 draw_frame 的测试把
   main.c 整体编入，main.c 引用 fc_dbgui_* 入口，而这组测试既不开调试
   标签也不起线程，用空实现满足链接即可（真实现见 src/debug_ui.c，
   行为覆盖在 tests/debug_ui_test.c）。 */
#include "../src/debug_ui.h"
#include <string.h>

fc_result fc_dbgui_start(const char *gdb, const char *exe, const char *cwd,
                         const char *ws) {
    (void)gdb; (void)exe; (void)cwd; (void)ws;
    return FC_OK;
}
void fc_dbgui_stop(void) {}
int fc_dbgui_alive(void) { return 0; }
fc_result fc_dbgui_run(void) { return FC_INVALID; }
fc_result fc_dbgui_continue(void) { return FC_INVALID; }
fc_result fc_dbgui_step_over(void) { return FC_INVALID; }
fc_result fc_dbgui_step_into(void) { return FC_INVALID; }
fc_result fc_dbgui_select_frame(int level) { (void)level; return FC_INVALID; }
fc_result fc_dbgui_toggle_breakpoint(const char *ws, const char *file, int line) {
    (void)ws; (void)file; (void)line;
    return FC_OK;
}
int fc_dbgui_bkpt_lines(const char *ws, const char *file, int *out, int cap) {
    (void)ws; (void)file; (void)out; (void)cap;
    return 0;
}
fc_result fc_dbgui_toggle_expand(int key) { (void)key; return FC_INVALID; }
void fc_dbgui_read_view(fc_dbgui_view *out) {
    if (out) memset(out, 0, sizeof *out);
}
void fc_dbgui_draw_body(cui_ctx *ui) { (void)ui; }
