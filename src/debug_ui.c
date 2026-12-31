/* 0103 第三批（0005 §十 R4 UI 层）：变量／调用栈／断点标记的驱动端。
   会话仅由本文件的 worker 线程 pump（fc_proc_write 在 Windows 可能阻塞，
   UI 线程禁止触泵）；UI 只读 view 快照、写请求信箱。展开机把
   debugger 的 varobj 命令与 stl_render 的渲染结果串成树，MI 文本不外露。 */
#include "debug_ui.h"
#include "i18n.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>

enum { TK_EXEC_RUN = 1, TK_EXEC_CONT, TK_EXEC_NEXT, TK_EXEC_STEP };

enum {
    TASK_NONE = 0,
    TASK_BK_ADD,     /* file:line 下断点（会话层自登记 pending） */
    TASK_BK_DEL,     /* 删除会话中的 file:line 断点 */
    TASK_EXEC,       /* 运行／继续／步过／步入（arg=TK_EXEC_*），入队即完 */
    TASK_FRAME,      /* 切换帧并按新帧重建根节点 */
    TASK_STOPSYNC,   /* 停止后自动链：栈→局部→建根＋排队容器 */
    TASK_EXPAND      /* 展开 node key（容器走渲染链，普通走 raw 子级） */
};

/* 展开机阶段。-1＝本节点展开失败（保留原值不再自动重试）。 */
enum {
    XS_NONE = 0,      /* 尚未 -var-create */
    XS_WAIT_CREATE,   /* 等根 varobj 行出现 */
    XS_BFS_ISSUE,     /* 补发下一层 children */
    XS_BFS_WAIT,
    XS_SIZE_ISSUE,    /* vector/deque：sizeof(元素)；deque 二遍取指针宽 */
    XS_SIZE_WAIT,
    XS_RAW_WAIT,      /* 非容器／CHILDREN 形态：等 dv 的直接子级 */
    XS_ARR_ISSUE,     /* 渲染出伪数组：children(va) */
    XS_ARR_WAIT,
    XS_DONE = 9,
    XS_RB_STAGED = 10,/* 红黑树：摘要已出，等用户点开才走树 */
    XS_RB_INIT_W,     /* 等 &_M_header 求值回执 */
    XS_RB_WALK,       /* 后继算法决策／补发导航命令 */
    XS_RB_WAIT,       /* 等上一条导航命令回执 */
    XS_HB_STAGED = 14,/* 哈希单链：摘要已出，等用户点开才走链 */
    XS_HB_INIT_W,     /* 等首节点 _M_nxt 求值回执 */
    XS_HB_WALK,       /* 挂 [i]／发后继 _M_nxt 求值 */
    XS_HB_WAIT,       /* 等后继求值回执 */
    XS_DEQ_STAGED,    /* 分段映射：摘要已出，等用户点开才走块 */
    XS_DEQ_WALK,      /* 算地址挂 [i]；跨块发 slot 求值 */
    XS_DEQ_WAIT       /* 等 slot 求值回执 */
};

/* 0115 切②：任务队列一拍放得下预置波（BK_PRE＝64）再留少量余量给
   在途 UI 请求，READY 批量下推不再溢出静默丢。 */
#define TASKQ 80
#define BK_PRE 64
#define DEADLINE_TICKS 300      /* 约 6s：单任务超时即弃，回落原值 */
#define RB_DEADLINE_MULT 3      /* 走树（红黑树/哈希/分段）命令多，放宽到 3× */
#define BFS_MAX_CMDS 12          /* 每容器补发 children 上限 */
#define EAGER_CAP 24             /* 每次停止自动渲染的容器数上限 */

typedef struct {
    int kind;
    char file[FC_DBG_FILE_CAP];
    int line;
    int key;
    unsigned long wait;   /* 发送时记录的 cmd_done，超过即回执已到 */
    int ticks;
    int stage;            /* TASK_STOPSYNC：0 发栈，1 发局部，2 等局部 */
} dbg_task;

/* 与 pool 平行的内部字段（不发布给 UI）。 */
typedef struct {
    char expr[FC_DBG_CMD_CAP]; /* 建树用的求值表达式（局部名/成员路径/
                                  值字段 cast，长度可到命令上限） */
    char var[FC_DBG_VARO_NAME];  /* 根 varobj 名 "dv<key>"；未建为空 */
    char van[FC_DBG_VARO_NAME];  /* 伪数组 varobj 名 "va<key>" */
    char rbnm[FC_DBG_VARO_NAME]; /* 红黑树当前导航节点 varobj 名 */
    fc_stl_view view;
    int view_valid;
    int stage;
    int cmdn;             /* 本节点已发的 children 命令数（BFS 预算） */
    int bfs_at;           /* varos 扫描游标 */
    unsigned long long elem_size;
    unsigned long long ptr_size;
    unsigned long long rbH;    /* 红黑树 header 节点地址 */
    unsigned long long rbcur;  /* 红黑树当前节点地址 */
    unsigned long long rbneed; /* ASCEND 相：上溯起点（已发出的节点） */
    int rbn;               /* 红黑树已发导航命令数 */
    int rbcnt;             /* 红黑树已挂 [i] 节点数 */
    unsigned long long hbcur;  /* 哈希单链当前节点地址 */
    int hbcnt;             /* 哈希已挂 [i] 节点数 */
    int hbn;               /* 哈希已发求值命令数 */
    unsigned long long dq_base; /* deque：已知块（kcur）的基址 */
    int dq_i;              /* deque：下一个待挂元素序号 */
    int dq_kcur;           /* deque：已取到基址的块号（0 走 sf） */
    int dq_kwant;          /* deque：在途 slot 求值的块号 */
    int dqn;               /* deque：已发 slot 求值命令数 */
    unsigned loaded : 1;    /* 子级已挂 */
    unsigned listed_root : 1; /* dv 直接子级已列出 */
    unsigned user_open : 1;
    unsigned walk : 1;      /* 本节点走链（红黑树/哈希/分段，时限放宽） */
    unsigned rbmode : 1;    /* 0＝ENTER（可下潜/挂值），1＝ASCEND（找后继） */
    unsigned ptr_pass : 1;  /* sizeof 两遍：deque 第二遍取指针宽 */
} db_priv;

static pthread_mutex_t dbglk = PTHREAD_MUTEX_INITIALIZER;
static fc_debug_session sess;
static int th_alive, stop_req, term_sent;

static dbg_task taskq[TASKQ];
static int tqh, tqn;
static dbg_task cur;
static int cur_active;

static fc_dbgui_node pool[FC_DBGUI_MAX_NODES];
static db_priv priv[FC_DBGUI_MAX_NODES];
static int pool_count, pool_seq;
static int eagerq[FC_DBGUI_MAX_NODES];
static int eqh, eqn;

static struct {
    char ws[FC_PATH_CAP];        /* 0115 切②：登记时所属工作区；空＝未归属（跨工作区可见） */
    char file[FC_DBG_FILE_CAP];
    int line;
} pre[BK_PRE];
static int pre_count;
static char sess_ws[FC_PATH_CAP]; /* 0115 切②：当前会话归属工作区（dbgui_start 记录） */

static int pub_sel_frame;
static fc_dbgui_view pub;      /* worker 每拍重建，UI 加锁读 */
static int tree_gen;           /* 根重建后翻 id，树表展开态不残留 */
static float split_ratio = 0.5f;

/* ---------- 小工具 ---------- */

static const char *path_base(const char *p) {
    const char *s = p, *s2;
    for (s2 = p; *s2; s2++)
        if (*s2 == '/' || *s2 == '\\') s = s2 + 1;
    return s;
}

/* 断点行归属判定：全路径相等或基名相等（gdb 回执常缺目录段）。 */
static int file_matches(const char *a, const char *b) {
    if (!a[0] || !b[0]) return 0;
    if (!strcmp(a, b)) return 1;
    const char *ba = path_base(a), *bb = path_base(b);
    return ba[0] && bb[0] && !strcmp(ba, bb);
}

