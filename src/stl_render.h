#ifndef FANGCUN_STL_RENDER_H
#define FANGCUN_STL_RENDER_H

#include "single_file.h"

/* 0103（0005 §十一）：STL 渲染层（P-a：vector/string/pair/智能指针）。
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
    FC_STL_SHARED_PTR
} fc_stl_kind;

typedef enum {
    FC_STL_RAW = 0,   /* 不做特殊展开：沿用 varobj 原始成员视图 */
    FC_STL_CHILDREN,  /* 常规子节点展开（varobj 天然给出字段子节点） */
    FC_STL_ARRAY_EXPR /* 以 expr 建伪数组 varobj，复用现有变量展开机制 */
} fc_stl_expand;

#define FC_STL_MEMBER_NAME 96
#define FC_STL_MEMBER_VALUE 128
#define FC_STL_TYPE_ARG 128
#define FC_STL_SUMMARY_CAP 64
#define FC_STL_EXPR_CAP 256
#define FC_STL_MAX_EXPAND 1024 /* 单容器展开上限，超限截断 */

typedef struct {
    char name[FC_STL_MEMBER_NAME]; /* varobj 全名（点分），如 "v._M_impl._M_start" */
    char value[FC_STL_MEMBER_VALUE];
} fc_stl_member;

typedef struct {
    fc_stl_kind kind;
    int ok;             /* 0＝布局失配/字段缺失 → 调用方回落原始视图 */
    fc_stl_expand expand;
    char summary[FC_STL_SUMMARY_CAP]; /* "size=3"/"length=5"/"empty"；无则空 */
    char expr[FC_STL_EXPR_CAP];       /* 仅 expand=FC_STL_ARRAY_EXPR 时有效 */
    int count;          /* 可展开子节点数；-1＝未知 */
    int truncated;      /* 1＝真实规模超出 FC_STL_MAX_EXPAND，expr 只含前段 */
} fc_stl_view;

/* 类型识别：剥离 const/volatile/class/struct/union 前缀与 std::
   （basic_string 兼容 std::__cxx11:: 内联命名空间），模板实参按 <>
   嵌套深度取第一、二个顶层参数（如 vector 的元素类型、map 的键值），
   分别复制到 elem/elem2；无模板实参时为空串，唯 std::string 别名
   给出 "char"。无法识别返回 FC_STL_NONE。 */
fc_stl_kind fc_stl_classify(const char *type, char *elem, size_t elem_cap,
                            char *elem2, size_t elem2_cap);

/* 渲染一个容器变量。rows 为该变量 varobj 的成员行（调用方递归取到
   叶子字段；查找按点分名的末段匹配，故带前缀或不带前缀的行名都行）。
   elem_size＝元素类型 sizeof（调用方经 -data-evaluate-expression
   "sizeof(T)" 求得），仅 vector 需要；传 0 则 vector 回落。
   返回 FC_INVALID＝参数非法；FC_OK＝*out 已填充，是否回落看 out->ok，
   回落不是错误。 */
fc_result fc_stl_render(const char *type, const fc_stl_member *rows, int nrows,
                        unsigned long long elem_size, fc_stl_view *out);

#endif
