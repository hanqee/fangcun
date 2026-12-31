/* 0103（0005 §十）：GDB/MI 会话状态机。见 debugger.h 约定说明。
   无 malloc；每 tick 一次 pump 推进；命令按令牌串行发送。 */
#include "debugger.h"
#include "log.h"
#include <ctype.h>
#include <string.h>
#include <stdio.h>

enum {
    CMD_GENERIC = 0,
    CMD_BREAK,
    CMD_DELETE,
    CMD_EXEC,   /* -exec-run / -exec-continue / -exec-next / -exec-step */
    CMD_FRAMES,
    CMD_LOCALS,
    CMD_EXIT,
    CMD_VARCREATE,
    CMD_VARCHILDREN,
    CMD_EVAL
};

static int phase_live(fc_debug_phase p) {
    return p == FC_DBG_STARTING || p == FC_DBG_READY ||
           p == FC_DBG_RUNNING || p == FC_DBG_STOPPED;
}

static fc_result dbg_enqueue(fc_debug_session *s, const char *cmd, int kind) {
    if (!phase_live(s->st.phase)) return FC_INVALID;
    if (s->q_len >= FC_DBG_CMDQ) return FC_CONFLICT;
    if (strlen(cmd) + 2 > FC_DBG_CMD_CAP) return FC_TOO_LARGE; /* 预留 '\n' 与 NUL */
    int tail = (s->q_head + s->q_len) % FC_DBG_CMDQ;
    snprintf(s->q[tail].cmd, FC_DBG_CMD_CAP, "%s\n", cmd);
    s->q[tail].token = s->next_token++;
    s->q[tail].kind = (unsigned char)kind;
    s->q_len++;
    return FC_OK;
}

static void dbg_set_error(fc_debug_session *s, const char *msg) {
    snprintf(s->st.error_msg, sizeof s->st.error_msg, "%s", msg);
}

/* ~/@ 流文本入环形 console 缓冲：满时保留最新。 */
static void dbg_console(fc_debug_session *s, const fc_mi_record *r,
                        const fc_mi_node *nd) {
    char chunk[512];
    fc_mi_text(r, nd, chunk, sizeof chunk);
    size_t n = strlen(chunk);
    if (!n) return;
    if (n >= (size_t)FC_DBG_CONSOLE_CAP) {
        memcpy(s->st.console, chunk + (n - FC_DBG_CONSOLE_CAP),
               FC_DBG_CONSOLE_CAP);
        s->st.console_len = FC_DBG_CONSOLE_CAP;
        return;
    }
    int free_tail = FC_DBG_CONSOLE_CAP - s->st.console_len;
    if ((int)n > free_tail) {
        int drop = (int)n - free_tail;
        memmove(s->st.console, s->st.console + drop,
                (size_t)(s->st.console_len - drop));
        s->st.console_len -= drop;
    }
    memcpy(s->st.console + s->st.console_len, chunk, n);
    s->st.console_len += (int)n;
}

/* UI 以工作区全路径下断点，gdb 回执的 file= 常只给基名（fullname 也可能是
   相对路径）：比对先全等，再退到基名＋行号。同名不同目录的极端并发场景按
   旧条目优先，与 debug_ui 侧的合并口径一致。 */
static const char *dbg_path_base(const char *p) {
    const char *s = strrchr(p, '/'), *b = strrchr(p, '\\');
    if (b && (!s || b > s)) s = b;
    return s ? s + 1 : p;
}

static int dbg_file_same(const char *a, const char *b) {
    if (!strcmp(a, b)) return 1;
    return !strcmp(dbg_path_base(a), dbg_path_base(b));
}

/* 按 file:line 主键 upsert 断点表。number<0 表示登记 pending。
   命中既有条目（含基名等价）时保留本地登记的文件写法。 */
