/* Unit exercise of the pinned CUI editor's soft-wrap helpers and the
   auto-close pair table. The amalgamation is included here so the static
   helpers are testable, mirroring cjk_editor_width_test.c. */
#include "../third_party/cui/cui.c"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static void check_fold(const char *line, int tab, int cols, int n, const int *bts, const int *cls) {
    int cap = (int)strlen(line) + 2;
    int *gb = malloc(sizeof(int) * (size_t)cap * 2), *gc = gb + cap;
    int got = cui__ed_wrap_line(line, 0, (int)strlen(line), tab, cols, cap - 1, gb, gc);
    assert(got == n);
    for (int i = 0; i <= n; i++) {
        assert(gb[i] == bts[i]);
        assert(gc[i] == cls[i]);
    }
    int len = (int)strlen(line);
    for (int i = 0; i < n; i++)
        assert(cui__ed_wrap_base_of_seg(line, 0, len, tab, cols, i) == cls[i]);
    /* a row past the last reads as the line's final column */
    assert(cui__ed_wrap_base_of_seg(line, 0, len, tab, cols, n) == cls[n]);
    assert(cui__ed_wrap_seg_at_col(line, 0, len, tab, cols, 0) == 0);
    for (int i = 1; i < n; i++) {
        assert(cui__ed_wrap_seg_at_col(line, 0, len, tab, cols, cls[i]) == i - 1);   /* fold start: end of the row above */
        assert(cui__ed_wrap_seg_at_col(line, 0, len, tab, cols, cls[i] - 1) == i - 1);
        if (cls[i] + 1 < cls[i + 1])
            assert(cui__ed_wrap_seg_at_col(line, 0, len, tab, cols, cls[i] + 1) == i);
    }
    int rows = cui__ed_wrap_rows(line, 0, (int)strlen(line), tab, cols);
    assert(rows == n);
    free(gb);
}

static cui_ctx *tui;
static cui__ed_state tst;
static cui__ed tE;
static char tbuf[256];

static void ed_setup2(const char *text, int cursor, int anchor, bool auto_close) {
    memset(&tst, 0, sizeof tst);
    tst.pref_col = -1;
    snprintf(tbuf, sizeof tbuf, "%s", text);
    memset(&tE, 0, sizeof tE);
    tE.ui = tui; tE.st = &tst; tE.buf = tbuf; tE.cap = sizeof tbuf;
    tE.len = (int)strlen(tbuf); tE.tab = 4; tE.auto_close = auto_close;
    cui__ed_index(&tE);
    tst.ed.cursor = cursor; tst.ed.anchor = anchor; tst.ed.last_cursor = cursor;
}
static void ed_setup(const char *text, int cursor, int anchor) {
    ed_setup2(text, cursor, anchor, true);
}
static void type_n(const char *ch, int n, int lang_kind) {
    cui_begin_frame(tui, 1.0f / 60);
    cui__ed_type(&tE, ch, n, lang_kind);
    cui_end_frame(tui);
}
static void type1(const char *ch) { type_n(ch, 1, 1); }
static void backspace_once(void) {
    cui__edf f;
    memset(&f, 0, sizeof f);
    f.E = &tE; f.lang_kind = 1;
    cui_begin_frame(tui, 1.0f / 60);
    tui->kpressed[CUI_KEY_BACKSPACE] = 1;
    cui__edf_backspace(&f);
    tui->kpressed[CUI_KEY_BACKSPACE] = 0;
    cui_end_frame(tui);
}