/* 0115 切②：预置断点的工作区过滤。未归属条目（登记时无工作区打开，
   如散文件）保持跨工作区可见沿用旧语义；有归属的仅对同工作区可见，
   否则切到另一工作区后同名 main.c 会互相串显并随新会话下发。 */
static int ws_visible(const char *ws, const char *cur) {
    if (!ws || !ws[0]) return 1;
    if (!cur) cur = "";
    return !strcmp(ws, cur);
}

/* pool 内按 key 找下标。 */
static int pool_find(int key) {
    for (int i = 0; i < pool_count; i++)
        if (pool[i].key == key) return i;
    return -1;
}

static void pool_link(int parent, int child) {
    pool[child].parent = parent;
    pool[child].next = -1;
    if (parent >= 0) {
        if (pool[parent].first < 0) pool[parent].first = child;
        else pool[pool[parent].last].next = child;
        pool[parent].last = child;
    }
}

/* 追加一个节点；池满返回 -1。 */
static int pool_add(int parent, const char *label, const char *type,
                    const char *value, int expandable) {
    if (pool_count >= FC_DBGUI_MAX_NODES) return -1;
    fc_dbgui_node *n = &pool[pool_count];
    db_priv *pp = &priv[pool_count];
    memset(n, 0, sizeof *n);
    memset(pp, 0, sizeof *pp);
    snprintf(n->label, sizeof n->label, "%s", label);
    snprintf(n->type, sizeof n->type, "%s", type ? type : "");
    snprintf(n->value, sizeof n->value, "%s", value ? value : "");
    n->key = ++pool_seq;
    n->parent = parent;
    n->first = n->next = n->last = -1;
    n->expandable = (unsigned)expandable;
    pool_link(parent, pool_count);
    return pool_count++;
}

static const fc_debug_varobj *varo_find(const char *name) {
    for (int i = 0; i < sess.st.varo_count; i++)
        if (!strcmp(sess.st.varos[i].name, name)) return &sess.st.varos[i];
    return NULL;
}

/* prefix 后的直接子级：成员为 ".name"，数组元素为 ".[i]"；孙代以下剔除。 */
static int varo_immediate_children(const char *prefix,
                                   const fc_debug_varobj **out, int cap) {
    size_t pl = strlen(prefix);
    int n = 0;
    for (int i = 0; i < sess.st.varo_count && n < cap; i++) {
        const fc_debug_varobj *r = &sess.st.varos[i];
        if (strncmp(r->name, prefix, pl) || r->name[pl] != '.') continue;
        const char *rest = r->name + pl + 1;
        if (rest[0] == '[') { /* "[i]"：右括号后不得再有内容 */
            const char *e = strchr(rest, ']');
            if (!e || e[1]) continue;
        } else if (strpbrk(rest, ".[")) {
            continue;
        }
        out[n++] = r;
    }
    return n;
}

/* 某根 varobj 下的全部后代行（渲染层按末段查叶子，点分前缀过滤即可）。 */
static int varo_descendant_rows(const char *prefix, fc_stl_member *rows,
                                int cap) {
    size_t pl = strlen(prefix);
    int n = 0;
    for (int i = 0; i < sess.st.varo_count && n < cap; i++) {
        const fc_debug_varobj *r = &sess.st.varos[i];
        if (strncmp(r->name, prefix, pl) || r->name[pl] != '.') continue;
        snprintf(rows[n].name, sizeof rows[n].name, "%s", r->name);
        snprintf(rows[n].value, sizeof rows[n].value, "%s", r->value);
        n++;
    }
    return n;
}

/* 容器类别对应的必需叶子（stl_render 的布局成员名）。min＝该尾段
   需出现的最少行数：deque 的 start/finish 叶子同名，各一份才能算齐。 */
typedef struct {
    const char *leaf;
    int min;
} db_leaf_req;

static const db_leaf_req *needed_leaves(fc_stl_kind kind) {
    static const db_leaf_req vec[] = {{"_M_start", 1}, {"_M_finish", 1}, {NULL, 0}};
    static const db_leaf_req str[] = {{"_M_p", 1}, {"_M_string_length", 1}, {NULL, 0}};
    static const db_leaf_req cnt[] = {{"_M_node_count", 1}, {NULL, 0}};
    static const db_leaf_req hsh[] = {{"_M_element_count", 1}, {NULL, 0}};
    static const db_leaf_req deq[] = {{"_M_cur", 2}, {"_M_node", 2}, {NULL, 0}};
    static const db_leaf_req uptr[] = {{"_M_head_ptr", 1}, {NULL, 0}};
    static const db_leaf_req sptr[] = {{"_M_ptr", 1}, {NULL, 0}};
    switch (kind) {
        case FC_STL_VECTOR: return vec;
        case FC_STL_STRING: return str;
        case FC_STL_MAP:
        case FC_STL_SET: return cnt;
        case FC_STL_UMAP:
        case FC_STL_USET: return hsh;
        case FC_STL_DEQUE: return deq;
        case FC_STL_UNIQUE_PTR: return uptr;
        case FC_STL_SHARED_PTR: return sptr;
        default: return NULL;
    }
}

static int leaves_present(const char *var, fc_stl_kind kind) {
    const db_leaf_req *leaves = needed_leaves(kind);
    if (!leaves) return 1; /* pair：无必需叶子，raw 子级即 first/second */
    size_t vl = strlen(var);
    for (int i = 0; leaves[i].leaf; i++) {
        size_t fl = strlen(leaves[i].leaf);
        int found = 0;
        for (int k = 0; k < sess.st.varo_count && found < leaves[i].min; k++) {
            const char *nm = sess.st.varos[k].name;
            size_t nl = strlen(nm);
            if (strncmp(nm, var, vl) || nm[vl] != '.' ||
                nl < vl + fl + 1)
                continue;
            /* 直接子级（var.leaf）或任意深后代（尾段 .leaf）都算；
               nm[vl]=='.' 已排除 "dv1" 误吃 "dv12…" 行的跨界计数 */
            if ((nl == vl + fl + 1 && !strcmp(nm + vl + 1, leaves[i].leaf)) ||
                (nl > vl + fl + 1 && nm[nl - fl - 1] == '.' &&
                 !strcmp(nm + (nl - fl), leaves[i].leaf)))
                found++;
        }
        if (found < leaves[i].min) return 0;
    }
    return 1;
}

/* 无锁版本要求：以下函数只在 worker 线程（持 dbglk）调用。 */

/* 停止/换帧后重建根层；按旧根名保留开合态。 */
static void rebuild_roots(void) {
    char keep[FC_DBGUI_MAX_NODES][FC_DBG_VARO_NAME];
    int nk = 0;
    for (int i = 0; i < pool_count && nk < FC_DBGUI_MAX_NODES; i++)
        if (priv[i].user_open && pool[i].parent < 0)
            snprintf(keep[nk++], sizeof keep[0], "%s", priv[i].expr);

    pool_count = 0;
    eqh = eqn = 0;
    int budget = EAGER_CAP;
    for (int i = 0; i < sess.st.var_count; i++) {
        const fc_debug_var *v = &sess.st.vars[i];
        char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];
        fc_stl_kind kind = fc_stl_classify(v->type, e1, sizeof e1, e2,
                                           sizeof e2);
        int expandable = kind != FC_STL_NONE ||
                         !strcmp(v->value, "{...}");
        int idx = pool_add(-1, v->name, v->type, v->value, expandable);
        if (idx < 0) break;
        snprintf(priv[idx].expr, sizeof priv[idx].expr, "%s", v->name);
        for (int k = 0; k < nk; k++)
            if (!strcmp(keep[k], priv[idx].expr)) priv[idx].user_open = 1;
        if (kind != FC_STL_NONE && budget > 0 && eqn < FC_DBGUI_MAX_NODES) {
            eagerq[eqn++] = pool[idx].key;
            budget--;
        }
    }
    tree_gen ^= 1;
}