static void dbg_bkpt_upsert(fc_debug_session *s, const char *file, int line,
                            int number, int pending) {
    for (int i = 0; i < s->st.bkpt_count; i++) {
        fc_debug_bkpt *b = &s->st.bkpts[i];
        if (b->line == line && dbg_file_same(b->file, file)) {
            if (number >= 0) b->number = number;
            b->pending = (unsigned char)pending;
            return;
        }
    }
    if (s->st.bkpt_count >= FC_DBG_MAX_BKPTS) return;
    fc_debug_bkpt *b = &s->st.bkpts[s->st.bkpt_count++];
    snprintf(b->file, sizeof b->file, "%s", file);
    b->line = line;
    b->number = number;
    b->pending = (unsigned char)pending;
}

static void dbg_bkpt_remove_number(fc_debug_session *s, int number) {
    for (int i = 0; i < s->st.bkpt_count; i++) {
        if (s->st.bkpts[i].number == number) {
            memmove(&s->st.bkpts[i], &s->st.bkpts[i + 1],
                    (size_t)(s->st.bkpt_count - i - 1) *
                        sizeof(fc_debug_bkpt));
            s->st.bkpt_count--;
            return;
        }
    }
}

static void dbg_field_text(const fc_mi_record *r, const fc_mi_node *o,
                           const char *key, char *dst, size_t cap) {
    fc_mi_text(r, fc_mi_find(r, o, key), dst, cap);
}

/* =breakpoint-created / -modified / ^done 的 bkpt= 元组回填 */
static void dbg_apply_bkpt_tuple(fc_debug_session *s, const fc_mi_record *r,
                                 const fc_mi_node *bkpt) {
    char file[FC_DBG_FILE_CAP] = "";
    /* 绝对路径优先：UI 以 workspace 下的全路径下断点，gdb 的 file= 往往只
       给基名，fullname= 才是能对上的那份。无 fullname 时退回 file=。 */
    dbg_field_text(r, bkpt, "fullname", file, sizeof file);
    if (!file[0]) dbg_field_text(r, bkpt, "file", file, sizeof file);
    if (!file[0]) return; /* 函数断点等：本批不回填 */
    int number = fc_mi_number(r, fc_mi_find(r, bkpt, "number"), -1);
    int line = fc_mi_number(r, fc_mi_find(r, bkpt, "line"), 0);
    const fc_mi_node *pd = fc_mi_find(r, bkpt, "pending");
    int pending = 0;
    if (pd) {
        char t[16];
        fc_mi_text(r, pd, t, sizeof t);
        pending = !strcmp(t, "true");
    }
    dbg_bkpt_upsert(s, file, line, number, pending);
}

/* ^done,stack=[frame={…},…] → st.frames */
static void dbg_apply_stack(fc_debug_session *s, const fc_mi_record *r,
                            const fc_mi_node *stack) {
    s->st.frame_count = 0;
    for (const fc_mi_node *el = fc_mi_first_child(r, stack); el;
         el = fc_mi_next_sibling(r, el)) {
        const fc_mi_node *f = fc_mi_find(r, el, "frame");
        if (!f) f = el; /* [frame={…}] 与 [{…}] 两种形态都收 */
        if (s->st.frame_count >= FC_DBG_MAX_FRAMES) break;
        fc_debug_frame *fr = &s->st.frames[s->st.frame_count++];
        fr->level = fc_mi_number(r, fc_mi_find(r, f, "level"),
                                 s->st.frame_count - 1);
        dbg_field_text(r, f, "func", fr->func, sizeof fr->func);
        dbg_field_text(r, f, "file", fr->file, sizeof fr->file);
        fr->line = fc_mi_number(r, fc_mi_find(r, f, "line"), 0);
    }
}

