#ifndef FANGCUN_TERMINAL_H
#define FANGCUN_TERMINAL_H

#include "cui.h"
#include "single_file.h"

/* 0123 内嵌终端 v1（决策 0008）。本模块独占一个 shell 会话与常驻 worker 线程：
   worker 负责读输出→喂 libvterm→发布网格快照、写输入队列、退出回收；
   UI 线程只做三件事——加锁拷可视区（fc_term_fetch）、投递输入、绘制本体
   （fc_term_draw_body）。POSIX 走 openpty＋子 shell（真实 pty，颜色/行编辑完整）；
   Windows 走 fc_proc_spawn 管道（cmd.exe，行模式；隐藏控制台抓取属 v2）。
   VT 解析复用 third_party/libvterm（MIT，Neovim 同源），本文件之上不见 vterm 细节。 */

/* 网格单元：cp 为 0 表示空格或宽字符右半。fg/bg 已解析为 RGB；
   DEF_FG/DEF_BG 位表示取主题前景／面板底色（绘制端用 CUI 色令牌解析）。
   reverse 属性在发布时已折算为 fg/bg 互换。 */
typedef struct {
    unsigned int cp;
    unsigned char fg[3], bg[3];
    unsigned char flags;
} fc_term_cell;

#define FC_TERM_DEF_FG 1
#define FC_TERM_DEF_BG 2

/* 快照元数据（加锁拷贝）。 */
typedef struct {
    int alive;          /* worker 线程在跑 */
    int dead;           /* 子进程已退出 */
    int cols, rows;     /* 屏幕网格尺寸 */
    int hist_rows;      /* 滚出历史可用行数 */
} fc_term_meta;

/* 启动会话并拉起 worker。cwd 可为空（用当前目录）；cols/rows 为初始
   网格尺寸，绘制时按面板实测自动请求调整。已有会话存活时 FC_CONFLICT。 */
fc_result fc_term_start(const char *cwd, int cols, int rows);

/* 幂等：请求终止 worker 并回收子进程。 */
void fc_term_stop(void);
int fc_term_alive(void);

/* 输入投递（入队，立即返回；行尾自动补回车）。 */
void fc_term_send_line(const char *utf8_line);
/* 中断：POSIX 发 0x03；Windows 管道无 Ctrl+C，语义为杀掉进程树并重启会话。 */
void fc_term_send_intr(void);
/* 清屏并清空历史。 */
void fc_term_clear(void);

/* 加锁拷出 [first, first+nrows) 行的网格（first 以历史+屏幕合并空间计，
   越界行以空单元补齐）。out 容量需 ≥ nrows*meta->cols。返回 meta。 */
fc_term_meta fc_term_fetch(int first, int nrows, fc_term_cell *out, int cap_cells);

/* 底部工具窗口「终端」标签本体：工具行＋网格＋行输入框。仅 UI 线程调用。
   全部文案由调用方传入（本模块不碰 i18n）。 */
void fc_term_draw_body(cui_ctx *ui, const char *hint, const char *send_label,
                       const char *intr_label, const char *clear_label,
                       const char *autoscroll_label, const char *exit_note,
                       const char *restart_label);

#endif
