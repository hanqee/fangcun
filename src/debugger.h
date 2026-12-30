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
#define FC_DBG_MAX_VAROS 128
#define FC_DBG_VARO_NAME 96
#define FC_DBG_VARO_TYPE 96
#define FC_DBG_VARO_VAL 160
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

/* varobj 行（§十一子节点展开的底座）：-var-create/-var-list-children
   的结果按 name 主键入表；停止/刷新局部表/恢复运行时整表作废。 */
typedef struct {
    char name[FC_DBG_VARO_NAME]; /* varobj 名，如 "loc0._M_impl._M_start" */
    char type[FC_DBG_VARO_TYPE];
    char value[FC_DBG_VARO_VAL];
    int numchild;                /* -1＝gdb 未给出 */
} fc_debug_varobj;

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
    fc_debug_varobj varos[FC_DBG_MAX_VAROS];
    int varo_count;
    char console[FC_DBG_CONSOLE_CAP]; /* ~/@ 流合并缓冲，溢出丢最旧 */
    int console_len;
    /* 命令完成计数：每条已匹配结果（含 ^error）与随 *stopped 或 *running
       终结的执行命令各 +1。调用方在发送前记录、发送后轮询超过旧值即得
       "我这条命令已回执"，供 debug_ui 的展开机判定步进完成。 */
    unsigned long cmd_done;
    char eval_value[256];      /* 最近一次 -data-evaluate-expression 的值 */
    unsigned char eval_state;  /* 0＝从未求值, 1＝在途, 2＝成功, 3＝^error */
    unsigned char no_symbols;  /* 0111（0005 §10.4）：设断点撞上"No symbol table"——产物无调试信息 */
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
    char varo_focus[FC_DBG_VARO_NAME]; /* 最近一次 children 命令的父名（回填 numchild 用） */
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

/* varobj 命令（供 stl_render 取成员行与挂伪数组表达式）：
   var_create 以固定 name 建对象、exp 为求值表达式（伪数组
   "*(T*)0x.. @ n" 由调用方拼好）；var_children 拉直接子节点入表；
   var_delete 本地连同 "name." 前缀的后代行一起删。name/exp 含空白、
   引号等 MI 特殊字符返回 FC_INVALID（表达式整体加引号送出）。
   结果回填与 -var-list-children 的子行都进 st.varos。 */
fc_result fc_debug_var_create(fc_debug_session *s, const char *name,
                              const char *exp);
fc_result fc_debug_var_children(fc_debug_session *s, const char *name);
fc_result fc_debug_var_delete(fc_debug_session *s, const char *name);

/* 标量求值（stl_render 取 sizeof(T) 等）：-data-evaluate-expression 整串
   加引号送出，字符集校验同 var_create 的 exp。结果落 st.eval_value／
   st.eval_state；同一时刻只应有一个在途求值（会话命令本就串行）。 */
fc_result fc_debug_eval(fc_debug_session *s, const char *expr);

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
