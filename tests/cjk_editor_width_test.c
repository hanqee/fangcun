/* Unit exercise of the pinned CUI editor's private cell/byte mapping.
   The amalgamation is included here so the static helpers are testable. */
#include "../third_party/cui/cui.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_line(const char *line, int tab, int expected) {
    int len = (int)strlen(line);
    assert(cui__ed_col(line, 0, len, tab) == expected);
    assert(cui__ed_at_col(line, 0, len, (float)expected, tab) == len);
}

int main(void) {
    const char *line = "// 写个注释";
    int end = (int)strlen(line);
    assert(cui__ed_col(line, 0, end, 4) == 11); /* 3 ASCII + 4 Han x 2 */
    assert(cui__ed_col(line, 0, 3, 4) == 3);
    assert(cui__ed_col(line, 0, 6, 4) == 5);
    assert(cui__ed_at_col(line, 0, end, 3.8f, 4) == 3);
    assert(cui__ed_at_col(line, 0, end, 4.2f, 4) == 6);
    assert(cui__ed_at_col(line, 0, end, 11.0f, 4) == end);
    check_line("int main(void)", 4, 14);
    check_line("ab\t中x", 4, 7); /* tab stop at 4, Han 2, x 1 */
    check_line("Ａ中", 4, 4);
    assert(cui__ed_cells('A') == 1);
    assert(cui__ed_cells(0x4e2d) == 2);
    assert(cui__ed_cells(0xff21) == 2);
    puts("PASS: ASCII, tab, Han/full-width caret columns and hit testing");
    return 0;
}