/* ^done,variables=[{name=…,value=…,type=…}] → st.vars */
static void dbg_apply_vars(fc_debug_session *s, const fc_mi_record *r,
                           const fc_mi_node *vars) {
    s->st.var_count = 0;
    s->st.varo_count = 0; /* 新一批局部变量：旧 varobj 行全部作废 */
    for (const fc_mi_node *el = fc_mi_first_child(r, vars); el;
         el = fc_mi_next_sibling(r, el)) {
        const fc_mi_node *v = el; /* 元素即 {name=…,value=…,type=…} 元组 */
        if (s->st.var_count >= FC_DBG_MAX_VARS) break;
        fc_debug_var *va = &s->st.vars[s->st.var_count++];
        dbg_field_text(r, v, "name", va->name, sizeof va->name);
        dbg_field_text(r, v, "type", va->type, sizeof va->type);
        dbg_field_text(r, v, "value", va->value, sizeof va->value);
    }
}

/* varobj 表按 name 主键 upsert；满表丢弃新行（UI 侧以现有行渲染）。 */
static fc_debug_varobj *dbg_varo_slot(fc_debug_session *s, const char *name) {
    for (int i = 0; i < s->st.varo_count; i++)
        if (!strcmp(s->st.varos[i].name, name)) return &s->st.varos[i];
    if (s->st.varo_count >= FC_DBG_MAX_VAROS) return NULL;
    fc_debug_varobj *v = &s->st.varos[s->st.varo_count++];
    memset(v, 0, sizeof *v);
    snprintf(v->name, sizeof v->name, "%s", name);
    v->numchild = -1;
    return v;
}

static void dbg_varo_apply(fc_debug_session *s, const fc_mi_record *r,
                           const fc_mi_node *o) {
    char name[FC_DBG_VARO_NAME] = "";
    dbg_field_text(r, o, "name", name, sizeof name);
    if (!name[0]) return;
    fc_debug_varobj *v = dbg_varo_slot(s, name);
    if (!v) return;
    dbg_field_text(r, o, "type", v->type, sizeof v->type);
    dbg_field_text(r, o, "value", v->value, sizeof v->value);
    int nc = fc_mi_number(r, fc_mi_find(r, o, "numchild"), -1);
    if (nc >= 0) v->numchild = nc;
}

