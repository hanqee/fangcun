/* 0123 内嵌终端 v1（决策 0008）：libvterm 仿真核心＋双平台会话后端。
   线程模型沿用 debug_ui.c 惯例：worker 线程独占子进程与 vterm 句柄，
   20ms 一拍；UI 线程只在锁内拷行快照、投输入队列。 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "terminal.h"
#include "vterm.h"

#ifdef _WIN32
#include <windows.h>
#include "process.h"
#else
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#endif
#include <pthread.h>

#define FC_TERM_HIST 200         /* 滚出历史行容量（环形，丢最旧） */
#define FC_TERM_MAX_COLS 160     /* 网格列上限（面板过宽时截断） */
#define FC_TERM_MAX_ROWS 60      /* 网格行上限 */
#define FC_TERM_QUEUE_CAP 65536  /* 输入／回写响应字节环容量 */
#define FC_TERM_READ_CAP 4096    /* 单拍单流读取块上限 */
#define FC_TERM_TICK_MS 20

/* ---- 会话状态（锁内访问；worker 与 UI 共用） ---- */
static pthread_mutex_t termlk = PTHREAD_MUTEX_INITIALIZER;
static pthread_t termth;
static int session_up;          /* fc_term_start 成功且未 stop */
static int worker_run;          /* worker 主循环标志 */
static int dead;                /* 子进程已退出 */
static int want_clear, want_restart, want_intr;
static int pend_rows, pend_cols, pend_resize;
static char term_cwd[FC_PATH_CAP];
static int cur_r, cur_c, cur_vis;

static VTerm *vt;
static VTermScreen *scr;
static int cols, rows;

/* 历史：存已转换单元，滚出行的颜色随格保留 */
typedef struct { int used; fc_term_cell c[FC_TERM_MAX_COLS]; } term_histline;
static term_histline hist[FC_TERM_HIST];
static int hist_oldest, hist_count;

/* 输入环（UI→worker→子进程）与 vterm 回写环（响应序列→子进程） */
typedef struct { unsigned char b[FC_TERM_QUEUE_CAP]; size_t head, len; } term_ring;
static term_ring iq, oq;

static void ring_reset(term_ring *r) { r->head = r->len = 0; }
static void ring_append(term_ring *r, const char *p, size_t n)
{
    if (n > FC_TERM_QUEUE_CAP) { p += n - FC_TERM_QUEUE_CAP; n = FC_TERM_QUEUE_CAP; }
    while (r->len + n > FC_TERM_QUEUE_CAP) {  /* 满则丢最旧（head 为写指针，收缩长度即可） */
        r->len--;
    }
    size_t first = FC_TERM_QUEUE_CAP - r->head;
    if (first > n) first = n;
    memcpy(r->b + r->head, p, first);
    if (n > first) memcpy(r->b, p + first, n - first);
    r->head = (r->head + n) % FC_TERM_QUEUE_CAP;
    r->len += n;
}
/* peek 至多 n 字节（不出队），返回可读长度 */
static size_t ring_peek(term_ring *r, char *dst, size_t n)
{
    if (n > r->len) n = r->len;
    size_t start = (r->head + FC_TERM_QUEUE_CAP - r->len) % FC_TERM_QUEUE_CAP;
    size_t first = FC_TERM_QUEUE_CAP - start;
    if (first > n) first = n;
    memcpy(dst, r->b + start, first);
    if (n > first) memcpy(dst + first, r->b, n - first);
    return n;
}
static void ring_consume(term_ring *r, size_t n)
{
    if (n > r->len) n = r->len;
    r->len -= n;  /* 写指针不动，只把最旧 n 字节标记为已消费 */
}

/* ---- 子进程后端 ---- */
#ifndef _WIN32
static int master_fd = -1;
static pid_t child_pid = -1;

