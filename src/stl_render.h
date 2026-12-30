#ifndef FANGCUN_STL_RENDER_H
#define FANGCUN_STL_RENDER_H

#include "single_file.h"

/* 0103（0005 §十一）：STL 渲染层（P-a：vector/string/pair/智能指针；
   P-b 首段：map/set 红黑树中序；P-b 余段：unordered 家族桶链单表
   中序、deque 分段映射。导航编排在 debug_ui，本层只给模式与纯表达式
   构造）。
   容器布局按 libstdc++（GCC 14.2 基线）头文件独立实现，仅核对过 gdb
   printer 的取字段路径语义一致，未复制任何 GPLv3 脚本代码。
   本层纯函数：输入类型字符串与 varobj 已取回的成员行，输出摘要与
   子节点展开用的伪数组表达式；无进程、无 malloc。任一步字段缺失或
   解析失败置 ok=0，调用方回落原始成员视图——识别失败不是错误。 */

typedef enum {
    FC_STL_NONE = 0, /* 未识别 → 回落 */
    FC_STL_VECTOR,
    FC_STL_STRING,   /* basic_string 与 std::string 别名 */
    FC_STL_MAP,      /* map/multimap（红黑树同布局） */
    FC_STL_SET,      /* set/multiset */
    FC_STL_PAIR,
    FC_STL_UNIQUE_PTR,
    FC_STL_SHARED_PTR,
    FC_STL_UMAP,     /* unordered_map/multimap（哈希单链同布局） */
    FC_STL_USET,     /* unordered_set/multiset */
    FC_STL_DEQUE
} fc_stl_kind;

typedef enum {
    FC_STL_RAW = 0,   /* 不做特殊展开：沿用 varobj 原始成员视图 */
    FC_STL_CHILDREN,  /* 常规子节点展开（varobj 天然给出字段子节点） */
    FC_STL_ARRAY_EXPR,/* 以 expr 建伪数组 varobj，复用现有变量展开机制 */
    FC_STL_RB_WALK,   /* map/set：按 expr 的 value_type 走红黑树中序（P-b），
                         导航与取值表达式由 rb_node_expr/rb_value_expr 构造 */
    FC_STL_HB_WALK,   /* unordered：走 _M_before_begin 哈希单链（桶链穿表），
                         表头/后继/取值表达式由 hb_* 系列构造 */
    FC_STL_DEQ_WALK   /* deque：按 _M_start/_M_finish 分段映射算元素地址，
                         取值与 slot 表达式由 deq_* 系列构造 */
} fc_stl_expand;

#define FC_STL_MEMBER_NAME 96
#define FC_STL_MEMBER_VALUE 128
#define FC_STL_TYPE_ARG 128
#define FC_STL_SUMMARY_CAP 64
#define FC_STL_EXPR_CAP 256
#define FC_STL_MAX_EXPAND 1024 /* 单容器展开上限，超限截断 */
#define FC_STL_WALK_MAX_NODES 64 /* 链式走表（红黑树/哈希/分段）显示节点上限 */

typedef struct {
    char name[FC_STL_MEMBER_NAME]; /* varobj 全名（点分），如 "v._M_impl._M_start" */
    char value[FC_STL_MEMBER_VALUE];
} fc_stl_member;

typedef struct {
    fc_stl_kind kind;
    int ok;             /* 0＝布局失配/字段缺失 → 调用方回落原始视图 */
    fc_stl_expand expand;
    char summary[FC_STL_SUMMARY_CAP]; /* "size=3"/"length=5"/"empty"；无则空 */
    char expr[FC_STL_EXPR_CAP];       /* ARRAY_EXPR＝伪数组表达式；
                                         RB/HB_WALK＝value_type 拼写；
                                         DEQ_WALK＝元素类型拼写；其余空 */
    int count;          /* 可展开子节点数；-1＝未知 */
    int truncated;      /* 1＝真实规模超出显示上限，只挂前段 */
    /* DEQ_WALK 专用：分段映射参数（由成员行推导，供 debug_ui 走块） */
    unsigned long long deq_sf; /* 首块基址（start._M_first） */
    unsigned long long deq_sn; /* slot0 地址（start._M_node） */
    int deq_e;                /* 每块元素数（(last-first)/elem_size） */
    int deq_off0;             /* 首元素在首块内的序号 */
} fc_stl_view;

/* 类型识别：剥离 const/volatile/class/struct/union 前缀与 std::
   （basic_string 兼容 std::__cxx11:: 内联命名空间），模板实参按 <>
   嵌套深度取第一、二个顶层参数（如 vector 的元素类型、map 的键值），
   分别复制到 elem/elem2；无模板实参时为空串，唯 std::string 别名
   给出 "char"。无法识别返回 FC_STL_NONE。 */
fc_stl_kind fc_stl_classify(const char *type, char *elem, size_t elem_cap,
                            char *elem2, size_t elem2_cap);

/* 渲染一个容器变量。rows 为该变量 varobj 的成员行（调用方递归取到
   叶子字段；查找按点分名的末段匹配，故带前缀或不带前缀的行名都行；
   deque 的 start/finish 叶子同名，按双段后缀区分）。
   elem_size＝元素类型 sizeof（调用方经 -data-evaluate-expression
   "sizeof(T)" 求得），vector/deque 需要；
   ptr_size＝sizeof(void *)（第二次求值），deque 的 slot 距离换算需要；
   传 0 则对应容器回落。
   返回 FC_INVALID＝参数非法；FC_OK＝*out 已填充，是否回落看 out->ok，
   回落不是错误。 */
fc_result fc_stl_render(const char *type, const fc_stl_member *rows, int nrows,
                        unsigned long long elem_size,
                        unsigned long long ptr_size, fc_stl_view *out);

/* 红黑树导航节点表达式：*(std::_Rb_tree_node_base*)0x<addr>
   （节点基址嵌进 varobj 名即可平名定位，无须路径链）。 */
void fc_stl_rb_node_expr(unsigned long long addr, char *out, size_t cap);

/* 红黑树节点值字段表达式：
   ((std::_Rb_tree_node<value_type>*)0x<addr>)->_M_value_field
   value_type 取 fc_stl_view.expr（RB 模式下的值类型拼写）。空拼写、
   截断或非法地址返回 0；成功返回 1。 */
int fc_stl_rb_value_expr(const char *value_type, unsigned long long addr,
                         char *out, size_t cap);

/* 哈希单链（桶链）表达式族。first 为求值 varobj 全名的成员路径
   （取 _M_before_begin 幽灵节点的 _M_nxt 即首元素）；next 为节点
   基址取后继；value 为节点内 _M_storage（值域，偏移与缓存哈希
   模板实参无关，一律按 false 型铸造取地址）。 */
void fc_stl_hb_first_expr(const char *var, char *out, size_t cap);
void fc_stl_hb_next_expr(unsigned long long addr, char *out, size_t cap);
int fc_stl_hb_value_expr(const char *value_type, unsigned long long addr,
                         char *out, size_t cap);

/* deque 分段映射表达式族：slot0 为 _M_map 中首块槽位地址，k 为块序
   （绕开硬编码指针宽度，用指针算术步进）；value 为元素绝对地址取值。
   空类型拼写或截断返回 0。 */
void fc_stl_deq_slot_expr(unsigned long long slot0, int k, char *out,
                          size_t cap);
int fc_stl_deq_value_expr(const char *elem_type, unsigned long long addr,
                          char *out, size_t cap);

#endif