static void dbg_dispatch(fc_debug_session *s, const fc_mi_record *r) {
    const fc_mi_node *root = r->root >= 0 ? &r->nodes[r->root] : NULL;

    switch (r->cls) {
        case FC_MI_PROMPT:
            if (s->st.phase == FC_DBG_STARTING) s->st.phase = FC_DBG_READY;
            return;
        case FC_MI_CONSOLE:
        case FC_MI_TARGET:
            if (root) dbg_console(s, r, root);
            return;
        case FC_MI_STATUS:
            return; /* +running/+done/+exit：本批由结果与执行记录覆盖 */
        case FC_MI_RESULT: {
            if (r->token != s->out_token) return;
            int kind = s->out_kind;
            s->out_token = -1;
            s->out_kind = -1;
            s->st.cmd_done++;
            if (r->res == FC_MI_R_ERROR) {
                if (kind == CMD_EVAL) s->st.eval_state = 3;
                if (root) dbg_field_text(r, root, "msg", s->st.error_msg,
                                         sizeof s->st.error_msg);
                /* 0111（0005 §10.4）：无调试信息产物上设断点必须显式提示，
                   不得静默失效；状态置位后会话期间持续显示。 */
                if (kind == CMD_BREAK && s->st.error_msg[0] &&
                    strstr(s->st.error_msg, "No symbol table"))
                    s->st.no_symbols = 1;
                return;
            }
            if (r->res == FC_MI_R_RUNNING) {
                s->st.phase = FC_DBG_RUNNING;
                return;
            }
            /* ^done */
            if (kind == CMD_EXIT) {
                s->st.phase = FC_DBG_EXITED;
                return;
            }
            if (kind == CMD_FRAMES && root) {
                const fc_mi_node *st = fc_mi_find(r, root, "stack");
                if (st) dbg_apply_stack(s, r, st);
            } else if (kind == CMD_LOCALS && root) {
                const fc_mi_node *vs = fc_mi_find(r, root, "variables");
                if (vs) dbg_apply_vars(s, r, vs);
            } else if (kind == CMD_BREAK && root) {
                const fc_mi_node *bk = fc_mi_find(r, root, "bkpt");
                if (bk) dbg_apply_bkpt_tuple(s, r, bk);
            } else if (kind == CMD_VARCREATE && root) {
                dbg_varo_apply(s, r, root);
            } else if (kind == CMD_VARCHILDREN && root) {
                if (fc_mi_find(r, root, "name")) {
                    dbg_varo_apply(s, r, root); /* 结果自带父名 */
                } else {
                    int nc = fc_mi_number(r, fc_mi_find(r, root, "numchild"),
                                          -1);
                    if (nc >= 0 && s->varo_focus[0]) {
                        fc_debug_varobj *pv =
                            dbg_varo_slot(s, s->varo_focus);
                        if (pv) pv->numchild = nc;
                    }
                }
                const fc_mi_node *ch = fc_mi_find(r, root, "children");
                if (ch) {
                    for (const fc_mi_node *el = fc_mi_first_child(r, ch); el;
                         el = fc_mi_next_sibling(r, el)) {
                        const fc_mi_node *c = fc_mi_find(r, el, "child");
                        dbg_varo_apply(s, r, c ? c : el);
                    }
                }
            } else if (kind == CMD_EVAL && root) {
                dbg_field_text(r, root, "value", s->st.eval_value,
                               sizeof s->st.eval_value);
                s->st.eval_state = 2;
            }
            return;
        }
        case FC_MI_EXEC: {
            if (!root) return;
            if (!strcmp(root->key, "stopped")) {
                dbg_field_text(r, root, "reason", s->st.stop_reason,
                               sizeof s->st.stop_reason);
                s->st.stop_bkpt =
                    fc_mi_number(r, fc_mi_find(r, root, "bkpt"), -1);
                if (s->out_kind == CMD_EXEC) {
                    s->out_token = -1; /* 异步模式：停止即该命令终结 */
                    s->out_kind = -1;
                    s->st.cmd_done++;
                }
                const fc_mi_node *fr = fc_mi_find(r, root, "frame");
                s->st.frame_count = 0;
                s->st.var_count = 0;
                s->st.varo_count = 0; /* 新停止点：varobj 快照作废 */
                if (fr) {
                    fc_debug_frame *top = &s->st.frames[0];
                    s->st.frame_count = 1;
                    top->level = fc_mi_number(r, fc_mi_find(r, fr, "level"), 0);
                    dbg_field_text(r, fr, "func", top->func,
                                   sizeof top->func);
                    dbg_field_text(r, fr, "file", top->file,
                                   sizeof top->file);
                    top->line = fc_mi_number(r, fc_mi_find(r, fr, "line"), 0);
                }
                s->st.phase = FC_DBG_STOPPED;
            } else if (!strcmp(root->key, "running")) {
                if (s->out_kind == CMD_EXEC) {
                    s->out_token = -1;
                    s->out_kind = -1;
                    s->st.cmd_done++;
                }
                s->st.phase = FC_DBG_RUNNING;
                s->st.frame_count = 0;
                s->st.var_count = 0;
                s->st.varo_count = 0;
            }
            return;
        }
        case FC_MI_NOTIFY: {
            if (!root) return;
            if (!strcmp(root->key, "breakpoint-created") ||
                !strcmp(root->key, "breakpoint-modified")) {
                const fc_mi_node *bk = fc_mi_find(r, root, "bkpt");
                if (bk) dbg_apply_bkpt_tuple(s, r, bk);
            } else if (!strcmp(root->key, "breakpoint-deleted")) {
                int id = fc_mi_number(r, fc_mi_find(r, root, "id"), -1);
                if (id < 0) {
                    const fc_mi_node *bk = fc_mi_find(r, root, "bkpt");
                    if (bk)
                        id = fc_mi_number(r, fc_mi_find(r, bk, "number"), -1);
                }
                if (id >= 0) dbg_bkpt_remove_number(s, id);
            }
            return;
        }
        default:
            return;
    }
}