static int term_spawn(void)  /* 锁内调用 */
{
    struct winsize ws = { (unsigned short)rows, (unsigned short)cols, 0, 0 };
    int slave = -1;
    /* macOS 无 posix_openpty；两侧统一用 BSD openpty（Linux 需 _GNU_SOURCE 系头，
       pty.h 提供同名原型） */
    if (openpty(&master_fd, &slave, NULL, NULL, &ws) != 0) return -1;
    /* macOS 的 openpty 把从端留在近原始态（-icanon -echo -icrnl）：
       不回显、CR 不换行，命令看不见也跑不完，必须设回 cooked 模式 */
    struct termios tio;
    if (tcgetattr(slave, &tio) == 0) {
        tio.c_iflag = ICRNL | IXON | IMAXBEL | BRKINT;
        tio.c_oflag = OPOST | ONLCR;
        tio.c_lflag = ICANON | ECHO | ECHOE | ECHOK | ECHONL | ISIG | IEXTEN;
        tio.c_cflag |= CREAD | CS8 | CLOCAL;
        tcsetattr(slave, TCSANOW, &tio);
    }
    pid_t pid = fork();
    if (pid < 0) { close(master_fd); close(slave); master_fd = -1; return -1; }
    if (pid == 0) {
        setsid();
        ioctl(slave, TIOCSCTTY, 0);
        dup2(slave, 0); dup2(slave, 1); dup2(slave, 2);
        if (slave > 2) close(slave);
        close(master_fd);
        if (term_cwd[0]) { if (chdir(term_cwd) != 0) { /* 保持继承目录 */ } }
        setenv("TERM", "xterm-256color", 1);
        const char *sh = getenv("SHELL");
        if (!sh || !*sh) sh = "/bin/sh";
        execl(sh, sh, (char *)NULL);
        _exit(127);
    }
    close(slave);
    child_pid = pid;
    fcntl(master_fd, F_SETFL, fcntl(master_fd, F_GETFL, 0) | O_NONBLOCK);
    return 0;
}

static void term_kill_child(void)  /* 锁内调用 */
{
    if (child_pid > 0) {
        kill(child_pid, SIGHUP);
        int st;
        for (int i = 0; i < 25; i++)
            if (waitpid(child_pid, &st, WNOHANG) == child_pid) break;
        usleep(2000);
        if (waitpid(child_pid, &st, WNOHANG) == 0) {
            kill(child_pid, SIGKILL);
            waitpid(child_pid, &st, 0);
        }
        child_pid = -1;
    }
    if (master_fd >= 0) { close(master_fd); master_fd = -1; }
}

static int term_child_exited(void)
{
    if (child_pid <= 0) return 1;
    int st;
    if (waitpid(child_pid, &st, WNOHANG) == child_pid) { child_pid = -1; return 1; }
    return 0;
}

