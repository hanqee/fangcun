/* 0103（0005 §十一）：STL 渲染层纯函数实现，约定见 stl_render.h。
   三步：类型识别 → 布局规则（libstdc++ 私有成员名，硬编码于本文件）
   → 由成员行算出伪数组表达式。任何失配 ok=0 回落，不报错。 */
#include "stl_render.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int skip_tok(const char **pp, const char *tok) {
    const char *p = *pp;
    size_t n = strlen(tok);
    if (strncmp(p, tok, n)) return 0;
    if (p[n] != ' ' && p[n] != '\t') return 0;
    *pp = p + n;
    return 1;
}

/* 复制 [a,b) 并剥离首尾空白，截断安全 */
static void trim_copy(const char *a, const char *b, char *dst, size_t cap) {
    if (!cap) return;
    while (a < b && isspace((unsigned char)*a)) a++;
    while (b > a && isspace((unsigned char)b[-1])) b--;
    size_t n = (size_t)(b - a);
    if (n > cap - 1) n = cap - 1;
    memcpy(dst, a, n);
    dst[n] = 0;
}

/* lt 指向族名后的 '<'：按深度取前两个顶层模板实参。
   未闭合等畸形不判错——取到多少算多少，后续布局匹配自会回落。 */
static void split_args(const char *lt, char *a1, size_t c1, char *a2,
                       size_t c2) {
    const char *p = lt + 1;
    const char *start = p;
    int depth = 1, got2 = 0;
    for (;; p++) {
        char c = *p;
        int stop = 0;
        if (c == '<') depth++;
        else if (c == '>') { depth--; if (depth == 0) stop = 1; }
        else if (c == ',' && depth == 1) stop = 1;
        else if (c == '\0') { stop = 1; p--; }
        if (!stop) continue;
        if (!got2) {
            trim_copy(start, p, a1, c1);
            if (c != ',') return; /* '>' 或行尾：单实参族 */
            start = p + 1;
            got2 = 1;
        } else {
            trim_copy(start, p, a2, c2);
            return; /* map/set 第三、四个 allocator 参数不需要 */
        }
    }
}

static const struct {
    const char *name;
    fc_stl_kind kind;
    unsigned char need_angle; /* 0＝允许无模板实参的别名（std::string） */
} stl_families[] = {
    {"vector", FC_STL_VECTOR, 1},
    {"basic_string", FC_STL_STRING, 1},
    {"string", FC_STL_STRING, 0},
    {"map", FC_STL_MAP, 1},
    {"multimap", FC_STL_MAP, 1},
    {"set", FC_STL_SET, 1},
    {"multiset", FC_STL_SET, 1},
    {"pair", FC_STL_PAIR, 1},
    {"unique_ptr", FC_STL_UNIQUE_PTR, 1},
    {"shared_ptr", FC_STL_SHARED_PTR, 1},
    /* unordered_set 的模板实参表以 hash/equal_to 起始，与 map 型不同，
       故哈希族按"有无键值对"拆两个 kind，避免拿第二实参当 mapped */
    {"unordered_map", FC_STL_UMAP, 1},
    {"unordered_multimap", FC_STL_UMAP, 1},
    {"unordered_set", FC_STL_USET, 1},
    {"unordered_multiset", FC_STL_USET, 1},
    {"deque", FC_STL_DEQUE, 1},
};

