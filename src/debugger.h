#ifndef FANGCUN_DEBUGGER_H
#define FANGCUN_DEBUGGER_H

#include "single_file.h"
#include "mi_parse.h"
#include "process.h"

/* 0103（0005 §十）：GDB/MI 会话状态机。传输复用 fc_proc_*（0081），
   解析复用 mi_parse（本批）；UI 只读 fc_debug_state，不接触 MI 结构。
   全部固定内存、无 malloc；pump 必须在后台任务线程周期调用
   （Windows 下 fc_proc_write 可能阻塞，禁止 UI 线程直接 pump）。 */

typedef enum {
    FC_DBG_IDLE = 0,    /* 未启动 */
    FC_DBG_STARTING,    /* 已 spawn，等待首个 (gdb) 提示 */
    FC_DBG_READY,       /* 已就绪（可下断点） */
    FC_DBG_RUNNING,     /* 目标运行中 */
    FC_DBG_STOPPED,     /* 停在断点/单步/信号处 */
    FC_DBG_EXITED,      /* 目标或 gdb 正常结束 */
    FC_DBG_FAILED       /* 启动失败或 gdb 异常早亡 */
} fc_debug_phase;

#define FC_DBG_FILE_CAP 256
#define FC_DBG_MAX_BKPTS 64
#define FC_DBG_MAX_FRAMES 64
#define FC_DBG_MAX_VARS 64
#define FC_DBG_CMDQ 16
#define FC_DBG_CMD_CAP 192
#define FC_DBG_CONSOLE_CAP 2048

typedef struct {
    char file[FC_DBG_FILE_CAP];
    int line;
    int number;            /* gdb 断点号；未回填 -1（pending） */
    unsigned char pending; /* 1＝gdb 尚未确认（文件未加载等） */
} fc_debug_bkpt;

typedef struct {
    int level;
    char func[128];
    char file[FC_DBG_FILE_CAP];
    int line;
} fc_debug_frame;

typedef struct {
    char name[128];
    char type[128];
    char value[256];
} fc_debug_var;

typedef struct {
    fc_debug_phase phase;
    char error_msg[256];   /* 最近一次 ^error 或启动失败说明 */
    char stop_reason[64];  /* breakpoint-hit / end-stepping / ... */
    int stop_bkpt;         /* 命中的断点号；无则 -1 */
    fc_debug_bkpt bkpts[FC_DBG_MAX_BKPTS];
    int bkpt_count;
    fc_debug_frame frames[FC_DBG_MAX_FRAMES];
    int frame_count;
    fc_debug_var vars[FC_DBG_MAX_VARS];
    int var_count;         /* 0＝未拉取或空作用域 */
    char console[FC_DBG_CONSOLE_CAP]; /* ~/@ 流合并缓冲，溢出丢最旧 */
    int console_len;
} fc_debug_state;

typedef struct {
    char cmd[FC_DBG_CMD_CAP];
    int token;
    unsigned char kind;    /* 内部命令类别，见 debugger.c */
} fc_debug_cmd;

typedef struct {
    fc_proc *proc;
    fc_debug_state st;
    char stream[2 * FC_MI_MAX_LINE];
    size_t stream_len;
    fc_debug_cmd q[FC_DBG_CMDQ];
    int q_head;
    int q_len;
    int send_off;          /* q 首条已写字节数（短写续写游标） */
    int out_token;         /* 已完整写出、等待结果的令牌；无则 -1 */
    int out_kind;
    int next_token;
    int killed;            /* 已请求终止 */
} fc_debug_session;

/* spawn `gdb --interpreter=mi2 -q [exe]`。gdb 缺失/起不来返回 FC_TOOL_MISSING
   或 FC_IO 并置 phase=FC_DBG_FAILED；exe_path 可为 NULL（随后 --file）。 */
fc_result fc_debug_start(fc_debug_session *s, const char *gdb_path,
                         const char *exe_path, const char *cwd);

/* 非阻塞推进：读流→分帧→派发→（无未决命令时）写队首。每次 UI tick/任务
   循环调用一次；返回无意义，状态看 fc_debug_state_of。 */
void fc_debug_pump(fc_debug_session *s);

/* 命令入队（均要求会话已 STARTING/READY/STOPPED，否则 FC_INVALID）。
   breakpoint 先本地登记 pending，通知回填号；run/continue/step 触发
   phase 迁移；refresh_* 拉取对应表。队满返回 FC_CONFLICT。 */
fc_result fc_debug_breakpoint(fc_debug_session *s, const char *file, int line);
fc_result fc_debug_delete_breakpoint(fc_debug_session *s, const char *file,
                                     int line);
fc_result fc_debug_run(fc_debug_session *s);
fc_result fc_debug_continue(fc_debug_session *s);
fc_result fc_debug_step_over(fc_debug_session *s);
fc_result fc_debug_step_into(fc_debug_session *s);
fc_result fc_debug_refresh_stack(fc_debug_session *s);
fc_result fc_debug_refresh_locals(fc_debug_session *s, int frame);

/* 请求退出：写 `-gdb-exit`；若会话已死或队列不可用则直接杀进程组。 */
void fc_debug_terminate(fc_debug_session *s);
/* terminate 后反复 pump 一段时间仍未退，则强杀。 */
void fc_debug_kill(fc_debug_session *s);
/* 幂等：kill + 释放进程句柄 + 会话清零回 IDLE。 */
void fc_debug_close(fc_debug_session *s);

static inline const fc_debug_state *fc_debug_state_of(fc_debug_session *s) {
    return &s->st;
}

#endif