/* 返回已写入字节数；EAGAIN 停止，剩余由调用方回队 */
static size_t term_write_child(const char *p, size_t n)  /* 锁内，worker 线程 */
{
    size_t done = 0;
    while (done < n && master_fd >= 0) {
        ssize_t w = write(master_fd, p + done, n - done);
        if (w > 0) { done += (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        break;  /* EAGAIN/EIO：pty 关闭或缓冲满 */
    }
    return done;
}

static size_t term_read_child(int stream, char *buf, size_t cap)  /* 锁内 */
{
    (void)stream;
    if (master_fd < 0) return 0;
    ssize_t n = read(master_fd, buf, cap);
    if (n < 0) return 0;  /* EAGAIN 或 EIO（子进程结束） */
    return (size_t)n;
}
#else
static fc_proc *proc;

static int term_spawn(void)
{
    char path[FC_PATH_CAP];
    const char *cmd = getenv("COMSPEC");
    if (cmd && *cmd && strlen(cmd) < sizeof path) strcpy(path, cmd);
    else strcpy(path, "cmd.exe");
    char *argv[] = { path, NULL };
    int missing = 0;
    fc_proc *p = NULL;
    if (fc_proc_spawn(path, argv, term_cwd[0] ? term_cwd : NULL, NULL,
                      &missing, &p) != FC_OK || missing || !p)
        return -1;
    proc = p;
    /* 代码页切 UTF-8，其后 chcp 回显由 vterm 吞掉 */
    ring_append(&iq, "chcp 65001>nul\r\n", 16);
    return 0;
}

static void term_kill_child(void)
{
    if (proc) { fc_proc_free(proc); proc = NULL; }
}

static int term_child_exited(void)
{
    if (!proc) return 1;
    int code = 0;
    return fc_proc_poll(proc, &code) != 0;  /* 1 已退出，-1 句柄失效 */
}

static size_t term_write_child(const char *p, size_t n)  /* 仅 worker 线程 */
{
    size_t done = 0;
    while (done < n && proc) {
        int w = fc_proc_write(proc, p + done, n - done);
        if (w <= 0) break;  /* 0 满 / -1 关闭：剩余回队下拍再试 */
        done += (size_t)w;
    }
    return done;
}

static size_t term_read_child(int stream, char *buf, size_t cap)
{
    if (!proc) return 0;
    return fc_proc_read(proc, stream, buf, cap);
}
#endif /* _WIN32 */

/* ---- libvterm 接线 ---- */
static void color_to_rgb(const VTermState *st, const VTermColor *col,
                         unsigned char out[3], unsigned char *flag)
{
    *flag = 0;
    if (VTERM_COLOR_IS_DEFAULT_FG(col)) { *flag = FC_TERM_DEF_FG; return; }
    if (VTERM_COLOR_IS_DEFAULT_BG(col)) { *flag = FC_TERM_DEF_BG; return; }
    if (VTERM_COLOR_IS_RGB(col)) {
        out[0] = col->rgb.red; out[1] = col->rgb.green; out[2] = col->rgb.blue;
        return;
    }
    VTermColor conv = *col;
    if (st) vterm_state_convert_color_to_rgb(st, &conv);
    out[0] = conv.rgb.red; out[1] = conv.rgb.green; out[2] = conv.rgb.blue;
}

static void cell_convert(const VTermState *st, const VTermScreenCell *in, fc_term_cell *out)
{
    memset(out, 0, sizeof *out);
    out->cp = in->chars[0];
    unsigned char fgb[3] = { 0 }, bgb[3] = { 0 };
    unsigned char ffl = 0, bfl = 0;
    color_to_rgb(st, &in->fg, fgb, &ffl);
    color_to_rgb(st, &in->bg, bgb, &bfl);
    if (in->attrs.reverse) {
        unsigned char t3[3]; unsigned char tf;
        memcpy(t3, fgb, 3); memcpy(fgb, bgb, 3); memcpy(bgb, t3, 3);
        tf = ffl; ffl = bfl; bfl = tf;
    }
    memcpy(out->fg, fgb, 3); memcpy(out->bg, bgb, 3);
    out->flags = ffl | bfl;
}

static void hist_reset(void) { hist_oldest = hist_count = 0; }

static int term_cb_damage(VTermRect r, void *u) { (void)r; (void)u; return 1; }
static int term_cb_moverect(VTermRect d, VTermRect s, void *u) { (void)d; (void)s; (void)u; return 1; }
static int term_cb_movecursor(VTermPos pos, VTermPos old, int vis, void *u)
{
    (void)old; (void)u;
    cur_r = pos.row; cur_c = pos.col; cur_vis = vis;
    return 1;
}
static int term_cb_setprop(VTermProp prop, VTermValue *val, void *u) { (void)prop; (void)val; (void)u; return 1; }
static int term_cb_bell(void *u) { (void)u; return 1; }
static int term_cb_scr_resize(int r, int c, void *u) { (void)r; (void)c; (void)u; return 1; }

static int term_cb_sb_pushline(int ncols, const VTermScreenCell *cells, void *u)
{
    (void)u;
    const VTermState *st = vt ? vterm_obtain_state(vt) : NULL;
    int slot;
    if (hist_count < FC_TERM_HIST) {
        slot = (hist_oldest + hist_count) % FC_TERM_HIST;
        hist_count++;
    } else {
        slot = hist_oldest;
        hist_oldest = (hist_oldest + 1) % FC_TERM_HIST;
    }
    if (ncols > FC_TERM_MAX_COLS) ncols = FC_TERM_MAX_COLS;
    hist[slot].used = ncols;
    for (int i = 0; i < ncols; i++) cell_convert(st, &cells[i], &hist[slot].c[i]);
    return 1;
}

static int term_cb_sb_popline(int ncols, VTermScreenCell *cells, void *u)
{
    (void)ncols; (void)cells; (void)u;
    /* 行被弹回屏幕（缩窗恢复等）：不再可滚看，丢弃一条最新历史 */
    if (hist_count > 0) hist_count--;
    return 0;  /* 不向 vterm 供行 */
}

static int term_cb_sb_clear(void *u) { (void)u; hist_reset(); return 1; }

static VTermScreenCallbacks term_scr_cb = {
    .damage = term_cb_damage,
    .moverect = term_cb_moverect,
    .movecursor = term_cb_movecursor,
    .settermprop = term_cb_setprop,
    .bell = term_cb_bell,
    .resize = term_cb_scr_resize,
    .sb_pushline = term_cb_sb_pushline,
    .sb_popline = term_cb_sb_popline,
    .sb_clear = term_cb_sb_clear,
};

static void term_cb_output(const char *bytes, size_t len, void *u)
{
    (void)u;
    ring_append(&oq, bytes, len);  /* 终端响应序列回写子进程 */
}

static void term_apply_resize(int nr, int nc)
{
    if (nr < 4) nr = 4;
    if (nr > FC_TERM_MAX_ROWS) nr = FC_TERM_MAX_ROWS;
    if (nc < 20) nc = 20;
    if (nc > FC_TERM_MAX_COLS) nc = FC_TERM_MAX_COLS;
    if (nr == rows && nc == cols) return;
    rows = nr; cols = nc;
    vterm_set_size(vt, rows, cols);
#ifndef _WIN32
    if (master_fd >= 0) {
        struct winsize ws = { (unsigned short)rows, (unsigned short)cols, 0, 0 };
        ioctl(master_fd, TIOCSWINSZ, &ws);
    }
#endif
}

/* ---- worker ---- */
static void *term_worker(void *unused)
{
    (void)unused;
    char buf[FC_TERM_READ_CAP];
    char obuf[8192];
    for (;;) {
        pthread_mutex_lock(&termlk);
        if (!worker_run) { pthread_mutex_unlock(&termlk); break; }
        if (want_restart) {
            want_restart = 0;
            term_kill_child();
            hist_reset();
            ring_reset(&iq); ring_reset(&oq);
            dead = 0;
            vterm_screen_reset(scr, 1);
            cur_r = cur_c = 0; cur_vis = 1;
            if (term_spawn() != 0) dead = 1;
        }
        if (want_clear) {
            want_clear = 0;
            hist_reset();
            vterm_screen_reset(scr, 1);
        }
        if (want_intr) {
            want_intr = 0;
            if (!dead) term_write_child("\x03", 1);
        }
        if (pend_resize) {
            pend_resize = 0;
            term_apply_resize(pend_rows, pend_cols);
        }
        /* 子进程输出 → vterm（两流分读，均非阻塞） */
        for (int guard = 0; guard < 8; guard++) {
            int any = 0;
            for (int s = 0; s < 2; s++) {
                size_t n = term_read_child(s, buf, sizeof buf);
                if (n > 0) { vterm_input_write(vt, buf, n); any = 1; }
            }
            if (!any) break;
        }
        /* vterm 响应序列 → 子进程 */
        while (oq.len > 0) {
            size_t n = ring_peek(&oq, obuf, sizeof obuf);
            size_t w = term_write_child(obuf, n);
            ring_consume(&oq, w);
            if (w < n) break;  /* 写满/关闭：下拍再试；关闭时子进程已无意义 */
        }
        /* UI 输入 → 子进程 */
        while (iq.len > 0) {
            size_t n = ring_peek(&iq, obuf, sizeof obuf);
            size_t w = term_write_child(obuf, n);
            ring_consume(&iq, w);
            if (w < n) break;  /* Windows 管道满：保留在环里下拍再发 */
        }
        if (!dead && term_child_exited()) dead = 1;
        vterm_screen_flush_damage(scr);
        pthread_mutex_unlock(&termlk);
#ifdef _WIN32
        Sleep(FC_TERM_TICK_MS);
#else
        usleep(FC_TERM_TICK_MS * 1000);
#endif
    }
    return NULL;
}

/* ---- 对外 API ---- */

fc_result fc_term_start(const char *cwd, int c, int r)
{
    if (c < 20) c = 80;
    if (c > FC_TERM_MAX_COLS) c = FC_TERM_MAX_COLS;
    if (r < 4) r = 14;
    if (r > FC_TERM_MAX_ROWS) r = FC_TERM_MAX_ROWS;
    pthread_mutex_lock(&termlk);
    if (session_up) { pthread_mutex_unlock(&termlk); return FC_CONFLICT; }
    cols = c; rows = r;
    dead = want_clear = want_restart = want_intr = pend_resize = 0;
    cur_r = cur_c = 0; cur_vis = 1;
    hist_reset();
    ring_reset(&iq); ring_reset(&oq);
    if (cwd && *cwd) { strncpy(term_cwd, cwd, sizeof term_cwd - 1); term_cwd[sizeof term_cwd - 1] = 0; }
    else term_cwd[0] = 0;
    vt = vterm_new(rows, cols);
    if (!vt) { pthread_mutex_unlock(&termlk); return FC_IO; }
    vterm_set_utf8(vt, 1);
    scr = vterm_obtain_screen(vt);
    vterm_screen_enable_altscreen(scr, 1);
    vterm_screen_set_callbacks(scr, &term_scr_cb, NULL);
    vterm_output_set_callback(vt, term_cb_output, NULL);
    vterm_screen_reset(scr, 1);
    if (term_spawn() != 0) {
        vterm_free(vt); vt = NULL; scr = NULL;
        pthread_mutex_unlock(&termlk);
        return FC_IO;
    }
    worker_run = 1;
    if (pthread_create(&termth, NULL, term_worker, NULL) != 0) {
        worker_run = 0;
        term_kill_child();
        vterm_free(vt); vt = NULL; scr = NULL;
        pthread_mutex_unlock(&termlk);
        return FC_IO;
    }
    session_up = 1;
    pthread_mutex_unlock(&termlk);
    return FC_OK;
}

void fc_term_stop(void)
{
    pthread_mutex_lock(&termlk);
    if (!session_up) { pthread_mutex_unlock(&termlk); return; }
    worker_run = 0;
    pthread_mutex_unlock(&termlk);
    pthread_join(termth, NULL);
    pthread_mutex_lock(&termlk);
    term_kill_child();
    if (vt) { vterm_free(vt); vt = NULL; scr = NULL; }
    hist_reset();
    ring_reset(&iq); ring_reset(&oq);
    dead = want_clear = want_restart = want_intr = pend_resize = 0;
    session_up = 0;
    pthread_mutex_unlock(&termlk);
}

int fc_term_alive(void)
{
    pthread_mutex_lock(&termlk);
    int a = session_up && worker_run;
    pthread_mutex_unlock(&termlk);
    return a;
}

void fc_term_send_line(const char *utf8_line)
{
    if (!utf8_line) return;
    pthread_mutex_lock(&termlk);
    if (session_up && !dead) {
        ring_append(&iq, utf8_line, strlen(utf8_line));
#ifdef _WIN32
        ring_append(&iq, "\r\n", 2);
#else
        ring_append(&iq, "\r", 1);
#endif
    }
    pthread_mutex_unlock(&termlk);
}

void fc_term_send_intr(void)
{
    pthread_mutex_lock(&termlk);
    if (!session_up) { pthread_mutex_unlock(&termlk); return; }
    if (dead) want_restart = 1;
#ifdef _WIN32
    else want_restart = 1;  /* 管道无 Ctrl+C：杀进程树并重启会话 */
#else
    else want_intr = 1;
#endif
    pthread_mutex_unlock(&termlk);
}

void fc_term_clear(void)
{
    pthread_mutex_lock(&termlk);
    if (session_up) want_clear = 1;
    pthread_mutex_unlock(&termlk);
}

/* 锁内取全局第 gi 行（历史+屏幕合并空间）到 out（容量 FC_TERM_MAX_COLS） */
static void term_row_cells(int gi, int *used_out, fc_term_cell *out)
{
    int cc = cols;
    if (gi < hist_count) {
        term_histline *h = &hist[(hist_oldest + gi) % FC_TERM_HIST];
        int n = h->used < cc ? h->used : cc;
        memcpy(out, h->c, sizeof(fc_term_cell) * (size_t)n);
        for (int i = n; i < cc; i++) memset(&out[i], 0, sizeof out[i]);
        *used_out = cc;
        return;
    }
    int sr = gi - hist_count;
    if (sr >= rows) {
        for (int i = 0; i < cc; i++) memset(&out[i], 0, sizeof out[i]);
        *used_out = 0;
        return;
    }
    const VTermState *st = vt ? vterm_obtain_state(vt) : NULL;
    for (int i = 0; i < cc; i++) {
        VTermPos pos = { sr, i };
        VTermScreenCell cell;
        if (vt && vterm_screen_get_cell(scr, pos, &cell)) cell_convert(st, &cell, &out[i]);
        else memset(&out[i], 0, sizeof out[i]);
    }
    *used_out = cc;
}

fc_term_meta fc_term_fetch(int first, int nrows, fc_term_cell *out, int cap_cells)
{
    static fc_term_cell scratch[FC_TERM_MAX_COLS];
    fc_term_meta m;
    pthread_mutex_lock(&termlk);
    m.alive = session_up && worker_run;
    m.dead = dead;
    m.cols = cols;
    m.rows = rows;
    m.hist_rows = hist_count;
    int cc = cols;
    for (int r = 0; r < nrows; r++) {
        if ((size_t)(r + 1) * (size_t)cc > (size_t)cap_cells) break;
        int used = 0;
        term_row_cells(first + r, &used, scratch);
        memcpy(out + (size_t)r * cc, scratch, sizeof(fc_term_cell) * (size_t)cc);
    }
    pthread_mutex_unlock(&termlk);
    return m;
}

/* ---- UI：底部面板「终端」页本体 ---- */

static unsigned int u8_put(char *d, unsigned int cp)
{
    if (cp < 0x80) { d[0] = (char)cp; return 1; }
    if (cp < 0x800) { d[0] = (char)(0xC0 | cp >> 6); d[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        d[0] = (char)(0xE0 | cp >> 12); d[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        d[2] = (char)(0x80 | (cp & 0x3F)); return 3;
    }
    d[0] = (char)(0xF0 | cp >> 18); d[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    d[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); d[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

/* 行文本按前景色切段绘制；同段内 cp==0（空格/宽字符右半）画空格。仅 UI 线程。
   DEF_FG 段用主题前景令牌，由 CUI 绘制时解析，深浅主题自动跟随。 */
static void term_draw_row(cui_ctx *ui, fc_term_cell *cell, int used)
{
    static char runbuf[FC_TERM_MAX_COLS * 4 + 8];
    cui_row(ui, .width = CUI_FILL, .gap = 0, .align = CUI_ALIGN_START) {
        int i = 0;
        while (i < used) {
            int j = i + 1;
            while (j < used &&
                   (cell[j].flags & FC_TERM_DEF_FG) == (cell[i].flags & FC_TERM_DEF_FG) &&
                   ((cell[i].flags & FC_TERM_DEF_FG) ||
                    (cell[j].fg[0] == cell[i].fg[0] && cell[j].fg[1] == cell[i].fg[1] &&
                     cell[j].fg[2] == cell[i].fg[2])))
                j++;
            size_t o = 0;
            for (int k = i; k < j; k++) {
                unsigned int cp = cell[k].cp;
                if (cp == 0) cp = ' ';
                o += u8_put(runbuf + o, cp);
            }
            runbuf[o] = 0;
            cui_color col = CUI_COLOR_FOREGROUND;
            if (!(cell[i].flags & FC_TERM_DEF_FG))
                col = (cui_color){ cell[i].fg[0], cell[i].fg[1], cell[i].fg[2], 255 };
            cui_text_ex(ui, runbuf, &(cui_text_opts){
                .font = CUI_FONT_MONO, .size = 13.0f, .color = col,
                .nowrap = true, .line_height = 1.0f, .width = CUI_FIT });
            i = j;
        }
        if (used == 0)
            cui_text_ex(ui, " ", &(cui_text_opts){
                .font = CUI_FONT_MONO, .size = 13.0f,
                .color = CUI_COLOR_FOREGROUND, .nowrap = true, .line_height = 1.0f });
    }
}

void fc_term_draw_body(cui_ctx *ui, const char *hint, const char *send_label,
                       const char *intr_label, const char *clear_label,
                       const char *autoscroll_label, const char *exit_note,
                       const char *restart_label)
{
    static fc_term_cell rowbuf[FC_TERM_MAX_COLS];
    static char input[1024];
    static bool autoscroll = true;
    static float scroll_back = 0;   /* 距底部的行数 */

    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MONO, 13.0f, "M", 1);
    float cw = m.width > 0 ? m.width : 8.0f;
    float lh = m.line_height > 0 ? m.line_height : 13.0f * 1.45f;

    /* 会话状态快照 */
    pthread_mutex_lock(&termlk);
    int up = session_up, isdead = dead;
    int grows = rows;
    int cr = cur_r, cc2 = cur_c, cv = cur_vis;
    pthread_mutex_unlock(&termlk);

    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .gap = 4) {
        /* 工具行 */
        cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
            cui_text_ex(ui, hint, &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
            cui_spacer(ui);
            cui_checkbox(ui, autoscroll_label, &autoscroll);
            if (cui_button(ui, clear_label, .size = CUI_SIZE_SM, .disabled = !up))
                fc_term_clear();
            if (cui_button(ui, intr_label, .size = CUI_SIZE_SM, .variant = CUI_BUTTON_DANGER,
                           .disabled = !up))
                fc_term_send_intr();
        }
        if (up) {
            /* 网格区高度按屏幕行数；用上一帧网格框实测宽请求动态调整 */
            static cui_id prev_gid;
            int vis = grows;
            if (vis < 4) vis = 4;
            if (prev_gid) {
                cui_rect gr = cui_get_rect(ui, prev_gid);
                if (gr.w > cw * 20 && gr.h > lh * 4) {
                    int nc = (int)(gr.w / cw);
                    int nr = (int)(gr.h / lh);
                    if (nc > FC_TERM_MAX_COLS) nc = FC_TERM_MAX_COLS;
                    if (nr > FC_TERM_MAX_ROWS) nr = FC_TERM_MAX_ROWS;
                    pthread_mutex_lock(&termlk);
                    if (nc != cols || nr != rows) { pend_cols = nc; pend_rows = nr; pend_resize = 1; }
                    pthread_mutex_unlock(&termlk);
                }
            }
            cui_id gid = cui_box_begin(ui, &(cui_box){ .id = "term-grid",
                                       .width = CUI_FILL, .height = CUI_PX(lh * vis),
                                       .gap = 0, .clip = true, .bg = CUI_COLOR_SURFACE_MUTED });
            prev_gid = gid;
            /* 滚轮回看（+y 向上） */
            cui_wheel_region(ui, gid, cui_last_rect(ui));
            cui_vec2 wh = { 0, 0 };
            if (cui_wheel_take(ui, gid, &wh)) {
                if (wh.y > 0) { autoscroll = false; scroll_back += wh.y; }
                else scroll_back += wh.y;
            }
            pthread_mutex_lock(&termlk);
            int total = hist_count + rows;
            pthread_mutex_unlock(&termlk);
            float maxback = total > vis ? (float)(total - vis) : 0;
            if (scroll_back > maxback) scroll_back = maxback;
            if (scroll_back < 0) scroll_back = 0;
            if (autoscroll) scroll_back = 0;
            if (maxback <= 0) { autoscroll = true; scroll_back = 0; }
            int first = total - vis - (int)scroll_back;
            if (first < 0) first = 0;
            for (int vr = 0; vr < vis; vr++) {
                int gi = first + vr;
                int used = 0;
                pthread_mutex_lock(&termlk);
                term_row_cells(gi, &used, rowbuf);
                /* 光标格：块字符近似反显（DEF_BG 底用前景令牌即 DEF_FG 色） */
                if (cv && !dead && used > 0 && gi == hist_count + cr && cc2 < cols) {
                    fc_term_cell *k = &rowbuf[cc2];
                    if (!(k->flags & FC_TERM_DEF_BG)) {
                        k->fg[0] = k->bg[0]; k->fg[1] = k->bg[1]; k->fg[2] = k->bg[2];
                        k->flags &= (unsigned char)~FC_TERM_DEF_FG;
                    } else k->flags |= FC_TERM_DEF_FG;
                    k->cp = 0x2588; /* █ */
                }
                pthread_mutex_unlock(&termlk);
                term_draw_row(ui, rowbuf, used);
            }
            cui_box_end(ui);
            if (isdead) {
                cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
                    cui_text_ex(ui, exit_note, &(cui_text_opts){ .size = 12.0f,
                                .color = CUI_COLOR_WARNING });
                    cui_spacer(ui);
                    if (cui_button(ui, restart_label, .size = CUI_SIZE_SM))
                        fc_term_send_intr();
                }
            }
        }
        /* 行输入 */
        cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
            int can = up && !isdead;
            int f = cui_input(ui, "term-input", input, sizeof input,
                              .size = CUI_SIZE_SM, .width = CUI_FILL,
                              .placeholder = hint, .prefix = "$", .disabled = !can);
            int clicked = cui_button(ui, send_label, .size = CUI_SIZE_SM, .disabled = !can);
            if ((f & CUI_SUBMITTED) || clicked) {
                if (input[0]) {
                    fc_term_send_line(input);
                    input[0] = 0;
                    scroll_back = 0;
                    autoscroll = true;
                }
            }
        }
    }
}