/* 挂某 varobj 根的直接子级为节点（raw 视图；元素行同样适用）。 */
static void attach_children(int parent, const char *varprefix) {
    const fc_debug_varobj *rows[64];
    int n = varo_immediate_children(varprefix, rows, 64);
    for (int i = 0; i < n; i++) {
        const fc_debug_varobj *r = rows[i];
        const char *label = r->name + strlen(varprefix) + 1; /* 首点已切 */
        char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];
        int kind = fc_stl_classify(r->type, e1, sizeof e1, e2, sizeof e2);
        int idx = pool_add(parent, label, r->type, r->value,
                           kind != FC_STL_NONE || r->numchild > 0 ||
                           !strcmp(r->value, "{...}"));
        if (idx < 0) return; /* 池满：截断即止 */
        snprintf(priv[idx].expr, sizeof priv[idx].expr, "%s", r->name);
    }
    if (n > 0) pool[parent].expandable = 1;
}

/* ---------- 任务机 ---------- */

static int task_push(dbg_task t) {
    if (tqn >= TASKQ) return FC_CONFLICT;
    int tail = (tqh + tqn) % TASKQ;
    taskq[tail] = t;
    tqn++;
    return FC_OK;
}

static unsigned long snap_done(void) { return sess.st.cmd_done; }

static void expand_begin(int idx) {
    db_priv *pp = &priv[idx];
    cur.key = pool[idx].key;
    if (pp->stage == XS_NONE) {
        char name[FC_DBG_VARO_NAME];
        snprintf(name, sizeof name, "dv%d", pool[idx].key);
        unsigned long w = snap_done();
        fc_result r = fc_debug_var_create(&sess, name, pp->expr);
        if (r == FC_OK) {
            snprintf(pp->var, sizeof pp->var, "%s", name);
            cur.wait = w;
            pp->stage = XS_WAIT_CREATE;
        } else if (r != FC_CONFLICT) {
            pp->stage = -1; /* 真拒绝（非法名/池满）：不重试 */
        }
        /* FC_CONFLICT：会话命令队积压，下一拍再发 */
    }
}

/* ---------- 红黑树中序（P-b：map/set） ---------- */

/* 导航节点平名：nb<poolkey>_<地址十六进制>。地址嵌进名字，测试桩与
   真 gdb 都只需按名回显；<96 字符上限，避免路径链深名超限。 */
static void rb_name(int key, unsigned long long addr, char *out, size_t cap) {
    snprintf(out, cap, "nb%d_%llx", key, addr);
}

/* 读导航节点某字段行的无符号值（地址/0）；行缺失或不可解析返回 0。 */
static int rb_row_u64(const char *nm, const char *leaf,
                      unsigned long long *out) {
    char full[FC_DBG_VARO_NAME];
    if (snprintf(full, sizeof full, "%s.%s", nm, leaf) >= (int)sizeof full)
        return 0;
    const fc_debug_varobj *r = varo_find(full);
    if (!r) return 0;
    char *e;
    unsigned long long u = strtoull(r->value, &e, 0);
    if (e == r->value) return 0;
    *out = u;
    return 1;
}

/* 收尾（三条走链共用）：已挂节点保留，未挂到的不补。 */
static void walk_finish(int idx) {
    db_priv *pp = &priv[idx];
    pp->loaded = 1;
    pp->stage = XS_DONE;
}

/* ---------- 哈希单链（P-b 余段：unordered 家族） ---------- */

static void hb_begin(int idx) {
    db_priv *pp = &priv[idx];
    char q[FC_DBG_CMD_CAP];
    fc_stl_hb_first_expr(pp->var, q, sizeof q);
    unsigned long w = snap_done();
    if (fc_debug_eval(&sess, q) == FC_OK) {
        cur.wait = w;
        pp->walk = 1;
        pp->stage = XS_HB_INIT_W;
    } else
        pp->stage = -1;
}

/* 一拍一命令：挂完当前节点再发后继 _M_nxt 求值；不预取整链。
   链断（0／超预算／表达式超限）即停，保留已挂节点与摘要。 */
static void hb_walk_step(int idx) {
    db_priv *pp = &priv[idx];
    for (int guard = 0; guard < FC_STL_WALK_MAX_NODES * 2 + 16; guard++) {
        if (pp->hbcnt >= pp->view.count || !pp->hbcur) {
            walk_finish(idx);
            return;
        }
        char exp[FC_DBG_CMD_CAP];
        char lab[16];
        if (!fc_stl_hb_value_expr(pp->view.expr, pp->hbcur, exp, sizeof exp))
            { walk_finish(idx); return; }
        snprintf(lab, sizeof lab, "[%d]", pp->hbcnt);
        int c = pool_add(idx, lab, pp->view.expr, "{...}", 1);
        if (c < 0) { walk_finish(idx); return; }
        snprintf(priv[c].expr, sizeof priv[c].expr, "%s", exp);
        pp->hbcnt++;
        if (pp->hbcnt >= pp->view.count ||
            pp->hbn >= pp->view.count * 2 + 12) {
            walk_finish(idx);
            return;
        }
        char q[FC_DBG_CMD_CAP];
        fc_stl_hb_next_expr(pp->hbcur, q, sizeof q);
        unsigned long w = snap_done();
        if (fc_debug_eval(&sess, q) == FC_OK) {
            pp->hbn++;
            cur.wait = w;
            pp->stage = XS_HB_WAIT;
        } else
            pp->stage = -1;
        return;
    }
    walk_finish(idx); /* 防链异常死循环 */
}

/* ---------- deque 分段映射（P-b 余段） ---------- */

/* 一拍一命令：块内元素地址可算直接挂（零命令）；跨块发一次 slot
   求值取块基址。已知块基址只缓存最近一块（走表按块序前进）。 */
static void deq_walk_step(int idx) {
    db_priv *pp = &priv[idx];
    for (int guard = 0; guard < FC_STL_MAX_EXPAND + 16; guard++) {
        if (pp->dq_i >= pp->view.count) { walk_finish(idx); return; }
        long long g = (long long)pp->view.deq_off0 + pp->dq_i;
        int k = (int)(g / pp->view.deq_e);
        int w = (int)(g % pp->view.deq_e);
        unsigned long long base;
        if (k == 0)
            base = pp->view.deq_sf;
        else if (k == pp->dq_kcur)
            base = pp->dq_base;
        else {
            if (pp->dqn >= pp->view.count + 8) { walk_finish(idx); return; }
            char q[FC_DBG_CMD_CAP];
            fc_stl_deq_slot_expr(pp->view.deq_sn, k, q, sizeof q);
            unsigned long w2 = snap_done();
            if (fc_debug_eval(&sess, q) == FC_OK) {
                pp->dqn++;
                pp->dq_kwant = k;
                cur.wait = w2;
                pp->stage = XS_DEQ_WAIT;
            } else
                pp->stage = -1;
            return;
        }
        unsigned long long addr = base + (unsigned long long)w * pp->elem_size;
        char exp[FC_DBG_CMD_CAP];
        char lab[16];
        if (!fc_stl_deq_value_expr(pp->view.expr, addr, exp, sizeof exp))
            { walk_finish(idx); return; }
        snprintf(lab, sizeof lab, "[%d]", pp->dq_i);
        int c = pool_add(idx, lab, pp->view.expr, "{...}", 1);
        if (c < 0) { walk_finish(idx); return; }
        snprintf(priv[c].expr, sizeof priv[c].expr, "%s", exp);
        pp->dq_i++;
    }
    walk_finish(idx); /* 防异常死循环 */
}

/* 挂一个中序 [i] 节点，值表达式留给懒建；失败返回 0（截断收尾）。 */
static int rb_attach(int idx) {
    db_priv *pp = &priv[idx];
    char exp[FC_DBG_CMD_CAP];
    if (!fc_stl_rb_value_expr(pp->view.expr, pp->rbcur, exp, sizeof exp))
        return 0;
    char lab[16];
    snprintf(lab, sizeof lab, "[%d]", pp->rbcnt);
    int c = pool_add(idx, lab, pp->view.expr, "{...}", 1);
    if (c < 0) return 0;
    snprintf(priv[c].expr, sizeof priv[c].expr, "%s", exp);
    pp->rbcnt++;
    return 1;
}