fc_stl_kind fc_stl_classify(const char *type, char *elem, size_t elem_cap,
                            char *elem2, size_t elem2_cap) {
    if (elem && elem_cap) elem[0] = 0;
    if (elem2 && elem2_cap) elem2[0] = 0;
    if (!type) return FC_STL_NONE;

    const char *p = type;
    for (;;) { /* 反复剥离顶层限定词 */
        while (isspace((unsigned char)*p)) p++;
        if (!skip_tok(&p, "const") && !skip_tok(&p, "volatile") &&
            !skip_tok(&p, "class") && !skip_tok(&p, "struct") &&
            !skip_tok(&p, "union"))
            break;
    }
    if (!strncmp(p, "std::", 5)) {
        p += 5;
        if (!strncmp(p, "__cxx11::", 9)) p += 9;
    }
    const char *start = p;
    while (isalnum((unsigned char)*p) || *p == '_') p++;
    size_t tl = (size_t)(p - start);
    while (isspace((unsigned char)*p)) p++;

    for (size_t i = 0; i < sizeof stl_families / sizeof stl_families[0]; i++) {
        const char *f = stl_families[i].name;
        if (tl != strlen(f) || strncmp(start, f, tl)) continue;
        if (*p == '<') {
            split_args(p, elem, elem_cap, elem2, elem2_cap);
            return stl_families[i].kind;
        }
        if (stl_families[i].need_angle || *p != '\0')
            return FC_STL_NONE; /* 族名缺模板实参或后随杂 text：不认 */
        if (elem && elem_cap) snprintf(elem, elem_cap, "char");
        return stl_families[i].kind; /* std::string 别名 */
    }
    return FC_STL_NONE;
}

/* 成员行按点分全名存；查找只比对末段，容忍 "v._M_impl._M_start"
   与 "_M_start" 两种给出方式。 */
static const fc_stl_member *row_find(const fc_stl_member *rows, int n,
                                     const char *leaf) {
    size_t ll = strlen(leaf);
    for (int i = 0; i < n; i++) {
        const char *nm = rows[i].name;
        size_t nl = strlen(nm);
        if (nl == ll && !strcmp(nm, leaf)) return &rows[i];
        if (nl > ll && nm[nl - ll - 1] == '.' &&
            !strcmp(nm + (nl - ll), leaf))
            return &rows[i];
    }
    return NULL;
}

/* 双段后缀匹配：叶子同名的中段区分（deque 的 start/finish 展开后
   各有 _M_cur/_M_first/_M_node）。匹配行名以 ".<mid>.<leaf>" 结尾
   或恰为 "<mid>.<leaf>"。 */
static const fc_stl_member *row_find2(const fc_stl_member *rows, int n,
                                      const char *mid, const char *leaf) {
    size_t ml = strlen(mid), ll = strlen(leaf);
    for (int i = 0; i < n; i++) {
        const char *nm = rows[i].name;
        size_t nl = strlen(nm);
        const char *s;
        if (nl >= ml + ll + 2 && nm[nl - (ml + ll + 2)] == '.') {
            s = nm + nl - (ml + ll + 1);
        } else if (nl == ml + ll + 1) {
            s = nm;
        } else {
            continue;
        }
        if (!strncmp(s, mid, ml) && s[ml] == '.' && !strcmp(s + ml + 1, leaf))
            return &rows[i];
    }
    return NULL;
}

/* 地址/十进制计数通用解析：strtoull base 0；前后空白容忍；
   "<unavailable>" 等非数字串解析失败。 */
static int parse_u64(const char *v, unsigned long long *out) {
    if (!v) return 0;
    const char *b = v;
    while (isspace((unsigned char)*b)) b++;
    if (!*b) return 0;
    char *end;
    unsigned long long u = strtoull(b, &end, 0);
    if (end == b) return 0;
    while (isspace((unsigned char)*end)) end++;
    if (*end) return 0;
    *out = u;
    return 1;
}

