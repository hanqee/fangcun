/* 0103（0005 §十）：GDB/MI2 文本解析层——纯函数、无进程、无 malloc。
   见 mi_parse.h 的约定说明。 */
#include "mi_parse.h"
#include <string.h>
#include <ctype.h>

typedef struct {
    const char *s;
    size_t n;
    size_t i;
    fc_mi_record *rec;
    fc_result fail;
} mi_p;

/* 新建节点挂到 parent 子链末尾；parent<0 表示根。越限置 fail 返回 -1。 */
static int mi_node(mi_p *p, int parent, const char *key, size_t klen,
                   unsigned char kind) {
    if (p->rec->node_count >= FC_MI_MAX_NODES) {
        p->fail = FC_TOO_LARGE;
        return -1;
    }
    int idx = p->rec->node_count++;
    fc_mi_node *nd = &p->rec->nodes[idx];
    nd->kind = kind;
    nd->str_off = -1;
    nd->str_len = 0;
    nd->child = -1;
    nd->next = -1;
    nd->key[0] = '\0';
    if (key && klen) {
        if (klen >= FC_MI_MAX_KEY) {
            p->fail = FC_TOO_LARGE;
            return -1;
        }
        memcpy(nd->key, key, klen);
        nd->key[klen] = '\0';
    }
    if (parent >= 0) {
        fc_mi_node *par = &p->rec->nodes[parent];
        if (par->child < 0) {
            par->child = idx;
        } else {
            int t = par->child;
            while (p->rec->nodes[t].next >= 0) t = p->rec->nodes[t].next;
            p->rec->nodes[t].next = idx;
        }
    }
    return idx;
}

/* 预留池空间：一次性按最坏情况预留，杜绝中途部分写入。 */
static int mi_pool_reserve(mi_p *p, size_t need, int *off) {
    if (p->rec->pool_used + (int)need > FC_MI_POOL_CAP) {
        p->fail = FC_TOO_LARGE;
        return -1;
    }
    *off = p->rec->pool_used;
    return 0;
}

/* 解析 C 引号串（含转义解码），结果写入节点字符串域。 */
static int mi_qstring(mi_p *p, fc_mi_node *nd) {
    if (p->i >= p->n || p->s[p->i] != '"') {
        p->fail = FC_INVALID;
        return -1;
    }
    p->i++;
    size_t rem = p->n - p->i;
    int off;
    if (mi_pool_reserve(p, rem, &off) < 0) return -1;
    char *dst = p->rec->pool + off;
    size_t used = 0;
    while (p->i < p->n) {
        unsigned char c = (unsigned char)p->s[p->i++];
        if (c == '"') {
            nd->str_off = off;
            nd->str_len = (int)used;
            p->rec->pool_used = off + (int)used;
            return 0;
        }
        if (c == '\\' && p->i < p->n) {
            unsigned char e = (unsigned char)p->s[p->i++];
            char o;
            switch (e) {
                case 'n': o = '\n'; break;
                case 'r': o = '\r'; break;
                case 't': o = '\t'; break;
                case 'b': o = '\b'; break;
                case 'f': o = '\f'; break;
                case 'v': o = '\v'; break;
                case 'a': o = '\a'; break;
                case '0': o = '\0'; break;
                case '"': o = '"'; break;
                case '\\': o = '\\'; break;
                case '\'': o = '\''; break;
                case '/': o = '/'; break;
                case 'x': {
                    int dig = 0, v = 0;
                    while (dig < 2 && p->i < p->n &&
                           isxdigit((unsigned char)p->s[p->i])) {
                        unsigned char h = (unsigned char)p->s[p->i++];
                        v = v * 16 + (h <= '9' ? h - '0' : ((h | 32) - 'a' + 10));
                        dig++;
                    }
                    if (!dig) { p->fail = FC_INVALID; return -1; }
                    o = (char)v;
                    break;
                }
                default:
                    if (e >= '1' && e <= '7') {
                        int v = e - '0', dig = 1;
                        while (dig < 3 && p->i < p->n &&
                               p->s[p->i] >= '0' && p->s[p->i] <= '7') {
                            v = v * 8 + (p->s[p->i++] - '0');
                            dig++;
                        }
                        o = (char)v;
                    } else {
                        o = (char)e;
                    }
            }
            dst[used++] = o;
            continue;
        }
        dst[used++] = (char)c;
    }
    p->fail = FC_INVALID; /* 引号未闭合 */
    return -1;
}