static void rb_begin(int idx) {
    db_priv *pp = &priv[idx];
    char q[FC_DBG_CMD_CAP];
    snprintf(q, sizeof q, "&%s._M_t._M_impl._M_header", pp->var);
    unsigned long w = snap_done();
    if (fc_debug_eval(&sess, q) == FC_OK) {
        cur.wait = w;
        pp->walk = 1;
        pp->rbmode = 0;
        pp->stage = XS_RB_INIT_W;
    } else
        pp->stage = -1;
}

/* 一拍：ENTER 相下潜最左并挂值；挂完后转 ASCEND 相找后继。相内需要
   未取回的祖先行时，把 rbcur 指向它回环顶补 create/list，一拍一命令。 */
static void rb_walk_step(int idx) {
    db_priv *pp = &priv[idx];
    int key = pool[idx].key;
    for (int guard = 0; guard < FC_STL_WALK_MAX_NODES * 4 + 16; guard++) {
        if (pp->rbcnt >= pp->view.count ||
            pp->rbn >= pp->view.count * 2 + 12) { walk_finish(idx); return; }
        rb_name(key, pp->rbcur, pp->rbnm, sizeof pp->rbnm);
        char fl[FC_DBG_VARO_NAME];
        snprintf(fl, sizeof fl, "%s._M_left", pp->rbnm);
        unsigned long w;
        if (!varo_find(pp->rbnm)) {
            char exp[FC_STL_EXPR_CAP];
            fc_stl_rb_node_expr(pp->rbcur, exp, sizeof exp);
            w = snap_done();
            if (fc_debug_var_create(&sess, pp->rbnm, exp) == FC_OK) {
                pp->rbn++;
                cur.wait = w;
                pp->stage = XS_RB_WAIT;
            } else
                pp->stage = -1;
            return;
        }
        if (!varo_find(fl)) {
            w = snap_done();
            fc_result r = fc_debug_var_children(&sess, pp->rbnm);
            if (r == FC_OK) {
                pp->rbn++;
                cur.wait = w;
                pp->stage = XS_RB_WAIT;
            } else if (r != FC_CONFLICT)
                pp->stage = -1;
            return;
        }
        unsigned long long v;
        if (!pp->rbmode) { /* ENTER：左子树可能未出，先下潜再挂 */
            if (!rb_row_u64(pp->rbnm, "_M_left", &v)) { pp->stage = -1; return; }
            if (v && v != pp->rbH) { pp->rbcur = v; continue; }
            if (!rb_attach(idx)) { walk_finish(idx); return; }
            if (pp->rbcnt >= pp->view.count) { walk_finish(idx); return; }
            if (!rb_row_u64(pp->rbnm, "_M_right", &v)) { pp->stage = -1; return; }
            if (v && v != pp->rbH) { pp->rbcur = v; continue; }
            pp->rbmode = 1;
            pp->rbneed = pp->rbcur;
            continue;
        }
        /* ASCEND：从 rbneed 上溯，首个"非右孩子"祖先之父即后继。
           祖先行未齐时借环顶补取（一拍一命令）。 */
        unsigned long long x = pp->rbneed;
        char xn[FC_DBG_VARO_NAME];
        rb_name(key, x, xn, sizeof xn);
        unsigned long long px;
        if (!rb_row_u64(xn, "_M_parent", &px)) { pp->stage = -1; return; }
        if (!px || px == pp->rbH) { walk_finish(idx); return; }
        char pn[FC_DBG_VARO_NAME];
        rb_name(key, px, pn, sizeof pn);
        char pf[FC_DBG_VARO_NAME];
        snprintf(pf, sizeof pf, "%s._M_right", pn);
        if (!varo_find(pn) || !varo_find(pf)) {
            pp->rbcur = px; /* 回环顶为祖先补行，rbneed 不变 */
            continue;
        }
        if (!rb_row_u64(pn, "_M_right", &v)) { pp->stage = -1; return; }
        if (v == x) { pp->rbneed = px; continue; } /* 继续上溯 */
        pp->rbcur = px; /* 后继＝px，其左子树已尽，直接挂 */
        if (!rb_attach(idx)) { walk_finish(idx); return; }
        if (pp->rbcnt >= pp->view.count) { walk_finish(idx); return; }
        if (!rb_row_u64(pn, "_M_right", &v)) { pp->stage = -1; return; }
        if (v && v != pp->rbH) { pp->rbcur = v; pp->rbmode = 0; continue; }
        pp->rbneed = px; /* 无右子树：接着上溯 */
    }
    walk_finish(idx); /* 防链异常死循环 */
}

/* 渲染＋挂子级（XS_ARR_ISSUE 前的汇合点）。 */
static void expand_render(int idx) {
    db_priv *pp = &priv[idx];
    const fc_debug_varobj *root = varo_find(pp->var);
    if (!root) { pp->stage = -1; return; }
    fc_stl_member rows[48];
    int n = varo_descendant_rows(pp->var, rows, 48);
    fc_stl_view view;
    if (fc_stl_render(root->type, rows, n, pp->elem_size, pp->ptr_size,
                      &view) != FC_OK ||
        !view.ok) {
        pp->view_valid = 0;
        /* 渲染失败：回落 raw 子级（仍可能有可展开成员） */
        unsigned long w = snap_done();
        if (fc_debug_var_children(&sess, pp->var) == FC_OK) {
            cur.wait = w;
            pp->stage = XS_RAW_WAIT;
        } else pp->stage = -1;
        return;
    }
    pp->view = view;
    pp->view_valid = 1;
    if (view.expand == FC_STL_RB_WALK || view.expand == FC_STL_HB_WALK ||
        view.expand == FC_STL_DEQ_WALK) {
        snprintf(pool[idx].value, sizeof pool[idx].value, "%s", view.summary);
        if (view.count <= 0) { pp->loaded = 1; pp->stage = XS_DONE; return; }
        if (view.expand == FC_STL_DEQ_WALK) {
            /* 分段映射走块参数在入库时就从 view 抄好（view 会被复用） */
            pp->dq_i = 0;
            pp->dq_kcur = 0;
        }
        if (!pp->user_open) {
            pp->stage = view.expand == FC_STL_RB_WALK    ? XS_RB_STAGED
                        : view.expand == FC_STL_HB_WALK  ? XS_HB_STAGED
                                                         : XS_DEQ_STAGED;
            return;
        }
        if (view.expand == FC_STL_RB_WALK) rb_begin(idx);
        else if (view.expand == FC_STL_HB_WALK) hb_begin(idx);
        else {
            pp->walk = 1; /* 分段映射无前置求值：直接进走块 */
            pp->stage = XS_DEQ_WALK;
        }
        return;
    }
    if (view.expand == FC_STL_ARRAY_EXPR && view.expr[0]) {
        char name[FC_DBG_VARO_NAME];
        snprintf(name, sizeof name, "va%d", pool[idx].key);
        unsigned long w = snap_done();
        if (fc_debug_var_create(&sess, name, view.expr) == FC_OK) {
            snprintf(pp->van, sizeof pp->van, "%s", name);
            cur.wait = w;
            pp->stage = XS_ARR_ISSUE; /* 回执后发 children */
            snprintf(pool[idx].value, sizeof pool[idx].value, "%s",
                     view.summary);
        } else pp->stage = -1;
        return;
    }
    /* CHILDREN／RAW 摘要形态：dv 的直接子级 */
    if (view.expand == FC_STL_CHILDREN || n > 0) {
        snprintf(pool[idx].value, sizeof pool[idx].value, "%s",
                 view.summary[0] ? view.summary : "{...}");
        unsigned long w = snap_done();
        if (fc_debug_var_children(&sess, pp->var) == FC_OK) {
            cur.wait = w;
            pp->stage = XS_RAW_WAIT;
            return;
        }
    }
    pp->stage = XS_DONE;
}