int main(void) {
    /* ASCII: 12 columns wide, folds every 5 cells */
    check_fold("abcdefghijkl", 4, 5, 3,
               (int[]){ 0, 5, 10, 12 }, (int[]){ 0, 5, 10, 12 });
    /* no fold needed */
    check_fold("abc", 4, 5, 1, (int[]){ 0, 3 }, (int[]){ 0, 3 });
    /* tabs keep whole-line stops: "a\tbcdef" = a(1) tab->4 b5 c6 d7 e8 f9 cells */
    check_fold("a\tbcdef", 4, 4, 3,
               (int[]){ 0, 2, 6, 7 }, (int[]){ 0, 4, 8, 9 });
    /* Han characters are two cells: rows of 3 cells hold "中" then "中" then "中" */
    check_fold("中中中", 4, 3, 3,
               (int[]){ 0, 3, 6, 9 }, (int[]){ 0, 2, 4, 6 });
    /* one character wider than the row still gets a row of its own */
    check_fold("a中", 4, 1, 2, (int[]){ 0, 1, 4 }, (int[]){ 0, 1, 3 });

    /* the row -> line map: three lines of 2, 1, 3 rows */
    int voff[] = { 0, 2, 3, 6 };
    assert(cui__ed_voff_line(voff, 3, 0) == 0);
    assert(cui__ed_voff_line(voff, 3, 1) == 0);
    assert(cui__ed_voff_line(voff, 3, 2) == 1);
    assert(cui__ed_voff_line(voff, 3, 5) == 2);
    assert(cui__ed_voff_line(voff, 3, 6) == 2);
    assert(cui__ed_voff_line(voff, 3, -1) == 0);

    /* auto-close pair table */
    assert(cui__ed_auto_pair('(') == ')');
    assert(cui__ed_auto_pair('[') == ']');
    assert(cui__ed_auto_pair('{') == '}');
    assert(cui__ed_auto_pair('"') == '"');
    assert(cui__ed_auto_pair('\'') == '\'');
    assert(cui__ed_auto_pair('x') == 0);
    assert(cui__ed_auto_closer(')'));
    assert(cui__ed_auto_closer('"'));
    assert(!cui__ed_auto_closer('('));
    assert(!cui__ed_auto_closer('x'));

    /* Interaction level: a real (hidden) ctx drives the same paths the frame
       callback uses for typing and Backspace. */
    cui_ctx_desc desc;
    memset(&desc, 0, sizeof desc);
    tui = cui_create(&desc);
    assert(tui);

    /* Pair insert: caret lands between the pair. */
    ed_setup("", 0, 0);
    type1("(");
    assert(!strcmp(tbuf, "()") && tst.ed.cursor == 1 && tst.ed.anchor == 1);

    /* Step over: typing the opener while the caret sits on its pair just moves. */
    type1(")");
    assert(!strcmp(tbuf, "()") && tst.ed.cursor == 2);

    /* Backspace between an empty pair removes both characters. */
    tst.ed.cursor = tst.ed.anchor = 1;
    backspace_once();
    assert(!strcmp(tbuf, "") && tst.ed.cursor == 0);

    /* Backspace inside "x(|)y" collapses the pair. */
    ed_setup("x(y", 2, 2);
    backspace_once();
    assert(!strcmp(tbuf, "xy") && tst.ed.cursor == 1);

    /* Backspace before a normal character still deletes one char. */
    ed_setup("ab", 2, 2);
    backspace_once();
    assert(!strcmp(tbuf, "a") && tst.ed.cursor == 1);

    /* Surround-selection keeps the wrapped text (not the braces) selected. */
    ed_setup("ab", 0, 2);
    type1("{");
    assert(!strcmp(tbuf, "{ab}"));
    assert(tst.ed.cursor == 3 && tst.ed.anchor == 1);

    /* Non-code languages never auto-close. */
    ed_setup("", 0, 0);
    type_n("(", 1, 0);
    assert(!strcmp(tbuf, "(") && tst.ed.cursor == 1);

    /* Auto-close off: plain insert. */
    ed_setup2("", 0, 0, false);
    type1("\"");
    assert(!strcmp(tbuf, "\"") && tst.ed.cursor == 1);

    /* Quoting pairs too. */
    ed_setup("ab", 2, 2);
    type1("\"");
    assert(!strcmp(tbuf, "ab\"\"") && tst.ed.cursor == 3);

    cui_destroy(tui);
    puts("PASS: soft-wrap folding, row mapping, auto-close pairs, typing/backspace/surround interaction");
    return 0;
}