static void dbg_flush(fc_debug_session *s) {
    if (s->out_token >= 0 || s->q_len <= 0 || !s->proc) return;
    fc_debug_cmd *c = &s->q[s->q_head];
    /* MI 客户端约定：命令前加令牌号，结果按号回填匹配。
       192+16 的出帧缓冲必容得下 10 位令牌＋整条命令＋'\n'。 */
    char outb[FC_DBG_CMD_CAP + 16];
    int total = snprintf(outb, sizeof outb, "%d %s", c->token, c->cmd);
    if (total < 0 || total >= (int)sizeof outb) total = (int)strlen(c->cmd);
    int w = fc_proc_write(s->proc, outb + s->send_off,
                          (size_t)(total - s->send_off));
    if (w < 0) {
        dbg_set_error(s, "gdb stdin closed");
        s->st.phase = s->killed ? FC_DBG_EXITED : FC_DBG_FAILED;
        return;
    }
    if (w == 0) return;
    s->send_off += w;
    if (s->send_off >= total) {
        s->out_token = c->token;
        s->out_kind = c->kind;
        s->q_head = (s->q_head + 1) % FC_DBG_CMDQ;
        s->q_len--;
        s->send_off = 0;
    }
}

void fc_debug_pump(fc_debug_session *s) {
    if (!s->proc) return;

    char tmp[FC_MI_MAX_LINE];
    size_t n = fc_proc_read(s->proc, 0, tmp, sizeof tmp);
    if (n > 0 && s->stream_len + n + 1 <= sizeof s->stream) {
        memcpy(s->stream + s->stream_len, tmp, n);
        s->stream_len += n;
    } else if (n > 0) {
        /* 罕见：整段丢弃防粘连超限。0117（批次 D6）：留痕可见——
           丢段无痕时表现为"断点不响应且回执缺失"，无从诊断。 */
        FC_LOGW("dbg", "stream chunk dropped: %zu bytes pending %zu",
                n, s->stream_len);
        s->stream_len = 0;
    }

    for (;;) {
        size_t consumed = 0;
        fc_mi_record rec;
        fc_mi_frame f = fc_mi_frame_next(s->stream, s->stream_len, &consumed,
                                         &rec);
        if (f == FC_MI_OVERFLOW ||
            (f == FC_MI_NEED_MORE && consumed == s->stream_len &&
             s->stream_len > FC_MI_MAX_LINE)) {
            /* 单行超限：整段重来。0117（批次 D6）：同前留痕。 */
            FC_LOGW("dbg", "mi line over %d bytes dropped: %zu buffered",
                    FC_MI_MAX_LINE, s->stream_len);
            s->stream_len = 0;
            break;
        }
        if (consumed > 0) {
            memmove(s->stream, s->stream + consumed, s->stream_len - consumed);
            s->stream_len -= consumed;
        }
        if (f == FC_MI_NEED_MORE) break;
        dbg_dispatch(s, &rec);
    }

    dbg_flush(s);

    int code = -1;
    int dead = fc_proc_poll(s->proc, &code);
    if (dead && phase_live(s->st.phase)) {
        if (code == 127) {
            dbg_set_error(s, "gdb executable not found");
            s->st.phase = FC_DBG_FAILED;
        } else if (s->killed || code == 0) {
            s->st.phase = FC_DBG_EXITED;
        } else {
            dbg_set_error(s, "gdb exited unexpectedly");
            s->st.phase = FC_DBG_FAILED;
        }
    }
}