/* 一次 tick 推进 cur（TASK_EXPAND）。 */
static void expand_step(void) {
    int idx = pool_find(cur.key);
    if (idx < 0) { cur_active = 0; return; }
    db_priv *pp = &priv[idx];
    int got = sess.st.cmd_done > cur.wait;
    switch (pp->stage) {
        case XS_NONE:
            expand_begin(idx);
            break;
        case XS_WAIT_CREATE: {
            if (!got) break;
            if (!varo_find(pp->var)) { pp->stage = -1; break; }
            char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];
            const fc_debug_varobj *root = varo_find(pp->var);
            fc_stl_kind kind = fc_stl_classify(root->type, e1, sizeof e1, e2,
                                                sizeof e2);
            if (kind == FC_STL_NONE) {
                /* 标量（走链挂出的 [i] 元素之类）：var-create 回执已带
                   真实值，直接回填收尾，无须再列子级；聚合仍走 raw 子级。 */
                if (strcmp(root->value, "{...}")) {
                    snprintf(pool[idx].value, sizeof pool[idx].value, "%s",
                             root->value);
                    pool[idx].expandable = 0;
                    pp->loaded = 1;
                    pp->stage = XS_DONE;
                    break;
                }
                unsigned long w = snap_done();
                if (fc_debug_var_children(&sess, pp->var) == FC_OK) {
                    cur.wait = w;
                    pp->stage = XS_RAW_WAIT;
                } else pp->stage = -1;
            } else {
                pp->stage = XS_BFS_ISSUE;
            }
            break;
        }
        case XS_BFS_ISSUE: {
            if (pp->cmdn >= BFS_MAX_CMDS) { expand_render(idx); break; }
            if (!pp->listed_root) { /* 先列根直接子级，后代行才存在 */
                unsigned long w = snap_done();
                fc_result r = fc_debug_var_children(&sess, pp->var);
                if (r == FC_OK) {
                    pp->listed_root = 1;
                    pp->cmdn++;
                    cur.wait = w;
                    pp->stage = XS_BFS_WAIT;
                } else if (r != FC_CONFLICT) pp->stage = -1;
                break;
            }
            const fc_debug_varobj *root = varo_find(pp->var);
            char ce1[FC_STL_TYPE_ARG], ce2[FC_STL_TYPE_ARG];
            fc_stl_kind kind = root ? fc_stl_classify(root->type, ce1, sizeof ce1,
                                                      ce2, sizeof ce2)
                                    : FC_STL_NONE;
            if (leaves_present(pp->var, kind)) {
                if (kind == FC_STL_VECTOR || kind == FC_STL_DEQUE)
                    pp->stage = XS_SIZE_ISSUE;
                else
                    expand_render(idx);
                break;
            }
            /* 找下一条未列出的可展开后代：numchild>0（-1 未知也试） */
            size_t vl = strlen(pp->var);
            for (int i = pp->bfs_at; i < sess.st.varo_count; i++) {
                const fc_debug_varobj *r = &sess.st.varos[i];
                if (strncmp(r->name, pp->var, vl) || r->name[vl] != '.') continue;
                pp->bfs_at = i + 1;
                if (r->numchild == 0) continue;
                unsigned long w = snap_done();
                if (fc_debug_var_children(&sess, r->name) == FC_OK) {
                    cur.wait = w;
                    pp->cmdn++;
                    pp->stage = XS_BFS_WAIT;
                } else pp->stage = -1;
                return;
            }
            expand_render(idx); /* 无更多可下钻：直接试渲染（缺叶子自会 ok=0） */
            break;
        }
        case XS_BFS_WAIT:
            if (!got) break;
            pp->stage = XS_BFS_ISSUE;
            break;
        case XS_SIZE_ISSUE: {
            char q[FC_DBG_CMD_CAP];
            if (pp->ptr_pass) /* deque 第二遍：指针宽度（slot 距离换算） */
                snprintf(q, sizeof q, "sizeof(void *)");
            else {
                char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];
                const fc_debug_varobj *root = varo_find(pp->var);
                fc_stl_classify(root ? root->type : "", e1, sizeof e1, e2,
                                sizeof e2);
                snprintf(q, sizeof q, "sizeof(%s)", e1);
            }
            unsigned long w = snap_done();
            if (fc_debug_eval(&sess, q) == FC_OK) {
                cur.wait = w;
                pp->stage = XS_SIZE_WAIT;
            } else {
                if (!pp->ptr_pass) pp->elem_size = 0;
                pp->ptr_size = 0;
                expand_render(idx);
            }
            break;
        }
        case XS_SIZE_WAIT:
            if (!got) break;
            if (!pp->ptr_pass) {
                pp->elem_size = sess.st.eval_state == 2 ?
                    strtoull(sess.st.eval_value, NULL, 0) : 0;
                char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];
                const fc_debug_varobj *root = varo_find(pp->var);
                fc_stl_kind k = fc_stl_classify(root ? root->type : "",
                                                e1, sizeof e1, e2, sizeof e2);
                if (k == FC_STL_DEQUE) { /* 还差一遍指针宽度 */
                    pp->ptr_pass = 1;
                    pp->stage = XS_SIZE_ISSUE;
                    break;
                }
                expand_render(idx);
            } else {
                pp->ptr_size = sess.st.eval_state == 2 ?
                    strtoull(sess.st.eval_value, NULL, 0) : 0;
                expand_render(idx);
            }
            break;
        case XS_ARR_ISSUE:
            if (!got) break;
            if (!varo_find(pp->van)) { pp->stage = -1; break; }
            {
                unsigned long w = snap_done();
                if (fc_debug_var_children(&sess, pp->van) == FC_OK) {
                    cur.wait = w;
                    pp->stage = XS_ARR_WAIT;
                } else pp->stage = -1;
            }
            break;
        case XS_ARR_WAIT:
            if (!got) break;
            attach_children(idx, pp->van);
            pp->loaded = 1;
            pp->user_open = 1; /* 自动展开在停止时直接可见 */
            pp->stage = XS_DONE;
            break;
        case XS_RAW_WAIT:
            if (!got) break;
            attach_children(idx, pp->var);
            pp->loaded = 1;
            pp->stage = XS_DONE;
            break;
        case XS_RB_STAGED:
            if (pp->user_open) rb_begin(idx);
            else cur_active = 0;
            break;
        case XS_RB_INIT_W: {
            if (!got) break;
            if (sess.st.eval_state != 2) { pp->stage = -1; break; }
            char *e;
            pp->rbH = strtoull(sess.st.eval_value, &e, 0);
            if (!pp->rbH || pp->rbH == ULLONG_MAX) { pp->stage = -1; break; }
            pp->rbcur = pp->rbH;
            pp->stage = XS_RB_WALK;
            break;
        }
        case XS_RB_WAIT:
            if (!got) break;
            pp->stage = XS_RB_WALK;
            break;
        case XS_RB_WALK:
            rb_walk_step(idx);
            break;
        case XS_HB_STAGED:
            if (pp->user_open) hb_begin(idx);
            else cur_active = 0;
            break;
        case XS_HB_INIT_W: {
            if (!got) break;
            if (sess.st.eval_state != 2) { pp->stage = -1; break; }
            char *e;
            pp->hbcur = strtoull(sess.st.eval_value, &e, 0);
            if (pp->hbcur == ULLONG_MAX) { pp->stage = -1; break; }
            if (!pp->hbcur) { walk_finish(idx); break; } /* 首节点空：摘要保底 */
            pp->stage = XS_HB_WALK;
            break;
        }
        case XS_HB_WAIT: {
            if (!got) break;
            if (sess.st.eval_state != 2) { pp->stage = -1; break; }
            char *e;
            pp->hbcur = strtoull(sess.st.eval_value, &e, 0);
            if (pp->hbcur == ULLONG_MAX) { pp->stage = -1; break; }
            pp->stage = XS_HB_WALK;
            break;
        }
        case XS_HB_WALK:
            hb_walk_step(idx);
            break;
        case XS_DEQ_STAGED:
            if (pp->user_open) {
                pp->walk = 1;
                pp->stage = XS_DEQ_WALK;
            } else
                cur_active = 0;
            break;
        case XS_DEQ_WAIT: {
            if (!got) break;
            if (sess.st.eval_state != 2) { pp->stage = -1; break; }
            char *e;
            pp->dq_base = strtoull(sess.st.eval_value, &e, 0);
            if (pp->dq_base == ULLONG_MAX) { pp->stage = -1; break; }
            if (!pp->dq_base) { walk_finish(idx); break; } /* 块基址空：截断保底 */
            pp->dq_kcur = pp->dq_kwant;
            pp->stage = XS_DEQ_WALK;
            break;
        }
        case XS_DEQ_WALK:
            deq_walk_step(idx);
            break;
        default:
            cur_active = 0;
            return;
    }
    if (pp->stage == XS_DONE || pp->stage == -1) cur_active = 0;
}

