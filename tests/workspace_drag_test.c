/* Workspace tree drag-and-drop move: a real CUI drag moves a file into a
   folder on disk (tabs/workspace.json/tree follow), a name conflict reports
   UI_WS_ERR_EXISTS without moving, drops refused by can_drop (edges, file
   targets) do nothing, and a directory dropped into its own subtree reports
   UI_WS_ERR_INTO_SELF. Includes the real CUI frame; includes cui.c, so do
   not link build/cui.o.
   Compile (macOS, after make):
   clang -std=c99 -O2 -Wall -Wextra -Ithird_party/cui -Ithird_party/cjson \
     -c tests/workspace_drag_test.c -o build/workspace_drag_test.o
   clang build/workspace_drag_test.o build/single_file.o build/process.o \
     build/log.o build/project.o build/ui_settings.o build/font_support.o \
     build/shortcuts.o build/toolchain.o build/git.o build/agent_adam.o \
     build/adam/*.o build/workspace_state.o build/workspace_files.o \
     build/cJSON.o build/i18n.o build/i18n_zh.o build/i18n_en.o \
     -o build/workspace_drag_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -framework Foundation \
     -framework AVFoundation -framework CoreAudio -framework AudioToolbox \
     -framework Security -framework SystemConfiguration -liconv -lz -pthread
   Run: build/workspace_drag_test <临时目录> */
#define _DARWIN_C_SOURCE
#define CUI_NO_APP
#include "../third_party/cui/cui.c"
cui_app *cui_app_create(const cui_app_desc *d) { (void)d; return NULL; }
void cui_app_destroy(cui_app *a) { (void)a; }
bool cui_app_file_dialog(cui_app *a, const cui_file_dialog_opts *o, char *p, size_t c) { (void)a; (void)o; (void)p; (void)c; return false; }
void cui_app_follow_system_theme(cui_app *a, bool f) { (void)a; (void)f; }
bool cui_app_frame(cui_app *a) { (void)a; return true; }
void cui_app_quit(cui_app *a) { (void)a; }
void cui_app_set_frame_callback(cui_app *a, void (*fn)(cui_ctx *, void *), void *d) { (void)a; (void)fn; (void)d; }
void cui_app_set_title(cui_app *a, const char *t) { (void)a; (void)t; }
cui_ctx *cui_app_ui(cui_app *a) { (void)a; return NULL; }
#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static cui_ctx *ui;

static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static void make_dir(const char *path) {
    assert(!mkdir(path, 0777) || errno == EEXIST);
}

static bool file_exists(const char *path) {
    struct stat st;
    return !stat(path, &st);
}

static cui_rect tree_rect(const char *text) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, text) && n->rect.w > 0 &&
            n->rect.x >= 0 && n->rect.x < 300.0f) return n->rect;
    }
    assert(0 && "tree label not found");
    cui_rect zero = {0};
    return zero;
}

/* 同名多行（不同深度）：取缩进最小（层级最浅）的那一行。 */
static cui_rect tree_shallowest_rect(const char *text) {
    bool found = false;
    cui_rect best = {0};
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, text) && n->rect.w > 0 &&
            n->rect.x >= 0 && n->rect.x < 300.0f) {
            if (!found || n->rect.x < best.x) { best = n->rect; found = true; }
        }
    }
    assert(found && "tree label not found");
    return best;
}

/* 树表行拖拽：按下源行 → 移动超过 4pt 起动 → 移到目标 → 释放报告落点。
   off 为目标行标签矩形顶端的纵向偏移：行高 26，标签高约 14；行矩形约从
   label.y-6 起，label 中心落在行中部（INSIDE 区），label.y-2 在行顶 25% 内
   （BEFORE 区）。 */
static void drag_row_to(cui_rect src, cui_rect dst, float off) {
    float sx = src.x + src.w * 0.5f, sy = src.y + src.h * 0.5f;
    cui_input_mouse_move(ui, sx, sy);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_move(ui, sx + 12, sy);
    frame();
    cui_input_mouse_move(ui, dst.x + dst.w * 0.5f, dst.y + off);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    for (int i = 0; i < 16; i++) frame();
}

