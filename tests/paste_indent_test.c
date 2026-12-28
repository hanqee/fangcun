/* 0095: 粘贴智能缩进／粘贴为纯文本——直接驱动内联的 CUI 编辑器内部函数
   （模式同 editor_wrap_test.c），覆盖空格/制表符平移、原样保留与键盘分流。 */
#include "../third_party/cui/cui.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static cui_ctx *tui;
static cui__ed_state tst;
static cui__ed tE;
static char tbuf[1024];
static char clip[1024];

static const char *get_clip(void *u) { (void)u; return clip; }
static void set_clip(void *u, const char *s) { (void)u; snprintf(clip, sizeof clip, "%s", s); }

static void ed_setup(const char *text, int cursor) {
    memset(&tst, 0, sizeof tst);
    tst.pref_col = -1;
    snprintf(tbuf, sizeof tbuf, "%s", text);
    memset(&tE, 0, sizeof tE);
    tE.ui = tui; tE.st = &tst; tE.buf = tbuf; tE.cap = sizeof tbuf;
    tE.len = (int)strlen(tbuf); tE.tab = 4;
    cui__ed_index(&tE);
    tst.ed.cursor = tst.ed.anchor = cursor; tst.ed.last_cursor = cursor;
}

static void run_cmd(cui_editor_cmd cmd) {
    cui__edf f;
    memset(&f, 0, sizeof f);
    f.E = &tE; f.lang_kind = 1;
    cui_begin_frame(tui, 1.0f / 60);
    cui__ed_index(&tE);   /* the line table lives in frame memory */
    tst.pend_cmd = cmd;
    cui__edf_requests(&f);
    cui_end_frame(tui);
}

static void ctrl_v(bool shift) {
    cui__edf f;
    memset(&f, 0, sizeof f);
    f.E = &tE; f.lang_kind = 1; f.shift = shift; f.prim = true;
    cui_begin_frame(tui, 1.0f / 60);
    cui__ed_index(&tE);   /* the line table lives in frame memory */
    tui->kpressed[CUI_KEY_V] = 1;
    cui__edf_edit_keys(&f);
    tui->kpressed[CUI_KEY_V] = 0;
    cui_end_frame(tui);
}

int main(void) {
    cui_ctx_desc d = {0};
    tui = cui_create(&d);
    assert(tui);
    tui->platform.get_clipboard = get_clip;
    tui->platform.set_clipboard = set_clip;

    const char *doc = "void g(void) {\n    int a;\n}\n";
    const int at = (int)strlen("void g(void) {\n");

    /* 1. 空格缩进：零缩进块贴到 4 空格行 → 整块 +4，相对层级保持 */
    ed_setup(doc, at);
    snprintf(clip, sizeof clip, "if (x) {\n    y();\n}\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "void g(void) {\n    if (x) {\n        y();\n    }\n    int a;\n}\n") && "smart space paste");

    /* 2. 粘贴为纯文本：同场景原样插入 */
    ed_setup(doc, at);
    run_cmd(CUI_EDITOR_PASTE_PLAIN);
    assert(!strcmp(tbuf, "void g(void) {\nif (x) {\n    y();\n}\n    int a;\n}\n") && "plain paste verbatim");

    /* 3. 块自带 2 空格基准：delta = 4-2 = +2 */
    ed_setup(doc, at);
    snprintf(clip, sizeof clip, "  for (;;) {\n      body();\n  }\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "void g(void) {\n    for (;;) {\n        body();\n    }\n    int a;\n}\n") && "delta from block base");

    /* 4. 制表符：2 个 tab 目标缩进，块 +2 tab */
    ed_setup("void g(void) {\n\t\tint a;\n}\n", at);
    snprintf(clip, sizeof clip, "for (;;) {\n\tbody();\n}\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "void g(void) {\n\t\tfor (;;) {\n\t\t\tbody();\n\t\t}\n\t\tint a;\n}\n") && "tab paste");

    /* 5. 样式不一致（空格块进 tab 行）：原样保留 */
    ed_setup("void g(void) {\n\tint a;\n}\n", at);
    snprintf(clip, sizeof clip, "if (x) {\n    y();\n}\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "void g(void) {\nif (x) {\n    y();\n}\n\tint a;\n}\n") && "style mismatch stays plain");

    /* 6. 单行内容不动 */
    ed_setup("int f(void) {\n    return 0;\n}\n", (int)strlen("int f(void) {\n"));
    snprintf(clip, sizeof clip, "x = 1;");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "int f(void) {\nx = 1;    return 0;\n}\n") && "single line verbatim");

    /* 7. 光标在代码中部：原样插入 */
    ed_setup("int a; int b;\n", 4);
    snprintf(clip, sizeof clip, "p();\nq();\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "int p();\nq();\na; int b;\n") && "mid-code paste verbatim");

    /* 8. 负差量下限 0：2 tab 块贴进零缩进行 */
    ed_setup("top\nnext\n", 0);
    snprintf(clip, sizeof clip, "\t\tx();\n\t\tif (y) {\n\t\t\tz();\n\t\t}\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, "x();\nif (y) {\n\tz();\n}\ntop\nnext\n") && "negative delta clamps at zero");

    /* 9. 空剪贴板无害 */
    ed_setup(doc, at);
    clip[0] = 0;
    run_cmd(CUI_EDITOR_PASTE);
    assert(!strcmp(tbuf, doc) && "empty clipboard no-op");

    /* 10. 撤销一步完整回退智能粘贴 */
    ed_setup(doc, at);
    snprintf(clip, sizeof clip, "if (x) {\n    y();\n}\n");
    run_cmd(CUI_EDITOR_PASTE);
    assert(strcmp(tbuf, doc) != 0);
    run_cmd(CUI_EDITOR_UNDO);
    assert(!strcmp(tbuf, doc) && "undo restores paste");

    /* 11. 键盘分流：Ctrl+V 智能、Ctrl+Shift+V 原样 */
    ed_setup(doc, at);
    snprintf(clip, sizeof clip, "if (x) {\n    y();\n}\n");
    ctrl_v(false);
    assert(!strcmp(tbuf, "void g(void) {\n    if (x) {\n        y();\n    }\n    int a;\n}\n") && "Ctrl+V smart");
    ed_setup(doc, at);
    ctrl_v(true);
    assert(!strcmp(tbuf, "void g(void) {\nif (x) {\n    y();\n}\n    int a;\n}\n") && "Ctrl+Shift+V plain");

    cui_destroy(tui);
    printf("PASS: paste re-indent (space/tab, delta, clamps, plain, keyboard split)\n");
    return 0;
}