static void stopsync_step(void) {
    switch (cur.stage) {
        case 0: {
            unsigned long w = snap_done();
            if (fc_debug_refresh_stack(&sess) == FC_OK) {
                cur.wait = w;
                cur.stage = 1;
            } else cur_active = 0;
            break;
        }
        case 1:
            if (sess.st.cmd_done <= cur.wait) break;
            cur.stage = 2;
            /* fallthrough：同一拍继续发 locals */
        case 2: {
            unsigned long w = snap_done();
            if (fc_debug_refresh_locals(&sess, pub_sel_frame) == FC_OK) {
                cur.wait = w;
                cur.stage = 3;
            } else cur_active = 0;
            break;
        }
        case 3:
            if (sess.st.cmd_done <= cur.wait) break;
            rebuild_roots();
            cur_active = 0;
            break;
        default:
            cur_active = 0;
    }
}

static void task_step(void) {
    cur.ticks++;
    int dl = DEADLINE_TICKS;
    if (cur.kind == TASK_EXPAND) {
        int idx = pool_find(cur.key);
        if (idx >= 0 && priv[idx].walk) dl = DEADLINE_TICKS * RB_DEADLINE_MULT;
    }
    if (cur.ticks > dl) {
        if (cur.kind == TASK_EXPAND) {
            int idx = pool_find(cur.key);
            if (idx >= 0) priv[idx].stage = -1;
        }
        cur_active = 0;
        return;
    }
    switch (cur.kind) {
        case TASK_BK_ADD: {
            fc_result r = fc_debug_breakpoint(&sess, cur.file, cur.line);
            if (r == FC_CONFLICT) break; /* 下拍重试 */
            cur_active = 0;
            break;
        }
        case TASK_BK_DEL: {
            fc_debug_delete_breakpoint(&sess, cur.file, cur.line);
            cur_active = 0;
            break;
        }
        case TASK_EXEC: {
            fc_result r;
            switch (cur.line) {
                case TK_EXEC_RUN: r = fc_debug_run(&sess); break;
                case TK_EXEC_CONT: r = fc_debug_continue(&sess); break;
                case TK_EXEC_NEXT: r = fc_debug_step_over(&sess); break;
                case TK_EXEC_STEP: r = fc_debug_step_into(&sess); break;
                default: r = FC_INVALID;
            }
            if (r == FC_CONFLICT) break;
            cur_active = 0;
            break;
        }
        case TASK_FRAME: {
            if (cur.stage == 0) {
                unsigned long w = snap_done();
                if (fc_debug_refresh_locals(&sess, cur.line) == FC_OK) {
                    cur.wait = w;
                    cur.stage = 1;
                } else cur_active = 0;
                break;
            }
            if (sess.st.cmd_done <= cur.wait) break;
            rebuild_roots();
            cur_active = 0;
            break;
        }
        case TASK_STOPSYNC:
            stopsync_step();
            break;
        case TASK_EXPAND:
            expand_step();
            break;
        default:
            cur_active = 0;
    }
}

/* ---------- 发布快照 ---------- */

static void publish(void) {
    pub.alive = th_alive;
    pub.phase = sess.st.phase;
    pub.no_symbols = sess.st.no_symbols;
    pub.frame_count = sess.st.frame_count > FC_DBG_MAX_FRAMES
                          ? FC_DBG_MAX_FRAMES
                          : sess.st.frame_count;
    memcpy(pub.frames, sess.st.frames,
           (size_t)pub.frame_count * sizeof(fc_debug_frame));
    pub.sel_frame = pub_sel_frame;
    pub.node_count = pool_count;
    for (int i = 0; i < pool_count; i++) {
        pub.nodes[i] = pool[i];
        cui_tree_node *t = &pub.tn[i];
        t->parent = pool[i].parent;
        t->first_child = pool[i].first;
        t->next_sibling = pool[i].next;
        t->flags = 0;
        if (priv[i].user_open && pool[i].first >= 0) t->flags |= CUI_TREE_OPEN;
        if (pool[i].expandable) t->flags |= CUI_TREE_HAS_CHILDREN;
        if (pool[i].expandable && !priv[i].loaded && priv[i].stage > 0 &&
            priv[i].stage != XS_RB_STAGED && priv[i].stage != XS_HB_STAGED &&
            priv[i].stage != XS_DEQ_STAGED)
            t->flags |= CUI_TREE_LOADING;
    }
    const char *msg = NULL;
    switch (sess.st.phase) {
        case FC_DBG_STARTING: msg = fc_text(UI_DEBUG_STATE_STARTING); break;
        case FC_DBG_READY: msg = fc_text(UI_DEBUG_STATE_READY); break;
        case FC_DBG_RUNNING: msg = fc_text(UI_DEBUG_STATE_RUNNING); break;
        case FC_DBG_STOPPED: {
            const char *rs = sess.st.stop_reason;
            if (!strcmp(rs, "breakpoint-hit")) rs = fc_text(UI_DEBUG_R_BKPT);
            else if (!strcmp(rs, "end-stepping-range") || !strcmp(rs, "done-stepping"))
                rs = fc_text(UI_DEBUG_R_STEP);
            else if (!strcmp(rs, "exited-normally") || !strcmp(rs, "exited-signalled") ||
                     !strcmp(rs, "exited"))
                rs = fc_text(UI_DEBUG_R_EXIT);
            else if (!strcmp(rs, "signal-received")) rs = fc_text(UI_DEBUG_R_SIGNAL);
            static char stopped[192];
            fc_format(stopped, sizeof stopped, UI_DEBUG_STATE_STOPPED, rs);
            msg = stopped;
            break;
        }
        case FC_DBG_EXITED: msg = fc_text(UI_DEBUG_STATE_EXITED); break;
        case FC_DBG_FAILED: msg = sess.st.error_msg[0] ? sess.st.error_msg
                                                       : fc_text(UI_DEBUG_STATE_FAILED); break;
        default: break;
    }
    snprintf(pub.status, sizeof pub.status, "%s", msg ? msg : "");
    /* 0116（批次 C5）：console 快照随表发布，多写终止符方便当 C 串处理。 */
    pub.console_len = sess.st.console_len > FC_DBG_CONSOLE_CAP ? FC_DBG_CONSOLE_CAP
                                                               : sess.st.console_len;
    memcpy(pub.console, sess.st.console, (size_t)pub.console_len);
    pub.console[pub.console_len] = 0;
}

/* ---------- worker 线程 ---------- */