fc_result fc_debug_start(fc_debug_session *s, const char *gdb_path,
                         const char *exe_path, const char *cwd) {
    if (!s || !gdb_path || !gdb_path[0]) return FC_INVALID;
    memset(s, 0, sizeof *s);
    s->out_token = -1;
    s->out_kind = -1;
    s->st.stop_bkpt = -1;
    s->st.phase = FC_DBG_STARTING;

    char *argv[5];
    int argc = 0;
    argv[argc++] = (char *)gdb_path;
    argv[argc++] = (char *)"--interpreter=mi2";
    argv[argc++] = (char *)"-q";
    if (exe_path && exe_path[0]) argv[argc++] = (char *)exe_path;
    argv[argc] = NULL;

    int tool_missing = 0;
    fc_proc *p = NULL;
    fc_result r = fc_proc_spawn(gdb_path, argv, cwd, NULL, &tool_missing, &p);
    if (r != FC_OK || !p || tool_missing) {
        if (p) fc_proc_free(p);
        dbg_set_error(s, "cannot start gdb");
        s->st.phase = FC_DBG_FAILED;
        return tool_missing ? FC_TOOL_MISSING : FC_IO;
    }
    s->proc = p;
    s->next_token = 1;
    return FC_OK;
}

fc_result fc_debug_breakpoint(fc_debug_session *s, const char *file, int line) {
    if (!file || !file[0] || line <= 0) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    snprintf(cmd, sizeof cmd, "-break-insert %s:%d", file, line);
    fc_result r = dbg_enqueue(s, cmd, CMD_BREAK);
    if (r == FC_OK) dbg_bkpt_upsert(s, file, line, -1, 1);
    return r;
}

fc_result fc_debug_delete_breakpoint(fc_debug_session *s, const char *file,
                                     int line) {
    int idx = -1, number = -1;
    for (int i = 0; i < s->st.bkpt_count; i++) {
        if (s->st.bkpts[i].line == line &&
            dbg_file_same(s->st.bkpts[i].file, file)) {
            idx = i;
            number = s->st.bkpts[i].number;
            break;
        }
    }
    if (idx < 0) return FC_INVALID;
    if (number < 0) { /* 尚未注册到 gdb：本地直接移除 */
        memmove(&s->st.bkpts[idx], &s->st.bkpts[idx + 1],
                (size_t)(s->st.bkpt_count - idx - 1) *
                    sizeof(fc_debug_bkpt));
        s->st.bkpt_count--;
        return FC_OK;
    }
    char cmd[FC_DBG_CMD_CAP];
    snprintf(cmd, sizeof cmd, "-break-delete %d", number);
    return dbg_enqueue(s, cmd, CMD_DELETE);
}

fc_result fc_debug_run(fc_debug_session *s) {
    return dbg_enqueue(s, "-exec-run", CMD_EXEC);
}
fc_result fc_debug_continue(fc_debug_session *s) {
    return dbg_enqueue(s, "-exec-continue", CMD_EXEC);
}
fc_result fc_debug_step_over(fc_debug_session *s) {
    return dbg_enqueue(s, "-exec-next", CMD_EXEC);
}
fc_result fc_debug_step_into(fc_debug_session *s) {
    return dbg_enqueue(s, "-exec-step", CMD_EXEC);
}
fc_result fc_debug_refresh_stack(fc_debug_session *s) {
    return dbg_enqueue(s, "-stack-list-frames", CMD_FRAMES);
}
fc_result fc_debug_refresh_locals(fc_debug_session *s, int frame) {
    if (frame < 0 || frame >= FC_DBG_MAX_FRAMES) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    snprintf(cmd, sizeof cmd,
             "-stack-list-variables --thread 1 --frame %d --simple-values",
             frame);
    return dbg_enqueue(s, cmd, CMD_LOCALS);
}

/* varobj 名：字母数字下划线点横杠（子节点形如 "v0._M_impl"）。 */
static int varo_name_ok(const char *n) {
    if (!n || !n[0] || strlen(n) >= FC_DBG_VARO_NAME) return 0;
    for (const char *p = n; *p; p++)
        if (!isalnum((unsigned char)*p) && *p != '_' && *p != '.' && *p != '-')
            return 0;
    return 1;
}