/* 裸标量值（count=3 之类），按字符串入池。 */
static void mi_scalar(mi_p *p, fc_mi_node *nd) {
    size_t a = p->i;
    while (p->i < p->n) {
        char c = p->s[p->i];
        if (c == ',' || c == '}' || c == ']' || c == '"' || c == '{' || c == '[')
            break;
        p->i++;
    }
    size_t len = p->i - a;
    if (!len) {
        p->fail = FC_INVALID;
        return;
    }
    int off;
    if (mi_pool_reserve(p, len, &off) < 0) return;
    memcpy(p->rec->pool + off, p->s + a, len);
    p->rec->pool_used = off + (int)len;
    nd->kind = FC_MI_V_STRING;
    nd->str_off = off;
    nd->str_len = (int)len;
}

static void mi_fields(mi_p *p, int parent, char term);
static void mi_elements(mi_p *p, int parent);

static void mi_value(mi_p *p, int node) {
    fc_mi_node *nd = &p->rec->nodes[node];
    if (p->i >= p->n) {
        p->fail = FC_INVALID;
        return;
    }
    char c = p->s[p->i];
    if (c == '{') {
        p->i++;
        nd->kind = FC_MI_V_TUPLE;
        mi_fields(p, node, '}');
        if (!p->fail) {
            if (p->i < p->n && p->s[p->i] == '}') p->i++;
            else p->fail = FC_INVALID;
        }
    } else if (c == '[') {
        p->i++;
        nd->kind = FC_MI_V_LIST;
        mi_elements(p, node);
        if (!p->fail) {
            if (p->i < p->n && p->s[p->i] == ']') p->i++;
            else p->fail = FC_INVALID;
        }
    } else if (c == '"') {
        nd->kind = FC_MI_V_STRING;
        mi_qstring(p, nd);
    } else {
        mi_scalar(p, nd);
    }
}

/* key=value 字段组，直到 term（'\0' 表示行尾即停）。 */
static void mi_fields(mi_p *p, int parent, char term) {
    for (;;) {
        if (p->fail) return;
        if (p->i >= p->n || p->s[p->i] == term) return;
        size_t a = p->i;
        while (p->i < p->n) {
            char c = p->s[p->i];
            if (c == '=' || c == ',' || c == '}' || c == ']') break;
            p->i++;
        }
        size_t klen = p->i - a;
        if (!klen || p->i >= p->n || p->s[p->i] != '=') {
            p->fail = FC_INVALID;
            return;
        }
        p->i++; /* '=' */
        int nd = mi_node(p, parent, p->s + a, klen, FC_MI_V_STRING);
        if (nd < 0) return;
        if (p->i < p->n && (p->s[p->i] == ',' || p->s[p->i] == term)) {
            /* 空值：保留 str_off=-1（fc_mi_text 得空串） */
        } else {
            mi_value(p, nd);
        }
        if (p->fail) return;
        if (p->i < p->n && p->s[p->i] == ',') {
            p->i++;
            if (p->i >= p->n || p->s[p->i] == term) {
                p->fail = FC_INVALID;
                return;
            }
            continue;
        }
        return;
    }
}

/* 列表元素组：元素可带 "name=" 前缀（如 [frame={…}]），直到 ']' 或行尾。 */
static void mi_elements(mi_p *p, int parent) {
    for (;;) {
        if (p->fail) return;
        if (p->i >= p->n || p->s[p->i] == ']') return;
        size_t a = p->i;
        int haskey = 0;
        while (p->i < p->n) {
            char c = p->s[p->i];
            if (c == '=') { haskey = 1; break; }
            if (c == ',' || c == ']' || c == '{' || c == '[' || c == '"') break;
            p->i++;
        }
        size_t klen = haskey ? p->i - a : 0;
        if (haskey) p->i++; /* '=' */
        else p->i = a;      /* 无键：从元素起点解值 */
        int nd = mi_node(p, parent, p->s + a, klen, FC_MI_V_STRING);
        if (nd < 0) return;
        mi_value(p, nd);
        if (p->fail) return;
        if (p->i < p->n && p->s[p->i] == ',') {
            p->i++;
            if (p->i >= p->n || p->s[p->i] == ']') {
                p->fail = FC_INVALID;
                return;
            }
            continue;
        }
        return;
    }
}