static void *dbg_thread(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&dbglk);

        if (stop_req) {
            fc_debug_phase ph = sess.st.phase;
            if (ph == FC_DBG_EXITED || ph == FC_DBG_FAILED || !sess.proc) {
                fc_debug_close(&sess);
                th_alive = 0;
                stop_req = 0;
                term_sent = 0;
                pool_count = 0; eqh = eqn = 0;
                tqh = tqn = 0; cur_active = 0;
                publish(); /* 终态快照：alive=0 */
                pthread_mutex_unlock(&dbglk);
                return NULL;
            }
            if (!term_sent) { fc_debug_terminate(&sess); term_sent = 1; }
        }

        /* 取下一个任务（停止自动链由阶段迁移直接置入 cur，优先级最高） */
        if (!cur_active && tqn > 0) {
            cur = taskq[tqh];
            tqh = (tqh + 1) % TASKQ;
            tqn--;
            cur_active = 1;
            cur.ticks = 0;
            cur.stage = 0;
            cur.wait = 0;
            if (cur.kind == TASK_EXPAND) {
                int idx = pool_find(cur.key);
                if (idx >= 0 && priv[idx].stage == XS_NONE)
                    expand_begin(idx);
                else if (idx < 0) cur_active = 0;
            }
        } else if (!cur_active && eqh < eqn) {
            int idx = pool_find(eagerq[eqh++]); /* 池已重建时 key 自然失效 */
            if (idx >= 0 && !priv[idx].loaded && priv[idx].stage != -1) {
                cur.kind = TASK_EXPAND;
                cur.key = pool[idx].key;
                cur_active = 1;
                cur.ticks = 0;
                cur.stage = 0;
                cur.wait = 0;
                expand_begin(idx);
            }
        }

        if (cur_active) task_step();

        fc_debug_phase prev = sess.st.phase;
        fc_debug_pump(&sess);
        if (sess.st.phase != prev) {
            if (sess.st.phase == FC_DBG_READY && prev == FC_DBG_STARTING) {
                for (int i = 0; i < pre_count; i++) {
                    /* 0115 切②：他工作区条目不下发；队满缓一拍下拍续推（20ms 一拍）。 */
                    if (!ws_visible(pre[i].ws, sess_ws)) continue;
                    if (tqn + 2 > TASKQ) break;
                    dbg_task t = { .kind = TASK_BK_ADD };
                    snprintf(t.file, sizeof t.file, "%s", pre[i].file);
                    t.line = pre[i].line;
                    task_push(t);
                }
            } else if (sess.st.phase == FC_DBG_STOPPED) {
                if (!cur_active) {
                    cur.kind = TASK_STOPSYNC;
                    cur.ticks = 0;
                    cur.stage = 0;
                    cur.wait = 0;
                    cur_active = 1;
                } else {
                    dbg_task t = { .kind = TASK_STOPSYNC };
                    task_push(t);
                }
            } else if (sess.st.phase == FC_DBG_RUNNING) {
                pool_count = 0;
                eqh = eqn = 0;
                tqh = tqn = 0;
                cur_active = 0;
            } else if (sess.st.phase == FC_DBG_EXITED ||
                       sess.st.phase == FC_DBG_FAILED) {
                pool_count = 0;
                eqh = eqn = 0;
            }
        }

        publish();
        pthread_mutex_unlock(&dbglk);
        usleep(20000);
    }
}

/* ---------- 公共入口 ---------- */

fc_result fc_dbgui_start(const char *gdb_path, const char *exe_path,
                         const char *cwd, const char *ws_path) {
    if (!gdb_path || !gdb_path[0]) return FC_INVALID;
    pthread_mutex_lock(&dbglk);
    if (stop_req) {
        pthread_mutex_unlock(&dbglk);
        return FC_CONFLICT;
    }
    int dead = !th_alive || sess.st.phase == FC_DBG_EXITED ||
               sess.st.phase == FC_DBG_FAILED || sess.st.phase == FC_DBG_IDLE;
    if (!dead) { /* 会话仍在跑：先停再开，不双开会话 */
        pthread_mutex_unlock(&dbglk);
        return FC_CONFLICT;
    }
    if (th_alive) fc_debug_close(&sess); /* 终态会话就地重开 */
    fc_result r = fc_debug_start(&sess, gdb_path, exe_path, cwd);
    /* 启动失败也（继续用/拉起）线程，把 FAILED 状态发布出去 */
    snprintf(sess_ws, sizeof sess_ws, "%s", ws_path ? ws_path : "");
    pool_count = 0; eqh = eqn = 0;
    tqh = tqn = 0; cur_active = 0;
    pub_sel_frame = 0;
    stop_req = 0; term_sent = 0;
    if (!th_alive) {
        pthread_t th;
        if (pthread_create(&th, NULL, dbg_thread, NULL) != 0) {
            fc_debug_close(&sess);
            pthread_mutex_unlock(&dbglk);
            return FC_IO;
        }
        pthread_detach(th);
        th_alive = 1;
    }
    publish();
    pthread_mutex_unlock(&dbglk);
    return r;
}

void fc_dbgui_stop(void) {
    pthread_mutex_lock(&dbglk);
    if (th_alive) {
        stop_req = 1; /* 收尾由 worker 完成（terminate→close→线程退出） */
    } else {
        fc_debug_close(&sess); /* 无人在跑：就地清零，保证可再 start */
        pool_count = 0; eqh = eqn = 0;
        tqh = tqn = 0; cur_active = 0;
        publish();
    }
    pthread_mutex_unlock(&dbglk);
}

int fc_dbgui_alive(void) {
    pthread_mutex_lock(&dbglk);
    int a = th_alive;
    pthread_mutex_unlock(&dbglk);
    return a;
}

static fc_result push_simple(int kind, int line) {
    pthread_mutex_lock(&dbglk);
    if (!th_alive) { pthread_mutex_unlock(&dbglk); return FC_INVALID; }
    dbg_task t = { .kind = kind, .line = line };
    fc_result r = task_push(t);
    pthread_mutex_unlock(&dbglk);
    return r;
}

fc_result fc_dbgui_run(void) { return push_simple(TASK_EXEC, TK_EXEC_RUN); }
fc_result fc_dbgui_continue(void) { return push_simple(TASK_EXEC, TK_EXEC_CONT); }
fc_result fc_dbgui_step_over(void) { return push_simple(TASK_EXEC, TK_EXEC_NEXT); }
fc_result fc_dbgui_step_into(void) { return push_simple(TASK_EXEC, TK_EXEC_STEP); }

fc_result fc_dbgui_select_frame(int level) {
    pthread_mutex_lock(&dbglk);
    if (!th_alive) { pthread_mutex_unlock(&dbglk); return FC_INVALID; }
    pub_sel_frame = level;
    dbg_task t = { .kind = TASK_FRAME, .line = level };
    fc_result r = task_push(t);
    pthread_mutex_unlock(&dbglk);
    return r;
}

fc_result fc_dbgui_toggle_breakpoint(const char *ws_path, const char *file, int line) {
    if (!file || !file[0] || line <= 0) return FC_INVALID;
    pthread_mutex_lock(&dbglk);
    int at = -1;
    for (int i = 0; i < pre_count; i++)
        if (pre[i].line == line && ws_visible(pre[i].ws, ws_path) &&
            file_matches(pre[i].file, file)) { at = i; break; }
    fc_result r = FC_OK;
    int alive = th_alive;
    if (at >= 0) { /* 移除：预置表退登记，会话内一并下发删除 */
        memmove(&pre[at], &pre[at + 1],
                (size_t)(pre_count - at - 1) * sizeof pre[0]);
        pre_count--;
        if (alive) {
            dbg_task t = { .kind = TASK_BK_DEL, .line = line };
            snprintf(t.file, sizeof t.file, "%s", file);
            task_push(t);
        }
    } else { /* 新增：先落预置表（跨会话保留），会话在途则同步下发 */
        if (pre_count >= BK_PRE) { r = FC_CONFLICT; goto done; }
        snprintf(pre[pre_count].ws, FC_PATH_CAP, "%s", ws_path ? ws_path : "");
        snprintf(pre[pre_count].file, FC_DBG_FILE_CAP, "%s", file);
        pre[pre_count].line = line;
        pre_count++;
        if (alive) {
            dbg_task t = { .kind = TASK_BK_ADD, .line = line };
            snprintf(t.file, sizeof t.file, "%s", file);
            task_push(t);
        }
    }
done:
    pthread_mutex_unlock(&dbglk);
    return r;
}

