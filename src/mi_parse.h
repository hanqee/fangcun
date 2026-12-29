#ifndef FANGCUN_MI_PARSE_H
#define FANGCUN_MI_PARSE_H

#include "single_file.h"

/* 0103（0005 §十）：GDB/MI2 文本的纯函数解析层。无进程、无 UI、无 malloc：
   定容节点池＋字符串池，容量不足/结构畸形一律返回错误，绝不部分填充。
   会话层（debugger.c）按行喂入，UI 不接触本层结构。 */

typedef enum {
    FC_MI_RESULT = 0,  /* ^done/^error/^running */
    FC_MI_EXEC,        /* * （执行状态变化，如 *stopped） */
    FC_MI_STATUS,      /* + （运行输出/状态） */
    FC_MI_NOTIFY,      /* = （异步事件，如 =breakpoint-created） */
    FC_MI_CONSOLE,     /* ~ （控制台流文本） */
    FC_MI_TARGET,      /* @ （目标流文本） */
    FC_MI_PROMPT       /* (gdb) 空闲提示符 */
} fc_mi_class;

typedef enum { FC_MI_R_OK = 0, FC_MI_R_ERROR, FC_MI_R_RUNNING } fc_mi_result_kind;

typedef enum {
    FC_MI_V_STRING = 0, /* 带引号或裸标量，统一入池 */
    FC_MI_V_TUPLE,      /* {k=v,…}，child 为首字段节点 */
    FC_MI_V_LIST        /* [v,…]，child 为首元素 */
} fc_mi_value_kind;

#define FC_MI_MAX_NODES 320
#define FC_MI_POOL_CAP 8192
#define FC_MI_MAX_KEY 48
#define FC_MI_MAX_LINE 8192

typedef struct {
    char key[FC_MI_MAX_KEY]; /* 元组字段名；列表元素/流文本为空串 */
    unsigned char kind;      /* fc_mi_value_kind */
    int str_off;             /* 池内偏移；无文本为 -1 */
    int str_len;
    int child;               /* 首个子节点下标；无则 -1 */
    int next;                /* 兄弟节点下标；末尾 -1 */
} fc_mi_node;

typedef struct {
    unsigned char cls;       /* fc_mi_class */
    unsigned char res;       /* 仅 FC_MI_RESULT 有意义 */
    int token;               /* 记录前导令牌号；无则 -1 */
    int root;                /* 隐式顶层元组（或流文本节点）下标 */
    int node_count;
    int pool_used;
    fc_mi_node nodes[FC_MI_MAX_NODES];
    char pool[FC_MI_POOL_CAP];
} fc_mi_record;

/* 解析单条记录行（不含换行）。FC_OK 时 *out 完整可用；
   FC_INVALID＝语法畸形，FC_TOO_LARGE＝节点/池/键/行长超限。 */
fc_result fc_mi_parse_record(const char *line, size_t len, fc_mi_record *out);

/* 流缓冲分帧：查看 buf 头部一个完整单元（含 "(gdb)" 提示，可能与记录同行）。
   FC_MI_HAVE：*consumed>0 且 out 填充有效单元；
   FC_MI_NEED_MORE：无完整单元，*consumed 为已确认可丢弃的前缀（空行/噪声行），
                   调用方移走前缀后等待更多数据；
   FC_MI_OVERFLOW：单行超过 FC_MI_MAX_LINE，缓冲不可恢复，调用方应整体丢弃。
   无法解析的非空行按噪声计入 *consumed（gdb 偶发裸文本不致卡死会话）。 */
typedef enum { FC_MI_HAVE = 0, FC_MI_NEED_MORE, FC_MI_OVERFLOW } fc_mi_frame;
fc_mi_frame fc_mi_frame_next(const char *buf, size_t len, size_t *consumed,
                             fc_mi_record *out);

/* 字段查找：parent 的直接子节点中第一个 key 匹配的（键区分大小写）。 */
const fc_mi_node *fc_mi_find(const fc_mi_record *r, const fc_mi_node *parent,
                             const char *key);
/* 子链遍历：first_child 取 parent->child，next_sibling 取 cur->next；越界返回 NULL。 */
const fc_mi_node *fc_mi_first_child(const fc_mi_record *r, const fc_mi_node *parent);
const fc_mi_node *fc_mi_next_sibling(const fc_mi_record *r, const fc_mi_node *cur);
/* 取池内文本到 dst（截断安全，NUL 结尾）。n 无文本时 dst[0]=0。 */
void fc_mi_text(const fc_mi_record *r, const fc_mi_node *n, char *dst, size_t cap);
/* 取整数值；缺失或非数字返回 fallback。 */
int fc_mi_number(const fc_mi_record *r, const fc_mi_node *n, int fallback);

#endif