fc_result fc_stl_render(const char *type, const fc_stl_member *rows,
                        int nrows, unsigned long long elem_size,
                        unsigned long long ptr_size, fc_stl_view *out) {
    if (!type || !out || nrows < 0 || (nrows > 0 && !rows)) return FC_INVALID;
    memset(out, 0, sizeof *out);
    out->expand = FC_STL_RAW;
    out->count = -1;

    char elem[FC_STL_TYPE_ARG] = "", elem2[FC_STL_TYPE_ARG] = "";
    out->kind = fc_stl_classify(type, elem, sizeof elem, elem2, sizeof elem2);

    switch (out->kind) {
        case FC_STL_VECTOR: {
            /* vector<bool> 是位压缩特化，_M_start 非普通指针 → 回落 */
            if (!elem[0] || !strcmp(elem, "bool")) return FC_OK;
            const fc_stl_member *st = row_find(rows, nrows, "_M_start");
            const fc_stl_member *fi = row_find(rows, nrows, "_M_finish");
            unsigned long long a = 0, b = 0;
            if (!st || !fi || !parse_u64(st->value, &a) ||
                !parse_u64(fi->value, &b) || b < a || elem_size == 0)
                return FC_OK;
            unsigned long long cnt = (b - a) / elem_size;
            out->ok = 1;
            snprintf(out->summary, sizeof out->summary, "size=%llu", cnt);
            if (cnt == 0) { out->count = 0; return FC_OK; } /* 空容器无需伪数组 */
            out->expand = FC_STL_ARRAY_EXPR;
            if (cnt > FC_STL_MAX_EXPAND) {
                out->truncated = 1;
                cnt = FC_STL_MAX_EXPAND;
            }
            out->count = (int)cnt;
            snprintf(out->expr, sizeof out->expr, "*(%s*)0x%llx @ %llu", elem,
                     a, cnt);
            return FC_OK;
        }
        case FC_STL_STRING: {
            /* SSO 无需特判：内联时 _M_p 本就指向 _M_local_buf，
               *(C*)_M_p @ _M_string_length 两条路径同式成立。 */
            const fc_stl_member *pd = row_find(rows, nrows, "_M_p");
            const fc_stl_member *ln = row_find(rows, nrows, "_M_string_length");
            unsigned long long p = 0, len = 0;
            if (!pd || !ln || !parse_u64(pd->value, &p) ||
                !parse_u64(ln->value, &len))
                return FC_OK;
            out->ok = 1;
            snprintf(out->summary, sizeof out->summary, "length=%llu", len);
            unsigned long long disp = len > FC_STL_MAX_EXPAND
                                          ? FC_STL_MAX_EXPAND
                                          : len;
            if (len > FC_STL_MAX_EXPAND) out->truncated = 1;
            out->count = (int)disp;
            if (disp) {
                out->expand = FC_STL_ARRAY_EXPR;
                snprintf(out->expr, sizeof out->expr, "*(%s*)0x%llx @ %llu",
                         elem[0] ? elem : "char", p, disp);
            }
            return FC_OK;
        }
        case FC_STL_MAP:
        case FC_STL_SET: {
            /* P-b 首段：给出规模＋中序遍历所需 value_type 拼写。
               value_type 缺失（模板实参解析失败）时退回仅摘要。 */
            const fc_stl_member *nc = row_find(rows, nrows, "_M_node_count");
            unsigned long long n = 0;
            if (!nc || !parse_u64(nc->value, &n)) return FC_OK;
            out->ok = 1;
            snprintf(out->summary, sizeof out->summary, "size=%llu", n);
            if (n == 0) { out->count = 0; return FC_OK; }
            char vt[FC_STL_EXPR_CAP];
            int typed = 0;
            if (out->kind == FC_STL_MAP && elem[0] && elem2[0])
                typed = snprintf(vt, sizeof vt, "std::pair<const %s, %s>",
                                 elem, elem2) < (int)sizeof vt;
            else if (out->kind == FC_STL_SET && elem[0])
                typed = snprintf(vt, sizeof vt, "%s", elem) < (int)sizeof vt;
            if (!typed) return FC_OK;
            snprintf(out->expr, sizeof out->expr, "%s", vt);
            out->expand = FC_STL_RB_WALK;
            if (n > FC_STL_WALK_MAX_NODES) {
                out->truncated = 1;
                n = FC_STL_WALK_MAX_NODES;
            }
            out->count = (int)n;
            return FC_OK;
        }
        case FC_STL_UMAP:
        case FC_STL_USET: {
            /* P-b 余段：哈希单链（穿桶）。规模取 _M_element_count，
               桶数为摘要辅助；元素次序按链表序（与桶号无关）。 */
            const fc_stl_member *ec = row_find(rows, nrows, "_M_element_count");
            unsigned long long n = 0;
            if (!ec || !parse_u64(ec->value, &n)) return FC_OK;
            out->ok = 1;
            const fc_stl_member *bc = row_find(rows, nrows, "_M_bucket_count");
            unsigned long long b = 0;
            if (bc && parse_u64(bc->value, &b))
                snprintf(out->summary, sizeof out->summary,
                         "size=%llu buckets=%llu", n, b);
            else
                snprintf(out->summary, sizeof out->summary, "size=%llu", n);
            if (n == 0) { out->count = 0; return FC_OK; }
            char vt[FC_STL_EXPR_CAP];
            int typed = 0;
            if (out->kind == FC_STL_UMAP && elem[0] && elem2[0])
                typed = snprintf(vt, sizeof vt, "std::pair<const %s, %s>",
                                 elem, elem2) < (int)sizeof vt;
            else if (out->kind == FC_STL_USET && elem[0])
                typed = snprintf(vt, sizeof vt, "%s", elem) < (int)sizeof vt;
            if (!typed) return FC_OK; /* 模板实参不全：仅摘要 */
            snprintf(out->expr, sizeof out->expr, "%s", vt);
            out->expand = FC_STL_HB_WALK;
            if (n > FC_STL_WALK_MAX_NODES) {
                out->truncated = 1;
                n = FC_STL_WALK_MAX_NODES;
            }
            out->count = (int)n;
            return FC_OK;
        }
        case FC_STL_DEQUE: {
            /* P-b 余段：分段映射。规模＝起止迭代器折算（跨块按 slot
               距离换算）；走块参数（首块基址等）随手带出给 debug_ui。
               两迭代器叶子同名，走 row_find2 按 start/finish 区分。 */
            if (!elem[0] || elem_size == 0 || ptr_size == 0) return FC_OK;
            unsigned long long sc = 0, sf = 0, sl = 0, sn = 0;
            unsigned long long fcur = 0, ff = 0, fn = 0;
            {
                const fc_stl_member *r;
                if (!(r = row_find2(rows, nrows, "_M_start", "_M_cur")) ||
                    !parse_u64(r->value, &sc))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_start", "_M_first")) ||
                    !parse_u64(r->value, &sf))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_start", "_M_last")) ||
                    !parse_u64(r->value, &sl))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_start", "_M_node")) ||
                    !parse_u64(r->value, &sn))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_finish", "_M_cur")) ||
                    !parse_u64(r->value, &fcur))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_finish", "_M_first")) ||
                    !parse_u64(r->value, &ff))
                    return FC_OK;
                if (!(r = row_find2(rows, nrows, "_M_finish", "_M_node")) ||
                    !parse_u64(r->value, &fn))
                    return FC_OK;
            }
            if (sl <= sf || sc < sf || sc > sl) return FC_OK; /* 首块失配 */
            if (fcur < ff || fn < sn) return FC_OK;           /* 收尾失配 */
            unsigned long long e = (sl - sf) / elem_size;
            if (e == 0) return FC_OK;
            unsigned long long off0 = (sc - sf) / elem_size;
            unsigned long long offF = (fcur - ff) / elem_size;
            if (off0 > e || offF > e) return FC_OK;
            unsigned long long dslot = (fn - sn) / ptr_size; /* 跨块数 */
            long long size = dslot == 0 ? (long long)offF - (long long)off0
                : (long long)(e - off0) + (long long)(dslot - 1) * (long long)e
                      + (long long)offF;
            if (size < 0) return FC_OK;
            out->ok = 1;
            snprintf(out->summary, sizeof out->summary, "size=%lld", size);
            if (size == 0) { out->count = 0; return FC_OK; }
            snprintf(out->expr, sizeof out->expr, "%s", elem);
            out->expand = FC_STL_DEQ_WALK;
            out->deq_sf = sf;
            out->deq_sn = sn;
            out->deq_e = (int)e;
            out->deq_off0 = (int)off0;
            if ((unsigned long long)size > FC_STL_WALK_MAX_NODES) {
                out->truncated = 1;
                size = FC_STL_WALK_MAX_NODES;
            }
            out->count = (int)size;
            return FC_OK;
        }
        case FC_STL_PAIR:
            out->ok = 1;
            out->expand = FC_STL_CHILDREN; /* .first/.second 由 varobj 天然给出 */
            out->count = 2;
            return FC_OK;
        case FC_STL_UNIQUE_PTR:
        case FC_STL_SHARED_PTR: {
            const char *leaf = out->kind == FC_STL_UNIQUE_PTR ? "_M_head_ptr"
                                                              : "_M_ptr";
            const fc_stl_member *pr = row_find(rows, nrows, leaf);
            unsigned long long a = 0;
            if (!elem[0] || !pr || !parse_u64(pr->value, &a)) return FC_OK;
            out->ok = 1;
            if (a == 0) {
                snprintf(out->summary, sizeof out->summary, "empty");
                out->count = 0;
                return FC_OK;
            }
            snprintf(out->summary, sizeof out->summary, "0x%llx", a);
            out->expand = FC_STL_ARRAY_EXPR; /* 单元素伪数组承载所指对象 */
            out->count = 1;
            snprintf(out->expr, sizeof out->expr, "*(%s*)0x%llx", elem, a);
            return FC_OK;
        }
        default:
            return FC_OK; /* FC_STL_NONE：ok=0，调用方回落 */
    }
}

