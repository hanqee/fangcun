#ifndef FANGCUN_DEBUG_UI_H
#define FANGCUN_DEBUG_UI_H

#include "cui.h"
#include "debugger.h"
#include "stl_render.h"

/* 0103 第三批（0005 §十 R4 的 UI 层）：变量视图／调用栈／断点标记。
   本模块独占一个 fc_debug_session 与常驻 worker 线程（20ms 一拍
   fc_debug_pump，绝不在 UI 线程触泵）；UI 线程只做三件事——读快照
   （fc_dbgui_view／fc_dbgui_bkpt_lines）、投递请求（命令与展开，
   定容信箱，满则 FC_CONFLICT）、绘制本体（fc_dbgui_draw_body）。
   MI 文本与 varobj 协议细节全部留在会话层与渲染层，本文件之上不见。 */

#define FC_DBGUI_MAX_NODES 192

/* 变量树节点。key 为跨帧稳定句柄（UI 命中回传用），池在每次停止后重建。 */
typedef struct {
    char label[FC_DBG_VARO_NAME];   /* 显示名（表达式末段或元素名） */
    char value[FC_DBG_VARO_VAL];    /* 原值或渲染摘要（"size=4" 等） */
    char type[FC_DBG_VARO_TYPE];
    int key;
    int parent, first, next, last;  /* 树链：父／首子／次兄／末子，-1 无 */
    unsigned expandable : 1;        /* 有子级可看（容器或 numchild>0） */
} fc_dbgui_node;

/* 发布快照：worker 每拍整表重建，UI 加锁拷出后当帧绘制。
   tn[] 为 cui_tree_table 的平行结构数组，flags 带 OPEN/HAS_CHILDREN/LOADING。 */
typedef struct {
    int alive;                      /* worker 线程在跑（会话未必 STARTED） */
    fc_debug_phase phase;
    char status[192];               /* 停止原因／错误说明（已本地化） */
    int no_symbols;                 /* 断点被拒："No symbol table"（产物无 -g） */
    fc_debug_frame frames[FC_DBG_MAX_FRAMES];
    int frame_count;
    int sel_frame;                  /* 当前查看的帧 level */
    fc_dbgui_node nodes[FC_DBGUI_MAX_NODES];
    int node_count;
    cui_tree_node tn[FC_DBGUI_MAX_NODES];
    /* 0116（批次 C5）：~/@ 控制台流快照（gdb 警告文本），worker 每拍拷入。
       终止符多划 1 字节，UI 可直接当 C 串读。 */
    char console[FC_DBG_CONSOLE_CAP + 1];
    int console_len;
} fc_dbgui_view;

/* 启动会话并拉起 worker。gdb/exe/cwd 由调用方（main.c）解析好；
   ws_path＝调试对象所属的工作区（可为空：无工作区打开的散文件），
   会话内预置断点的下发与过滤都以它为归属基准。
   已有线程存活时返回 FC_CONFLICT（先 fc_dbgui_stop）。启动前登记的
   断点（fc_dbgui_toggle_breakpoint 在未存活时）会在 READY 后自动下推。 */
fc_result fc_dbgui_start(const char *gdb_path, const char *exe_path,
                         const char *cwd, const char *ws_path);

/* 幂等：请求终止。worker 负责收尾（terminate→close→线程退出）。 */
void fc_dbgui_stop(void);
int fc_dbgui_alive(void);

/* 命令请求：入队给 worker，立即返回。会话未存活一律 FC_INVALID；
   信箱满 FC_CONFLICT。 */
fc_result fc_dbgui_run(void);        /* -exec-run */
fc_result fc_dbgui_continue(void);   /* -exec-continue */
fc_result fc_dbgui_step_over(void);  /* -exec-next */
fc_result fc_dbgui_step_into(void);  /* -exec-step */
fc_result fc_dbgui_select_frame(int level); /* 切帧并刷新该帧局部表 */

/* 断点切换（按 ws＋file:line 主键）。ws＝登记时所属工作区（可为空）；
   未存活时只动预置断点表，编辑器线号槽标记即刻更新；存活时同时下发
   -break-insert/-break-delete。 */
fc_result fc_dbgui_toggle_breakpoint(const char *ws_path, const char *file, int line);
/* 该文件的断点行（1-based，升序、去重）：预置表（限同工作区或未归属
   条目）与会话表合并，文件比对容忍基名／全路径差异。返回条数。 */
int fc_dbgui_bkpt_lines(const char *ws_path, const char *file, int *out, int cap);

/* 树节点展开／折叠切换（key 取自快照）。折叠只改 UI 侧开合态；
   展开在未加载时排一次后台展开任务（容器走 stl_render 渲染链）。 */
fc_result fc_dbgui_toggle_expand(int key);

/* 读快照（加锁整表拷贝）。 */
void fc_dbgui_read_view(fc_dbgui_view *out);

/* 底部工具窗口"调试"标签本体：控制行＋状态＋（变量树｜调用栈）双栏。
   仅 UI 线程在 cui 帧内调用。 */
void fc_dbgui_draw_body(cui_ctx *ui);

#endif