int fc_dbgui_bkpt_lines(const char *ws_path, const char *file, int *out, int cap) {
    if (!file || !out || cap <= 0) return 0;
    int n = 0;
    pthread_mutex_lock(&dbglk);
    for (int i = 0; i < pre_count; i++) {
        if (!ws_visible(pre[i].ws, ws_path) || !file_matches(pre[i].file, file)) continue;
        int dup = 0;
        for (int k = 0; k < n; k++) if (out[k] == pre[i].line) { dup = 1; break; }
        if (!dup && n < cap) out[n++] = pre[i].line;
    }
    if (th_alive) {
        for (int i = 0; i < sess.st.bkpt_count; i++) {
            if (!file_matches(sess.st.bkpts[i].file, file)) continue;
            int dup = 0;
            for (int k = 0; k < n; k++)
                if (out[k] == sess.st.bkpts[i].line) { dup = 1; break; }
            if (!dup && n < cap) out[n++] = sess.st.bkpts[i].line;
        }
    }
    pthread_mutex_unlock(&dbglk);
    for (int i = 1; i < n; i++) { /* 升序（条数极少） */
        int v = out[i], j = i - 1;
        while (j >= 0 && out[j] > v) { out[j + 1] = out[j]; j--; }
        out[j + 1] = v;
    }
    return n;
}

fc_result fc_dbgui_toggle_expand(int key) {
    pthread_mutex_lock(&dbglk);
    int idx = pool_find(key);
    if (idx < 0 || !pool[idx].expandable) {
        pthread_mutex_unlock(&dbglk);
        return FC_INVALID;
    }
    if (priv[idx].user_open) {
        priv[idx].user_open = 0; /* 折叠：子级留在池里，下次秒开 */
        pthread_mutex_unlock(&dbglk);
        return FC_OK;
    }
    priv[idx].user_open = 1;
    fc_result r = FC_OK;
    if (!priv[idx].loaded) {
        if (priv[idx].stage == -1) priv[idx].stage = XS_NONE; /* 失败后允许重试 */
        dbg_task t = { .kind = TASK_EXPAND, .key = key };
        r = task_push(t);
    }
    pthread_mutex_unlock(&dbglk);
    return r;
}

void fc_dbgui_read_view(fc_dbgui_view *out) {
    if (!out) return;
    pthread_mutex_lock(&dbglk);
    publish(); /* 保证即便 worker 已停也读到终态 */
    *out = pub;
    pthread_mutex_unlock(&dbglk);
}

/* ---------- 本体绘制 ---------- */

static const fc_dbgui_view *draw_v; /* 本帧快照，label 回调取用 */

static const char *var_label(void *user, int node) {
    (void)user;
    if (node < 0 || node >= draw_v->node_count) return "";
    return draw_v->nodes[node].label;
}

void fc_dbgui_draw_body(cui_ctx *ui) {
    static fc_dbgui_view v;
    fc_dbgui_read_view(&v);
    draw_v = &v;

    int alive = v.alive;
    int at_stop = v.phase == FC_DBG_STOPPED;

    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 8, .gap = 4) {
        cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
            int dead = v.phase == FC_DBG_EXITED || v.phase == FC_DBG_FAILED;
            if (cui_button(ui, fc_text(UI_DEBUG_CONTINUE), .size = CUI_SIZE_SM,
                           .disabled = !alive || dead || v.phase == FC_DBG_RUNNING))
                fc_dbgui_continue();
            if (cui_button(ui, fc_text(UI_DEBUG_STEP_OVER), .size = CUI_SIZE_SM,
                           .disabled = !at_stop))
                fc_dbgui_step_over();
            if (cui_button(ui, fc_text(UI_DEBUG_STEP_INTO), .size = CUI_SIZE_SM,
                           .disabled = !at_stop))
                fc_dbgui_step_into();
            if (cui_button(ui, fc_text(UI_DEBUG_STOP_SESS), .size = CUI_SIZE_SM,
                           .variant = CUI_BUTTON_DANGER, .disabled = !alive))
                fc_dbgui_stop();
            cui_spacer(ui);
            cui_text_ex(ui, v.status[0] ? v.status : fc_text(UI_DEBUG_NOT_STARTED),
                        &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
        }
        if (v.no_symbols)
            cui_text_ex(ui, fc_text(UI_DEBUG_NO_SYMBOLS),
                        &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_WARNING,
                                          .width = CUI_FILL });
        /* 0116（批次 C5）：~/@ 流（gdb 告警）可见出口；环形缓冲丢最旧，
           面板只画尾部 12 行。空会话不占布局。 */
        if (v.console_len > 0) {
            cui_text_ex(ui, fc_text(UI_DEBUG_CONSOLE),
                        &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
            const char *base = v.console, *end = v.console + v.console_len;
            int total = 0;
            for (const char *q = base; q < end; q++)
                if (*q == '\n') total++;
            int skip = total > 12 ? total - 12 : 0;
            const char *p = base;
            while (skip > 0 && p < end) {
                if (*p == '\n') skip--;
                p++;
            }
            while (p < end) {
                const char *nl = memchr(p, '\n', (size_t)(end - p));
                size_t linelen = nl ? (size_t)(nl - p) : (size_t)(end - p);
                char line[256];
                if (linelen > sizeof line - 1) linelen = sizeof line - 1;
                memcpy(line, p, linelen);
                line[linelen] = 0;
                cui_text_ex(ui, line, &(cui_text_opts){
                    .size = 12.0f, .color = CUI_COLOR_WARNING, .width = CUI_FILL });
                p = nl ? nl + 1 : end;
            }
        }
        cui_separator(ui);

        cui_split_begin(ui, "debug-h", &split_ratio,
                        &(cui_split_opts){ .vertical = false, .min_first = 160,
                                           .min_second = 120,
                                           .width = CUI_FILL, .height = CUI_FILL });
        /* 左：变量树 */
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
            cui_text_ex(ui, fc_text(UI_DEBUG_VARS),
                        &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
            if (v.node_count > 0) {
                cui_grid_column cols[] = {
                    { .title = fc_text(UI_DEBUG_COL_NAME) },
                    { .title = fc_text(UI_DEBUG_COL_VALUE) },
                };
                int cursor = -1, row;
                cui_tree_table_begin_ex(ui, tree_gen ? "debug-vars-b" : "debug-vars",
                                        cols, 2, v.tn, v.node_count,
                                    &(cui_tree_table_opts){
                                        .cursor = &cursor, .label = var_label,
                                        .row_height = 24, .bare = true,
                                    });
                while ((row = cui_tree_table_row(ui)) >= 0) {
                    const fc_dbgui_node *nd = &v.nodes[row];
                    cui_tree_table_name(ui, nd->label, NULL);
                    cui_data_grid_cell_text(ui, nd->value);
                }
                cui_tree_table_events ev = cui_tree_table_end(ui);
                if (ev.expanded >= 0 && ev.expanded < v.node_count)
                    fc_dbgui_toggle_expand(v.nodes[ev.expanded].key);
                if (ev.collapsed >= 0 && ev.collapsed < v.node_count)
                    fc_dbgui_toggle_expand(v.nodes[ev.collapsed].key);
                if (ev.activated >= 0 && ev.activated < v.node_count)
                    fc_dbgui_toggle_expand(v.nodes[ev.activated].key);
            } else {
                cui_muted(ui, alive ? fc_text(UI_DEBUG_WAIT_STOP)
                                    : fc_text(UI_DEBUG_NOT_STARTED));
            }
        }
        cui_split_next(ui);
        /* 右：调用栈 */
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
            cui_text_ex(ui, fc_text(UI_DEBUG_STACK),
                        &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
            if (v.frame_count > 0) {
                cui_scroll(ui, .id = "debug-frames", .width = CUI_FILL, .height = CUI_FILL) {
                    for (int i = 0; i < v.frame_count; i++) {
                        const fc_debug_frame *fr = &v.frames[i];
                        char line[256];
                        snprintf(line, sizeof line, "%s  %s:%d", fr->func,
                                 path_base(fr->file), fr->line);
                        if (cui_list_item_ex(ui, line, &(cui_list_item_opts){
                                .icon = i == v.sel_frame ? CUI_ICON_PLAY : NULL,
                                .selected = i == v.sel_frame }))
                            fc_dbgui_select_frame(fr->level);
                    }
                }
            } else cui_muted(ui, fc_text(UI_DEBUG_WAIT_STOP));
        }
        cui_split_end(ui);
    }
}