/* 表达式整体加引号送出，故内容不得含引号/反斜杠/控制字符。 */
static int varo_exp_ok(const char *e) {
    if (!e || !e[0]) return 0;
    for (const char *p = e; *p; p++)
        if (*p == '"' || *p == '\\' || (unsigned char)*p < 32) return 0;
    return strlen(e) < FC_DBG_CMD_CAP;
}

fc_result fc_debug_var_create(fc_debug_session *s, const char *name,
                              const char *exp) {
    if (!varo_name_ok(name) || !varo_exp_ok(exp)) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    int l = snprintf(cmd, sizeof cmd, "-var-create %s auto \"%s\"", name, exp);
    if (l < 0 || l >= (int)sizeof cmd) return FC_TOO_LARGE;
    return dbg_enqueue(s, cmd, CMD_VARCREATE);
}

fc_result fc_debug_var_children(fc_debug_session *s, const char *name) {
    if (!varo_name_ok(name)) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    int l = snprintf(cmd, sizeof cmd, "-var-list-children --all-values %s",
                     name);
    if (l < 0 || l >= (int)sizeof cmd) return FC_TOO_LARGE;
    fc_result r = dbg_enqueue(s, cmd, CMD_VARCHILDREN);
    if (r == FC_OK)
        snprintf(s->varo_focus, sizeof s->varo_focus, "%s", name);
    return r;
}

fc_result fc_debug_var_delete(fc_debug_session *s, const char *name) {
    if (!varo_name_ok(name)) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    int l = snprintf(cmd, sizeof cmd, "-var-delete %s", name);
    if (l < 0 || l >= (int)sizeof cmd) return FC_TOO_LARGE;
    /* 本地级联：name 自身与 "name." 后代行一并移走，结果不依赖 ^done */
    size_t nl = strlen(name);
    int w = 0;
    for (int i = 0; i < s->st.varo_count; i++) {
        const char *rn = s->st.varos[i].name;
        if (strlen(rn) >= nl && !strncmp(rn, name, nl) &&
            (rn[nl] == '\0' || rn[nl] == '.'))
            continue;
        if (w != i) s->st.varos[w] = s->st.varos[i];
        w++;
    }
    s->st.varo_count = w;
    return dbg_enqueue(s, cmd, CMD_GENERIC);
}

fc_result fc_debug_eval(fc_debug_session *s, const char *expr) {
    if (!varo_exp_ok(expr)) return FC_INVALID;
    char cmd[FC_DBG_CMD_CAP];
    int l = snprintf(cmd, sizeof cmd, "-data-evaluate-expression \"%s\"",
                     expr);
    if (l < 0 || l >= (int)sizeof cmd) return FC_TOO_LARGE;
    fc_result r = dbg_enqueue(s, cmd, CMD_EVAL);
    if (r == FC_OK) s->st.eval_state = 1;
    return r;
}

void fc_debug_terminate(fc_debug_session *s) {
    if (!s->proc) return;
    if (!phase_live(s->st.phase)) {
        fc_debug_kill(s);
        return;
    }
    s->killed = 1;
    if (dbg_enqueue(s, "-gdb-exit", CMD_EXIT) != FC_OK) fc_debug_kill(s);
}

void fc_debug_kill(fc_debug_session *s) {
    if (s->proc) {
        s->killed = 1;
        fc_proc_kill(s->proc);
        if (phase_live(s->st.phase)) {
            s->st.phase = FC_DBG_EXITED;
            s->out_token = -1;
            s->q_len = 0;
            s->send_off = 0;
        }
    }
}

void fc_debug_close(fc_debug_session *s) {
    if (!s) return;
    fc_proc_free(s->proc); /* NULL 安全；内部 kill-if-running */
    memset(s, 0, sizeof *s);
    s->out_token = -1;
    s->out_kind = -1;
}