fc_result fc_mi_parse_record(const char *line, size_t len, fc_mi_record *out) {
    if (!line || !out) return FC_INVALID;
    if (len > FC_MI_MAX_LINE) return FC_TOO_LARGE;
    while (len && line[len - 1] == '\r') len--;
    if (!len) return FC_INVALID;

    fc_mi_record tmp;
    memset(&tmp, 0, sizeof tmp);
    tmp.token = -1;
    tmp.root = -1;

    mi_p p;
    p.s = line;
    p.n = len;
    p.i = 0;
    p.rec = &tmp;
    p.fail = FC_OK;

    size_t d0 = p.i;
    long tok = 0;
    while (p.i < p.n && isdigit((unsigned char)p.s[p.i])) {
        tok = tok * 10 + (p.s[p.i] - '0');
        p.i++;
        if (tok > 1000000000L) return FC_TOO_LARGE;
    }
    if (p.i > d0) tmp.token = (int)tok;
    if (p.i >= p.n) return FC_INVALID;

    char cls = p.s[p.i++];
    int root = mi_node(&p, -1, NULL, 0, FC_MI_V_TUPLE);
    if (root < 0) return p.fail;
    tmp.root = root;

    if (cls == '^') {
        static const char *const kw[3] = {"done", "error", "running"};
        int hit = -1;
        for (int k = 0; k < 3; k++) {
            size_t wl = strlen(kw[k]);
            if (p.i + wl <= p.n && memcmp(p.s + p.i, kw[k], wl) == 0 &&
                (p.i + wl == p.n || p.s[p.i + wl] == ',')) {
                hit = k;
                p.i += wl;
                break;
            }
        }
        if (hit < 0) return FC_INVALID;
        tmp.cls = FC_MI_RESULT;
        tmp.res = (unsigned char)hit;
    } else if (cls == '*' || cls == '+' || cls == '=') {
        tmp.cls = cls == '*' ? FC_MI_EXEC
              : cls == '+' ? FC_MI_STATUS : FC_MI_NOTIFY;
        size_t a = p.i;
        while (p.i < p.n && p.s[p.i] != ',') p.i++;
        size_t elen = p.i - a;
        if (!elen) return FC_INVALID;
        if (elen >= FC_MI_MAX_KEY) return FC_TOO_LARGE;
        for (size_t k = 0; k < elen; k++) {
            unsigned char c = (unsigned char)p.s[a + k];
            if (!isalnum(c) && c != '-' && c != '_') return FC_INVALID;
        }
        memcpy(tmp.nodes[root].key, p.s + a, elen);
        tmp.nodes[root].key[elen] = '\0';
    } else if (cls == '~' || cls == '@') {
        tmp.cls = cls == '~' ? FC_MI_CONSOLE : FC_MI_TARGET;
        tmp.nodes[root].kind = FC_MI_V_STRING;
        mi_qstring(&p, &tmp.nodes[root]);
        if (p.fail) return p.fail;
        if (p.i != p.n) return FC_INVALID;
        *out = tmp;
        return FC_OK;
    } else {
        return FC_INVALID;
    }

    if (p.i < p.n) {
        if (p.s[p.i] != ',') return FC_INVALID;
        p.i++;
        if (p.i >= p.n) return FC_INVALID; /* 尾随逗号：字段表不得为空 */
        mi_fields(&p, root, '\0');
        if (p.fail) return p.fail;
        if (p.i != p.n) return FC_INVALID;
    }
    *out = tmp;
    return FC_OK;
}

static void mi_prompt_unit(fc_mi_record *out) {
    memset(out, 0, sizeof *out);
    out->cls = FC_MI_PROMPT;
    out->token = -1;
    out->root = -1;
}