/* 在实体化树里按名字找节点（限定同层唯一的短名）。 */
static int tree_node_by_name(app_state *a, const char *name) {
    for (int i = 0; i < a->ws.ws_node_count; i++)
        if (!strcmp(a->ws.ws_meta[i].name, name)) return i;
    assert(0 && "tree node not found");
    return -1;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char ws[FC_PATH_CAP], alpha[FC_PATH_CAP], drop[FC_PATH_CAP], drop_alpha[FC_PATH_CAP];
    char dup_root[FC_PATH_CAP], in_dir[FC_PATH_CAP], dup_in[FC_PATH_CAP], one[FC_PATH_CAP];
    char self_dir[FC_PATH_CAP], inner_dir[FC_PATH_CAP];
    assert(snprintf(ws, sizeof ws, "%s/ws", argv[1]) < (int)sizeof ws);
    assert(snprintf(alpha, sizeof alpha, "%s/alpha.c", ws) < (int)sizeof alpha);
    assert(snprintf(drop, sizeof drop, "%s/drop 目录", ws) < (int)sizeof drop);
    assert(snprintf(drop_alpha, sizeof drop_alpha, "%s/alpha.c", drop) < (int)sizeof drop_alpha);
    assert(snprintf(dup_root, sizeof dup_root, "%s/dup.c", ws) < (int)sizeof dup_root);
    assert(snprintf(in_dir, sizeof in_dir, "%s/in", ws) < (int)sizeof in_dir);
    assert(snprintf(dup_in, sizeof dup_in, "%s/dup.c", in_dir) < (int)sizeof dup_in);
    assert(snprintf(one, sizeof one, "%s/one.c", ws) < (int)sizeof one);
    assert(snprintf(self_dir, sizeof self_dir, "%s/selfdir", ws) < (int)sizeof self_dir);
    assert(snprintf(inner_dir, sizeof inner_dir, "%s/inner", self_dir) < (int)sizeof inner_dir);
    make_dir(ws);
    make_dir(drop);      /* 目标目录：默认折叠，考察“拖入即展开” */
    make_dir(in_dir);    /* 含同名 dup.c：冲突场景 */
    make_dir(self_dir);
    make_dir(inner_dir);
    write_file(alpha, "int alpha(void) { return 0; }\n");
    write_file(dup_root, "root dup\n");
    write_file(dup_in, "in dup\n");
    write_file(one, "int one(void) { return 1; }\n");

    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    state.prefs.preferences = ui_default_settings();
    state.session.last_message_key = UI_TEXT_COUNT;
    state.ui.sidebar_ratio = 0.22f;
    state.ui.bottom_ratio = 0.32f;
    state.ui.project_panel_visible = true;
    state.ui.agent_panel_visible = false;
    state.ui.git_panel_visible = false;
    state.ui.bottom_visible = false;
    snprintf(state.session.workspace, sizeof state.session.workspace, "%s", ws);
    bool *open_in = folder_open(&state, in_dir);
    bool *open_self = folder_open(&state, self_dir);
    assert(open_in && open_self);
    *open_in = *open_self = true;
    /* 打开 alpha.c 标签页：移动后标签路径应同步重写。 */
    open_path(&state, alpha);
    assert(state.session.count == 1 && state.session.tabs[0]->doc.has_path);
    snprintf(state.session.tabs[0]->doc.text, sizeof state.session.tabs[0]->doc.text, "%s",
             "int alpha(void) { return 7; } /* unsaved */\n");
    state.session.tabs[0]->doc.dirty = 1;
    cui_set_viewport(ui, 1200, 780, 1.0f);
    for (int i = 0; i < 3; i++) frame();

    /* === 拖文件到折叠目录中段：磁盘移动、标签同步、目标展开、成功消息。 === */
    cui_rect tr_drop = tree_rect("drop 目录");
    drag_row_to(tree_rect("alpha.c"), tr_drop, tr_drop.h * 0.5f);
    assert(!file_exists(alpha) && file_exists(drop_alpha));
    char expected[FC_PATH_CAP * 2];
    char msg[FC_PATH_CAP * 2];
    fc_format(expected, sizeof expected, UI_WS_MOVE_DONE, 1);
    snprintf(msg, sizeof msg, "%s", state.session.message);
    assert(!strcmp(msg, expected));
    assert(state.session.last_message_key == UI_WS_MOVE_DONE);
    assert(state.session.count == 1);
    assert(!strcmp(state.session.tabs[0]->doc.path, drop_alpha)); /* 路径重写 */
    assert(state.session.tabs[0]->doc.dirty == 1);                 /* 脏标记保留 */
    assert(!strcmp(state.session.tabs[0]->doc.text, "int alpha(void) { return 7; } /* unsaved */\n"));
    bool *drop_open = folder_open(&state, drop);
    assert(drop_open && *drop_open); /* 落点目录被展开 */
    for (int i = 0; i < 3; i++) frame();
    int saw_alpha = 0, saw_drop = 0;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        /* 只看侧栏树列的文本缩进区（树名从 ~90px 起），排除菜单、状态栏与标签页。 */
        if (!n->text || n->rect.w <= 0 || n->rect.x < 60.0f || n->rect.x >= 250.0f) continue;
        if (!strcmp(n->text, "alpha.c")) saw_alpha++;
        if (!strcmp(n->text, "drop 目录")) saw_drop++;
    }
    assert(saw_alpha == 1 && saw_drop == 1); /* 树重建：根没了，目录里出现 */

    /* === 同名冲突：拖 dup.c 到已有 dup.c 的 in —— 报已存在、两边都原样。 === */
    cui_rect tr_in = tree_rect("in");
    drag_row_to(tree_shallowest_rect("dup.c"), tr_in, tr_in.h * 0.5f);
    assert(!strcmp(state.session.message, T(&state, UI_WS_ERR_EXISTS)));
    assert(file_exists(dup_root) && file_exists(dup_in));
    char root_content[64];
    FILE *chk = fopen(dup_in, "rb");
    assert(chk);
    size_t cn = fread(root_content, 1, sizeof root_content - 1, chk);
    root_content[cn] = 0;
    fclose(chk);
    assert(!strcmp(root_content, "in dup\n"));

    /* === can_drop 拒绝：文件行只有前后缘，拖 one.c 到文件上无任何移动。 === */
    cui_rect tr_dup = tree_rect("dup.c");
    drag_row_to(tree_rect("one.c"), tr_dup, tr_dup.h * 0.5f);
    assert(file_exists(one) && file_exists(dup_root));
    assert(state.session.last_message_key != UI_WS_MOVE_DONE);

    /* === 边缘落点：目录行的上缘 BEFORE 同样被拒绝（只做移入）。 === */
    cui_rect tr_edge = tree_rect("in");
    drag_row_to(tree_rect("one.c"), tr_edge, -2.0f); /* 行顶 BEFORE 区 */
    assert(file_exists(one));

    /* === 目录移入自身子目录：CUI 树本身拦得住可见子孙；对 drop 处理直接兜底。 === */
    int node_self = tree_node_by_name(&state, "selfdir");
    int node_inner = tree_node_by_name(&state, "inner");
    assert(state.ws.ws_meta[node_self].is_dir && state.ws.ws_meta[node_inner].is_dir);
    int dropped[] = { node_self };
    cui_tree_table_events ev = {0};
    ev.dropped = dropped;
    ev.drop_count = 1;
    ev.drop_target = node_inner;
    ev.drop_where = CUI_TREE_DROP_INSIDE;
    ws_tree_handle_drop(&state, &ev);
    assert(!strcmp(state.session.message, T(&state, UI_WS_ERR_INTO_SELF)));
    assert(file_exists(self_dir) && file_exists(inner_dir));
    assert(state.session.last_message_key == UI_WS_ERR_INTO_SELF);

    /* 无效落点：目标越界或计数为 0 一律忽略。 */
    ev.drop_target = state.ws.ws_node_count + 5;
    ws_tree_handle_drop(&state, &ev);
    ev.drop_target = node_inner;
    ev.drop_count = 0;
    ws_tree_handle_drop(&state, &ev);
    assert(!strcmp(state.session.message, T(&state, UI_WS_ERR_INTO_SELF)));

    cui_destroy(ui);
    puts("PASS: workspace tree drag moves files into folders with tab/tree/state sync, reports conflicts and into-self refusals, and can_drop refuses edges and file targets");
    return 0;
}