void fc_stl_rb_node_expr(unsigned long long addr, char *out, size_t cap) {
    if (out && cap)
        snprintf(out, cap, "*(std::_Rb_tree_node_base*)0x%llx", addr);
}

int fc_stl_rb_value_expr(const char *value_type, unsigned long long addr,
                         char *out, size_t cap) {
    if (!value_type || !value_type[0] || !out || !cap) return 0;
    size_t vl = strlen(value_type);
    /* 值类型以 > 收尾时补空格：libstdc++ 规范拼写 "> >"，避免 ">>" */
    const char *gap = value_type[vl - 1] == '>' ? " " : "";
    int l = snprintf(out, cap,
                     "((std::_Rb_tree_node<%s%s>*)0x%llx)->_M_value_field",
                     value_type, gap, addr);
    if (l < 0 || l >= (int)cap) { out[0] = 0; return 0; }
    return 1;
}

void fc_stl_hb_first_expr(const char *var, char *out, size_t cap) {
    /* _M_before_begin 为幽灵节点：其 _M_nxt 即首元素节点。
       var 为 varobj 名（dvNN），成员链直达叶子，不依赖行前缀。
       路径按 GCC 14.2 bits/hashtable.h：_M_before_begin 是 _Hashtable
       的直属成员（__node_base 型），单段直达，无中间包裹层。 */
    if (out && cap)
        snprintf(out, cap, "%s._M_h._M_before_begin._M_nxt", var ? var : "");
}

