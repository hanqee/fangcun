/* 0123 内嵌终端会话层无头测试（POSIX pty 路线）：真实 /bin/sh 子进程驱动
   worker 线程，覆盖 启动/冲突、行输入与回显、ANSI 颜色入网格、清屏、
   Ctrl+C 中断存活、exit 后重启、stop 收尾与再启动。不触任何 cui 绘制路径。 */
#include "../src/terminal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* 取全网格（历史+屏幕）为一次性文本；行间补 \n，行内空位为空格 */
static char *grab(void)
{
    fc_term_meta m = fc_term_fetch(0, 0, NULL, 0);
    int total = m.hist_rows + m.rows;
    size_t cells_cap = (size_t)(total > 0 ? total : 1) * (size_t)m.cols + 1;
    fc_term_cell *cells = calloc(cells_cap, sizeof *cells);
    m = fc_term_fetch(0, total, cells, (int)cells_cap);
    total = m.hist_rows + m.rows;
    char *text = malloc(4 * (size_t)total * (size_t)m.cols + total + 1);
    size_t o = 0;
    for (int r = 0; r < total; r++) {
        for (int c = 0; c < m.cols; c++) {
            unsigned int cp = cells[(size_t)r * m.cols + c].cp;
            if (cp == 0) cp = ' ';
            if (cp < 0x80) text[o++] = (char)cp;
            else if (cp < 0x800) { text[o++] = (char)(0xC0 | cp >> 6); text[o++] = (char)(0x80 | (cp & 0x3F)); }
            else { text[o++] = (char)(0xE0 | cp >> 12); text[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                   text[o++] = (char)(0x80 | (cp & 0x3F)); }
        }
        text[o++] = '\n';
    }
    text[o] = 0;
    free(cells);
    return text;
}

static int wait_for(const char *needle, int ms)
{
    for (int t = 0; t < ms / 100; t++) {
        char *s = grab();
        int hit = strstr(s, needle) != NULL;
        free(s);
        if (hit) return 1;
        usleep(100 * 1000);
    }
    return 0;
}

/* 在网格里按字符序列定位 needle，返回首格是否带非默认前景色 */
static int fg_colored_at(const char *needle)
{
    fc_term_meta m = fc_term_fetch(0, 0, NULL, 0);
    int total = m.hist_rows + m.rows;
    size_t cells_cap = (size_t)(total > 0 ? total : 1) * (size_t)m.cols + 1;
    fc_term_cell *cells = calloc(cells_cap, sizeof *cells);
    m = fc_term_fetch(0, total, cells, (int)cells_cap);
    total = m.hist_rows + m.rows;
    size_t n = strlen(needle);
    int found = 0, colored = 0;
    for (int r = 0; r < total && !found; r++)
        for (int c = 0; c + (int)n <= m.cols && !found; c++) {
            size_t i = (size_t)r * m.cols + c;
            size_t k = 0;
            while (k < n && cells[i + k].cp == (unsigned char)needle[k]) k++;
            if (k == n) { found = 1; colored = !(cells[i].flags & FC_TERM_DEF_FG); }
        }
    free(cells);
    return found && colored;
}

int main(void)
{
    setenv("SHELL", "/bin/sh", 1);

    /* 启动与互斥 */
    assert(fc_term_start(NULL, 80, 24) == FC_OK);
    assert(fc_term_alive());
    assert(fc_term_start(NULL, 80, 24) == FC_CONFLICT);

    /* 行输入：算术求值证明 shell 真实执行；回显与结果都应在网格出现 */
    fc_term_send_line("echo HELLO_$((3+4))");
    assert(wait_for("HELLO_7", 5000));

    /* ANSI 颜色：SGR31 红应解析为非默认前景。
       用变量拼接让被扫词只出现在彩色输出行，不回显在命令行里 */
    fc_term_send_line("A=RE; B=D; printf \"\\033[31m$A$B\\033[0m\\n\"");
    assert(wait_for("RED", 5000));
    assert(fg_colored_at("RED"));

    /* 清屏：屏与历史一并清空 */
    fc_term_clear();
    usleep(300 * 1000);
    {
        char *s = grab();
        assert(!strstr(s, "HELLO_7"));
        free(s);
    }

    /* Ctrl+C：sleep 被打断，shell 本体存活可继续接命令 */
    fc_term_send_line("sleep 30");
    usleep(400 * 1000);
    fc_term_send_intr();
    fc_term_send_line("echo AFTER_INTR");
    assert(wait_for("AFTER_INTR", 5000));

    /* exit：dead 置位；send_intr 语义转为重启；重启后可再执行 */
    fc_term_send_line("exit");
    int is_dead = 0;
    for (int t = 0; t < 50 && !is_dead; t++) {
        fc_term_meta m = fc_term_fetch(0, 0, NULL, 0);
        is_dead = m.dead;
        if (!is_dead) usleep(100 * 1000);
    }
    assert(is_dead);
    fc_term_send_intr();
    usleep(400 * 1000);
    {
        fc_term_meta m = fc_term_fetch(0, 0, NULL, 0);
        assert(m.alive && !m.dead);
    }
    fc_term_send_line("echo AFTER_RESTART");
    assert(wait_for("AFTER_RESTART", 5000));

    /* stop 收尾与再次启动；stop 幂等 */
    fc_term_stop();
    assert(!fc_term_alive());
    fc_term_stop();
    assert(fc_term_start(NULL, 80, 24) == FC_OK);
    fc_term_stop();

    printf("terminal_test OK\n");
    return 0;
}