fc_mi_frame fc_mi_frame_next(const char *buf, size_t len, size_t *consumed,
                             fc_mi_record *out) {
    if (!buf || !consumed || !out) return FC_MI_NEED_MORE;
    *consumed = 0;
    size_t pos = 0;
    while (pos < len) {
        const char *nl = (const char *)memchr(buf + pos, '\n', len - pos);
        if (!nl) {
            size_t rest = len - pos;
            if (rest > FC_MI_MAX_LINE) return FC_MI_OVERFLOW;
            /* 无换行的行尾若恰是 "(gdb)"（可带尾随空白），立即可判定 */
            size_t t = rest;
            while (t && (buf[pos + t - 1] == ' ' || buf[pos + t - 1] == '\t' ||
                         buf[pos + t - 1] == '\r'))
                t--;
            if (t == 5 && memcmp(buf + pos, "(gdb)", 5) == 0) {
                mi_prompt_unit(out);
                *consumed = len; /* 提示与其后尾随空白一并吃进 */
                return FC_MI_HAVE;
            }
            *consumed = pos; /* 已确认可丢弃的空行/噪声前缀 */
            return FC_MI_NEED_MORE;
        }
        size_t line_end = (size_t)(nl - buf);
        size_t a = pos, b = line_end;
        while (b > a && (buf[b - 1] == '\r' || buf[b - 1] == ' ' ||
                         buf[b - 1] == '\t'))
            b--;
        while (a < b && (buf[a] == ' ' || buf[a] == '\t')) a++;
        if (a == b) { /* 空行 */
            pos = line_end + 1;
            *consumed = pos;
            continue;
        }
        if (b - a >= 5 && memcmp(buf + a, "(gdb)", 5) == 0) {
            size_t c = a + 5;
            while (c < b && (buf[c] == ' ' || buf[c] == '\t')) c++;
            if (c == b) {
                mi_prompt_unit(out);
                *consumed = line_end + 1;
                return FC_MI_HAVE;
            }
            if (fc_mi_parse_record(buf + c, b - c, out) == FC_OK) {
                *consumed = line_end + 1;
                return FC_MI_HAVE;
            }
            pos = line_end + 1;
            *consumed = pos;
            continue;
        }
        if (fc_mi_parse_record(buf + a, b - a, out) == FC_OK) {
            *consumed = line_end + 1;
            return FC_MI_HAVE;
        }
        pos = line_end + 1;
        *consumed = pos; /* 非 MI 噪声行：丢弃不卡会话 */
    }
    *consumed = pos;
    return FC_MI_NEED_MORE;
}

const fc_mi_node *fc_mi_find(const fc_mi_record *r, const fc_mi_node *parent,
                             const char *key) {
    if (!r || !parent || !key) return NULL;
    for (int i = parent->child; i >= 0 && i < r->node_count;
         i = r->nodes[i].next) {
        if (strcmp(r->nodes[i].key, key) == 0) return &r->nodes[i];
    }
    return NULL;
}

const fc_mi_node *fc_mi_first_child(const fc_mi_record *r,
                                    const fc_mi_node *parent) {
    if (!r || !parent || parent->child < 0 || parent->child >= r->node_count)
        return NULL;
    return &r->nodes[parent->child];
}

const fc_mi_node *fc_mi_next_sibling(const fc_mi_record *r,
                                     const fc_mi_node *cur) {
    if (!r || !cur || cur->next < 0 || cur->next >= r->node_count) return NULL;
    return &r->nodes[cur->next];
}

void fc_mi_text(const fc_mi_record *r, const fc_mi_node *n, char *dst,
                size_t cap) {
    if (!dst || !cap) return;
    dst[0] = '\0';
    if (!r || !n || n->str_off < 0 || n->str_len <= 0) return;
    size_t l = (size_t)n->str_len;
    if (l > cap - 1) l = cap - 1;
    memcpy(dst, r->pool + n->str_off, l);
    dst[l] = '\0';
}

int fc_mi_number(const fc_mi_record *r, const fc_mi_node *n, int fallback) {
    if (!r || !n || n->str_off < 0 || n->str_len <= 0) return fallback;
    char t[32];
    size_t l = (size_t)n->str_len;
    if (l >= sizeof t) return fallback;
    memcpy(t, r->pool + n->str_off, l);
    t[l] = '\0';
    if (!isdigit((unsigned char)t[0]) && t[0] != '-') return fallback;
    size_t k = t[0] == '-' ? 1 : 0;
    if (t[k] == '\0') return fallback;
    long v = 0;
    for (; t[k]; k++) {
        if (!isdigit((unsigned char)t[k])) return fallback;
        v = v * 10 + (t[k] - '0');
        if (v > 2000000000L || v < -2000000000L) return fallback;
    }
    return (int)(t[0] == '-' ? -v : v);
}