void fc_stl_hb_next_expr(unsigned long long addr, char *out, size_t cap) {
    if (out && cap)
        snprintf(out, cap, "((std::__detail::_Hash_node_base*)0x%llx)->_M_nxt",
                 addr);
}

int fc_stl_hb_value_expr(const char *value_type, unsigned long long addr,
                         char *out, size_t cap) {
    if (!value_type || !value_type[0] || !out || !cap) return 0;
    /* 节点模板后随 ", false>"、铸造后随 ')'，均无 ">>" 合并问题，
       不需要 rb_value_expr 的 > 补格 */
    int l = snprintf(out, cap,
                     "((%s*)&((std::__detail::_Hash_node<%s, false>*)"
                     "0x%llx)->_M_storage)",
                     value_type, value_type, addr);
    if (l < 0 || l >= (int)cap) { out[0] = 0; return 0; }
    return 1;
}

void fc_stl_deq_slot_expr(unsigned long long slot0, int k, char *out,
                          size_t cap) {
    /* 解引用取槽位内的块基址；char** 指针步进绕开硬编码指针宽度 */
    if (out && cap)
        snprintf(out, cap, "*((char**)0x%llx + %d)", slot0, k);
}

int fc_stl_deq_value_expr(const char *elem_type, unsigned long long addr,
                          char *out, size_t cap) {
    if (!elem_type || !elem_type[0] || !out || !cap) return 0;
    int l = snprintf(out, cap, "*(%s*)0x%llx", elem_type, addr);
    if (l < 0 || l >= (int)cap) { out[0] = 0; return 0; }
    return 1;
}
