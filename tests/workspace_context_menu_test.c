/* Workspace tree context menu: file/directory/root menus, right click does not
   open or fold nodes, copy path, reveal via a fake open script, refresh,
   duplicate names at different paths, root fold and root close-folder.
   Stage 2: create file/folder with live validation and conflict blocking,
   rename preserving content/dirty/tab/folder/git state, recursive delete with
   affected-tab and dirty confirmation, workspace.json sync and dirty
   close-folder confirmation.
   Includes the real CUI frame so actions travel the app's own input path.
   Compile (macOS, after make; includes cui.c, so do not link build/cui.o):
   clang -std=c99 -O2 -Wall -Wextra -Ithird_party/cui -Ithird_party/cjson \
     -c tests/workspace_context_menu_test.c -o build/workspace_context_menu_test.o
   clang build/workspace_context_menu_test.o build/single_file.o build/process.o \
     build/log.o build/project.o build/ui_settings.o build/font_support.o \
     build/shortcuts.o build/toolchain.o build/git.o build/agent.o \
     build/workspace_state.o build/workspace_files.o build/cJSON.o \
     -o build/workspace_context_menu_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -liconv -pthread
   Run: build/workspace_context_menu_test <临时目录> */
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
static char clipboard[FC_PATH_CAP];

static void clip_set(void *user, const char *utf8) {
    (void)user;
    snprintf(clipboard, sizeof clipboard, "%s", utf8 ? utf8 : "");
}
static const char *clip_get(void *user) { (void)user; return clipboard; }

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

static void write_open_script(const char *bin) {
    char path[FC_PATH_CAP];
    assert(snprintf(path, sizeof path, "%s/open", bin) < (int)sizeof path);
    write_file(path, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$FC_OPEN_LOG\"\nexit 0\n");
    assert(!chmod(path, 0755));
    assert(snprintf(path, sizeof path, "%s/xdg-open", bin) < (int)sizeof path);
    write_file(path, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$FC_OPEN_LOG\"\nexit 0\n");
    assert(!chmod(path, 0755));
}

static void read_all(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = fread(out, 1, cap - 1, f);
    out[n] = 0;
    assert(!ferror(f));
    fclose(f);
}

static void click_rect(cui_rect r) {
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    /* Let popup open/exit springs settle before the next assertion. */
    for (int i = 0; i < 16; i++) frame();
}

static void right_click_rect(cui_rect r) {
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, false);
    frame();
    for (int i = 0; i < 16; i++) frame();
}

/* 树表语义的双击：两次 press/release 间隔两帧（远小于双击时限）。 */
static void double_click_rect(cui_rect r) {
    cui_input_mouse_move(ui, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    for (int i = 0; i < 16; i++) frame();
}

static bool has_label(const char *text) {
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, text) &&
            ui->nodes[i].rect.w > 0 && ui->nodes[i].rect.h > 0) return true;
    return false;
}

static cui_rect menu_label_rect(const char *text) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, text) && n->rect.w > 0 && n->rect.h > 0)
            return n->rect;
    }
    assert(0 && "menu label not found");
    cui_rect zero = {0};
    return zero;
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

static void choose_menu(const char *text) { click_rect(menu_label_rect(text)); }

static void press_key(cui_key key, int mods) {
    cui_input_key(ui, key, true, mods);
    frame();
    cui_input_key(ui, key, false, 0);
    if (mods) cui_input_key(ui, CUI_KEY_NONE, false, 0); /* clear sticky modifiers */
    frame();
    /* Let dialog open/close springs settle before the next mouse action. */
    for (int i = 0; i < 18; i++) frame();
}

static void type_text(const char *text) {
    cui_input_text(ui, text);
    frame();
    frame();
}

static void replace_text(const char *text) {
    press_key(CUI_KEY_A, CUI_MOD_PRIMARY);
    type_text(text);
    frame();
}

static cui_rect bottom_label_rect(const char *text) {
    bool found = false;
    cui_rect best = {0};
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, text) && n->rect.w > 0 && n->rect.h > 0) {
            if (!found || n->rect.y > best.y) { best = n->rect; found = true; }
        }
    }
    assert(found && "label not found");
    return best;
}

static bool file_exists(const char *path) {
    struct stat st;
    return !stat(path, &st);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char ws[FC_PATH_CAP], src[FC_PATH_CAP], deep[FC_PATH_CAP], a[FC_PATH_CAP], b[FC_PATH_CAP];
    char cjk[FC_PATH_CAP], alpha[FC_PATH_CAP], beta[FC_PATH_CAP], util_a[FC_PATH_CAP];
    char util_b[FC_PATH_CAP], cjk_file[FC_PATH_CAP], stale[FC_PATH_CAP], ghost[FC_PATH_CAP];
    char bin[FC_PATH_CAP], empty[FC_PATH_CAP], log[FC_PATH_CAP];
    assert(snprintf(ws, sizeof ws, "%s/ws", argv[1]) < (int)sizeof ws);
    assert(snprintf(src, sizeof src, "%s/src", ws) < (int)sizeof src);
    assert(snprintf(deep, sizeof deep, "%s/deep", src) < (int)sizeof deep);
    assert(snprintf(a, sizeof a, "%s/a", ws) < (int)sizeof a);
    assert(snprintf(b, sizeof b, "%s/b", ws) < (int)sizeof b);
    assert(snprintf(cjk, sizeof cjk, "%s/中文 目录", ws) < (int)sizeof cjk);
    assert(snprintf(alpha, sizeof alpha, "%s/alpha.c", ws) < (int)sizeof alpha);
    assert(snprintf(beta, sizeof beta, "%s/beta.c", src) < (int)sizeof beta);
    assert(snprintf(util_a, sizeof util_a, "%s/util.c", a) < (int)sizeof util_a);
    assert(snprintf(util_b, sizeof util_b, "%s/util.c", b) < (int)sizeof util_b);
    assert(snprintf(cjk_file, sizeof cjk_file, "%s/文件.c", cjk) < (int)sizeof cjk_file);
    assert(snprintf(stale, sizeof stale, "%s/stale", src) < (int)sizeof stale);
    assert(snprintf(ghost, sizeof ghost, "%s/ghost", ws) < (int)sizeof ghost);
    assert(snprintf(bin, sizeof bin, "%s/bin", argv[1]) < (int)sizeof bin);
    assert(snprintf(empty, sizeof empty, "%s/empty", argv[1]) < (int)sizeof empty);
    assert(snprintf(log, sizeof log, "%s/open.log", argv[1]) < (int)sizeof log);
    make_dir(ws);
    make_dir(src);
    make_dir(deep);
    make_dir(a);
    make_dir(b);
    make_dir(cjk);
    make_dir(bin);
    make_dir(empty);
    write_file(alpha, "int alpha(void) { return 0; }\n");
    write_file(beta, "int beta(void) { return 2; }\n");
    write_file(util_a, "int ua(void) { return 3; }\n");
    write_file(util_b, "int ub(void) { return 4; }\n");
    write_file(cjk_file, "int cjk(void) { return 5; }\n");
    write_open_script(bin);

    char old_path[FC_PATH_CAP] = "";
    const char *env_path = getenv("PATH");
    if (env_path) snprintf(old_path, sizeof old_path, "%s", env_path);
    char path_env[FC_PATH_CAP * 2];
    assert(snprintf(path_env, sizeof path_env, "%s:%s", bin, old_path) < (int)sizeof path_env);
    assert(!setenv("PATH", path_env, 1));
    assert(!setenv("FC_OPEN_LOG", log, 1));

    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    cui_platform_iface platform = {0};
    platform.set_clipboard = clip_set;
    platform.get_clipboard = clip_get;
    cui_set_platform(ui, &platform);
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
    bool *open_src = folder_open(&state, src);
    bool *open_a = folder_open(&state, a);
    bool *open_b = folder_open(&state, b);
    assert(open_src && open_a && open_b);
    *open_src = *open_a = *open_b = true;
    cui_set_viewport(ui, 1200, 780, 1.0f);
    for (int i = 0; i < 3; i++) frame();

    /* === File node: right click opens a menu without opening the file. === */
    cui_rect alpha_row = tree_rect("alpha.c");
    right_click_rect(alpha_row);
    assert(has_label(T(&state, UI_WS_CTX_OPEN)));
    assert(has_label(T(&state, UI_WS_CTX_COPY_PATH)));
    assert(has_label(T(&state, UI_WS_CTX_COPY_PATH_REL)));
    assert(has_label(T(&state, UI_WS_CTX_REVEAL)));
    assert(has_label(T(&state, UI_WS_CTX_RENAME)));
    assert(has_label(T(&state, UI_WS_CTX_DELETE)));
    assert(!has_label(T(&state, UI_WS_CTX_REFRESH)));
    assert(state.session.count == 0); /* right click must not open a tab */

    choose_menu(T(&state, UI_WS_CTX_COPY_PATH));
    assert(!strcmp(clipboard, alpha));
    assert(!strcmp(state.session.message, T(&state, UI_WS_PATH_COPIED)));
    assert(!has_label(T(&state, UI_WS_CTX_COPY_PATH))); /* menu closed */
    assert(state.session.count == 0);

    /* 相对路径以项目主目录为根。 */
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_COPY_PATH_REL));
    assert(!strcmp(clipboard, "alpha.c"));
    assert(state.session.count == 0);

    /* Reveal failure (helper missing) surfaces a readable status message. */
    assert(!setenv("PATH", empty, 1));
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_REVEAL));
    assert(!strcmp(state.session.message, T(&state, UI_WS_ERR_REVEAL)));
    assert(state.session.count == 0);
    assert(!setenv("PATH", path_env, 1));

    /* Reveal success calls the helper with "open -R <file>". */
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_REVEAL));
    char got[FC_PATH_CAP * 2], expected[FC_PATH_CAP * 2];
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", alpha) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));
    assert(!state.session.message[0]);

    /* Open from the menu opens the file as a tab. */
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_OPEN));
    assert(state.session.count == 1 && state.session.active == 0);
    assert(state.session.tabs[0]->doc.has_path && !strcmp(state.session.tabs[0]->doc.path, alpha));

    /* 树表交互：单击文件行只选中不打开；双击打开成标签（随后关掉以复原计数）。 */
    click_rect(tree_rect("beta.c"));
    assert(state.session.count == 1);
    double_click_rect(tree_rect("beta.c"));
    assert(state.session.count == 2 && state.session.active == 1);
    assert(state.session.tabs[1]->doc.has_path && !strcmp(state.session.tabs[1]->doc.path, beta));
    remove_tab(&state, 1);
    assert(state.session.count == 1 && state.session.active == 0);
    frame();

    /* === Directory node: right click keeps the expanded state. === */
    bool *stale_open = folder_open(&state, stale);
    if (stale_open) *stale_open = true;
    int beta_visible = 0;
    right_click_rect(tree_rect("src"));
    assert(has_label(T(&state, UI_WS_CTX_COPY_PATH)));
    assert(has_label(T(&state, UI_WS_CTX_COPY_PATH_REL)));
    assert(has_label(T(&state, UI_WS_CTX_REVEAL)));
    assert(has_label(T(&state, UI_WS_CTX_REFRESH)));
    assert(has_label(T(&state, UI_WS_CTX_NEW_FILE)));
    assert(has_label(T(&state, UI_WS_CTX_NEW_FOLDER)));
    assert(has_label(T(&state, UI_WS_CTX_RENAME)));
    assert(has_label(T(&state, UI_WS_CTX_DELETE)));
    assert(!has_label(T(&state, UI_WS_CTX_OPEN)));
    bool *src_state = folder_open(&state, src);
    assert(src_state && *src_state); /* right click did not fold it */
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].text && !strcmp(ui->nodes[i].text, "beta.c") &&
            ui->nodes[i].rect.x < 300.0f) beta_visible++;
    assert(beta_visible == 1);

    choose_menu(T(&state, UI_WS_CTX_COPY_PATH));
    assert(!strcmp(clipboard, src));
    assert(folder_open(&state, src) && *folder_open(&state, src));

    right_click_rect(tree_rect("src"));
    choose_menu(T(&state, UI_WS_CTX_COPY_PATH_REL));
    assert(!strcmp(clipboard, "src"));

    assert(!remove(log));
    right_click_rect(tree_rect("src"));
    choose_menu(T(&state, UI_WS_CTX_REVEAL));
    read_all(log, got, sizeof got);
#ifdef __APPLE__
    assert(snprintf(expected, sizeof expected, "-R\n%s\n", src) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
#endif
    assert(!strcmp(got, expected));

    /* Refresh from the context menu prunes the stale folder entry. */
    right_click_rect(tree_rect("src"));
    choose_menu(T(&state, UI_WS_CTX_REFRESH));
    bool stale_found = false;
    for (int i = 0; i < state.session.folder_count; i++)
        if (!strcmp(state.session.folders[i].path, stale)) stale_found = true;
    assert(!stale_found);
    assert(folder_open(&state, src) && *folder_open(&state, src));

    /* Two util.c rows in different directories use independent menus. */
    cui_rect utils[4];
    int util_n = 0;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, "util.c") && n->rect.w > 0 &&
            n->rect.x >= 0 && n->rect.x < 300.0f && util_n < 4)
            utils[util_n++] = n->rect;
    }
    assert(util_n == 2);
    if (utils[0].y > utils[1].y) { cui_rect t = utils[0]; utils[0] = utils[1]; utils[1] = t; }
    right_click_rect(utils[1]); /* lower row: b/util.c */
    choose_menu(T(&state, UI_WS_CTX_COPY_PATH));
    assert(!strcmp(clipboard, util_b));
    assert(state.session.count == 1);
    right_click_rect(utils[0]); /* upper row: a/util.c */
    choose_menu(T(&state, UI_WS_CTX_OPEN));
    assert(state.session.count == 2 && state.session.active == 1);
    assert(!strcmp(state.session.tabs[1]->doc.path, util_a));

    /* === Workspace root row: menu, open-directory reveal, refresh, fold. === */
    right_click_rect(tree_rect("ws"));
    assert(has_label(T(&state, UI_WS_CTX_REFRESH)));
    assert(has_label(T(&state, UI_WS_CTX_REVEAL_OPEN)));
    assert(has_label(T(&state, UI_CLOSE_FOLDER)));
    assert(has_label(T(&state, UI_WS_CTX_NEW_FILE)));
    assert(has_label(T(&state, UI_WS_CTX_NEW_FOLDER)));
    assert(!has_label(T(&state, UI_WS_CTX_COPY_PATH)));

    assert(!remove(log));
    choose_menu(T(&state, UI_WS_CTX_REVEAL_OPEN));
    read_all(log, got, sizeof got);
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
    assert(!strcmp(got, expected));
    assert(!state.session.message[0]);

    bool *ghost_open = folder_open(&state, ghost);
    if (ghost_open) *ghost_open = true;
    right_click_rect(tree_rect("ws"));
    choose_menu(T(&state, UI_WS_CTX_REFRESH));
    bool ghost_found = false;
    for (int i = 0; i < state.session.folder_count; i++)
        if (!strcmp(state.session.folders[i].path, ghost)) ghost_found = true;
    assert(!ghost_found);

    /* Left click on the root row folds and unfolds the tree. */
    click_rect(tree_rect("ws"));
    assert(state.ws.ws_root_collapsed);
    assert(!has_label("src"));
    click_rect(tree_rect("ws"));
    assert(!state.ws.ws_root_collapsed);
    assert(has_label("src"));

    /* === Stage 2: create folder with live validation, cancel and non-ASCII name. === */
    {
        char newdir[FC_PATH_CAP], existing[FC_PATH_CAP], newfile[FC_PATH_CAP];
        char fresh[FC_PATH_CAP], taken[FC_PATH_CAP], ws_json[FC_PATH_CAP];
        char new_alpha[FC_PATH_CAP], new_a[FC_PATH_CAP], new_util[FC_PATH_CAP];
        char bad_dir[FC_PATH_CAP];
        assert(snprintf(newdir, sizeof newdir, "%s/新 建 目录", ws) < (int)sizeof newdir);
        assert(snprintf(existing, sizeof existing, "%s/existing.c", newdir) < (int)sizeof existing);
        assert(snprintf(newfile, sizeof newfile, "%s/新 文件.c", newdir) < (int)sizeof newfile);
        assert(snprintf(fresh, sizeof fresh, "%s/b/fresh.c", ws) < (int)sizeof fresh);
        assert(snprintf(taken, sizeof taken, "%s/taken.c", ws) < (int)sizeof taken);
        assert(snprintf(ws_json, sizeof ws_json, "%s/.fangcun/workspace.json", ws)
               < (int)sizeof ws_json);
        assert(snprintf(new_alpha, sizeof new_alpha, "%s/alpha renamed.c", ws)
               < (int)sizeof new_alpha);
        assert(snprintf(new_a, sizeof new_a, "%s/a renamed", ws) < (int)sizeof new_a);
        assert(snprintf(new_util, sizeof new_util, "%s/util.c", new_a)
               < (int)sizeof new_util);
        assert(snprintf(bad_dir, sizeof bad_dir, "%s/bad", ws) < (int)sizeof bad_dir);
        fc_ws_state probe;

        right_click_rect(tree_rect("ws"));
        choose_menu(T(&state, UI_WS_CTX_NEW_FOLDER));
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FOLDER]);
        assert(!strcmp(state.dlg.ws_name_parent, ws));
        assert(has_label(T(&state, UI_WS_NEW_FOLDER_TITLE)));
        assert(has_label(T(&state, UI_WS_NAME_LABEL)));
        type_text("bad/name");
        assert(!strcmp(state.dlg.ws_name_input, "bad/name"));
        assert(has_label(T(&state, UI_WS_ERR_NAME_CHARS)));
        press_key(CUI_KEY_ENTER, 0);
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FOLDER]);
        assert(state.session.count == 2);
        assert(!file_exists(bad_dir));
        click_rect(menu_label_rect(T(&state, UI_CANCEL)));
        assert(!state.dlg.open[FC_DIALOG_WS_NAME_FOLDER]);

        right_click_rect(tree_rect("ws"));
        choose_menu(T(&state, UI_WS_CTX_NEW_FOLDER));
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FOLDER]);
        assert(!state.dlg.ws_name_input[0]);
        type_text("新 建 目录");
        assert(!strcmp(state.dlg.ws_name_input, "新 建 目录"));
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_NAME_FOLDER]);
        assert(fc_ws_is_dir(newdir));
        assert(!state.ws.ws_root_collapsed);
        assert(has_label("新 建 目录"));
        assert(file_exists(ws_json));

        /* Expand the new folder (double click toggles), add an existing file on
           disk, then conflict. Disk-side changes need an explicit refresh now. */
        double_click_rect(tree_rect("新 建 目录"));
        bool *newdir_state = folder_open(&state, newdir);
        assert(newdir_state && *newdir_state);
        write_file(existing, "int existing(void) { return 1; }\n");
        refresh_workspace(&state);
        frame();
        frame();
        assert(has_label("existing.c"));

        right_click_rect(tree_rect("新 建 目录"));
        choose_menu(T(&state, UI_WS_CTX_NEW_FILE));
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FILE]);
        assert(!strcmp(state.dlg.ws_name_parent, newdir));
        type_text("existing.c");
        press_key(CUI_KEY_ENTER, 0);
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FILE]);
        assert(has_label(T(&state, UI_WS_ERR_EXISTS)));
        assert(state.session.count == 2);
        replace_text("新 文件.c");
        assert(!strcmp(state.dlg.ws_name_input, "新 文件.c"));
        assert(!has_label(T(&state, UI_WS_ERR_EXISTS)));
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_NAME_FILE]);
        assert(fc_ws_exists(newfile) && !fc_ws_is_dir(newfile));
        assert(state.session.count == 3 && state.session.active == 2);
        assert(!strcmp(state.session.tabs[2]->doc.path, newfile));
        assert(fc_ws_load(ws, &probe));
        assert(probe.tab_count == 3);
        assert(!strcmp(probe.tabs[2].path, "新 建 目录/新 文件.c"));
        bool saved_newdir_open = false;
        for (int i = 0; i < probe.folder_count; i++)
            if (!strcmp(probe.folders[i].path, "新 建 目录") && probe.folders[i].open)
                saved_newdir_open = true;
        assert(saved_newdir_open);

        /* Creating inside a collapsed directory expands it and opens the file. */
        double_click_rect(tree_rect("b"));
        bool *b_state = folder_open(&state, b);
        assert(b_state && !*b_state);
        right_click_rect(tree_rect("b"));
        choose_menu(T(&state, UI_WS_CTX_NEW_FILE));
        assert(state.dlg.open[FC_DIALOG_WS_NAME_FILE]);
        type_text("fresh.c");
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_NAME_FILE]);
        assert(fc_ws_exists(fresh));
        b_state = folder_open(&state, b);
        assert(b_state && *b_state);
        assert(has_label("fresh.c"));
        assert(state.session.count == 4 && state.session.active == 3);
        assert(!strcmp(state.session.tabs[3]->doc.path, fresh));
        assert(fc_ws_load(ws, &probe));
        bool saved_b_open = false;
        for (int i = 0; i < probe.folder_count; i++)
            if (!strcmp(probe.folders[i].path, "b") && probe.folders[i].open)
                saved_b_open = true;
        assert(saved_b_open);

        /* === Rename file: prefill, invalid/conflict reject, tab/dirty/git sync. === */
        write_file(taken, "taken\n");
        refresh_workspace(&state);
        frame();
        frame();
        assert(has_label("taken.c"));
        assert(state.session.tabs[0]->doc.has_path && !strcmp(state.session.tabs[0]->doc.path, alpha));
        const char *alpha_unsaved = "int alpha(void) { return 99; } /* unsaved */\n";
        snprintf(state.session.tabs[0]->doc.text, sizeof state.session.tabs[0]->doc.text, "%s", alpha_unsaved);
        state.session.tabs[0]->doc.dirty = 1;
        snprintf(state.dlg.git_diff_path, sizeof state.dlg.git_diff_path, "%s", "alpha.c");
        state.dlg.git_diff_text[0] = 0;
        state.dlg.git_diff_loaded = false;

        right_click_rect(tree_rect("alpha.c"));
        choose_menu(T(&state, UI_WS_CTX_RENAME));
        assert(state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(!strcmp(state.dlg.ws_name_target, alpha));
        assert(!strcmp(state.dlg.ws_name_input, "alpha.c"));
        assert(has_label(T(&state, UI_WS_RENAME_TITLE)));
        replace_text("bad/name");
        assert(!strcmp(state.dlg.ws_name_input, "bad/name"));
        press_key(CUI_KEY_ENTER, 0);
        assert(state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(has_label(T(&state, UI_WS_ERR_NAME_CHARS)));
        assert(fc_ws_exists(alpha));
        assert(!strcmp(state.session.tabs[0]->doc.path, alpha));
        assert(state.session.tabs[0]->doc.dirty == 1);

        replace_text("taken.c");
        press_key(CUI_KEY_ENTER, 0);
        assert(state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(has_label(T(&state, UI_WS_ERR_EXISTS)));
        assert(fc_ws_exists(alpha));
        assert(!strcmp(state.session.tabs[0]->doc.path, alpha));

        replace_text("alpha renamed.c");
        assert(!has_label(T(&state, UI_WS_ERR_EXISTS)));
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(fc_ws_exists(new_alpha) && !fc_ws_exists(alpha));
        assert(state.session.tabs[0]->doc.has_path);
        assert(!strcmp(state.session.tabs[0]->doc.path, new_alpha));
        assert(state.session.tabs[0]->doc.dirty == 1);
        assert(!strcmp(state.session.tabs[0]->doc.text, alpha_unsaved));
        assert(state.session.count == 4);
        assert(!strcmp(state.dlg.git_diff_path, "alpha renamed.c"));
        /* 0115 切③：换扩展名改名后 doc.language 跟随新路径，且保存不再因
           旧语言不一致报错（旧缺陷：main.cpp→main.c 需重开才能保存）。 */
        assert(state.session.tabs[0]->doc.language == FC_C);
        assert(fc_save(&state.session.tabs[0]->doc, state.session.tabs[0]->doc.path) == FC_OK);
        assert(state.session.tabs[0]->doc.dirty == 0);
        /* 再改成 .cpp：语言必须跟着变成 FC_CPP（旧行为是停留 FC_C，
           fc_save_impl 一致性检查报 FC_INVALID）。 */
        right_click_rect(tree_rect("alpha renamed.c"));
        choose_menu(T(&state, UI_WS_CTX_RENAME));
        assert(state.dlg.open[FC_DIALOG_WS_RENAME]);
        replace_text("alpha renamed.cpp");
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(state.session.tabs[0]->doc.language == FC_CPP);
        assert(fc_save(&state.session.tabs[0]->doc, state.session.tabs[0]->doc.path) == FC_OK);
        assert(!strcmp(state.dlg.git_diff_path, "alpha renamed.cpp"));
        assert(fc_ws_load(ws, &probe));
        bool old_alpha_tab = false, new_alpha_tab = false;
        for (int i = 0; i < probe.tab_count; i++) {
            if (!strcmp(probe.tabs[i].path, "alpha.c")) old_alpha_tab = true;
            if (!strcmp(probe.tabs[i].path, "alpha renamed.cpp")) new_alpha_tab = true;
        }
        assert(!old_alpha_tab && new_alpha_tab);

        /* === Rename directory: nested tab, folder state, git selection, disk state. === */
        assert(!strcmp(state.session.tabs[1]->doc.path, util_a));
        const char *util_unsaved = "int ua(void) { return 77; }\n";
        snprintf(state.session.tabs[1]->doc.text, sizeof state.session.tabs[1]->doc.text, "%s", util_unsaved);
        state.session.tabs[1]->doc.dirty = 1;
        snprintf(state.dlg.git_diff_path, sizeof state.dlg.git_diff_path, "%s", "a/util.c");
        state.dlg.git_diff_loaded = false;
        state.dlg.git_diff_text[0] = 0;

        right_click_rect(tree_rect("a"));
        choose_menu(T(&state, UI_WS_CTX_RENAME));
        assert(state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(!strcmp(state.dlg.ws_name_target, a));
        assert(!strcmp(state.dlg.ws_name_input, "a"));
        replace_text("a renamed");
        press_key(CUI_KEY_ENTER, 0);
        assert(!state.dlg.open[FC_DIALOG_WS_RENAME]);
        assert(fc_ws_is_dir(new_a) && !fc_ws_exists(a));
        assert(!strcmp(state.session.tabs[1]->doc.path, new_util));
        assert(state.session.tabs[1]->doc.dirty == 1);
        assert(!strcmp(state.session.tabs[1]->doc.text, util_unsaved));
        bool old_folder_state = false, new_folder_state = false, new_folder_open = false;
        for (int i = 0; i < state.session.folder_count; i++) {
            if (!strcmp(state.session.folders[i].path, a)) old_folder_state = true;
            if (!strcmp(state.session.folders[i].path, new_a)) {
                new_folder_state = true;
                if (state.session.folders[i].open) new_folder_open = true;
            }
        }
        assert(!old_folder_state && new_folder_state && new_folder_open);
        assert(!strcmp(state.dlg.git_diff_path, "a renamed/util.c"));
        assert(fc_ws_load(ws, &probe));
        bool old_saved_folder = false, new_saved_folder = false, new_saved_open = false;
        for (int i = 0; i < probe.folder_count; i++) {
            if (!strcmp(probe.folders[i].path, "a")) old_saved_folder = true;
            if (!strcmp(probe.folders[i].path, "a renamed")) {
                new_saved_folder = true;
                if (probe.folders[i].open) new_saved_open = true;
            }
        }
        assert(!old_saved_folder && new_saved_folder && new_saved_open);
        bool old_saved_tab = false, new_saved_tab = false;
        for (int i = 0; i < probe.tab_count; i++) {
            if (!strcmp(probe.tabs[i].path, "a/util.c")) old_saved_tab = true;
            if (!strcmp(probe.tabs[i].path, "a renamed/util.c")) new_saved_tab = true;
        }
        assert(!old_saved_tab && new_saved_tab);
        frame();
        assert(has_label("a renamed"));

        /* === Delete directory: confirmation counts, cancel, delete and sync. === */
        open_path(&state, existing);
        assert(state.session.count == 5 && state.session.active == 4);
        assert(!strcmp(state.session.tabs[4]->doc.path, existing));
        assert(state.session.tabs[4]->doc.dirty == 0);
        snprintf(state.session.tabs[2]->doc.text, sizeof state.session.tabs[2]->doc.text, "%s", "dirty unsaved\n");
        state.session.tabs[2]->doc.dirty = 1;
        snprintf(state.dlg.git_diff_path, sizeof state.dlg.git_diff_path, "%s", "新 建 目录/新 文件.c");
        snprintf(state.dlg.git_diff_text, sizeof state.dlg.git_diff_text, "%s", "old diff\n");
        state.dlg.git_diff_loaded = true;

        right_click_rect(tree_rect("新 建 目录"));
        choose_menu(T(&state, UI_WS_CTX_DELETE));
        assert(state.dlg.open[FC_DIALOG_WS_DELETE]);
        assert(!strcmp(state.dlg.ws_delete_path, newdir));
        char expected_desc[FC_PATH_CAP + 160], expected_tabs[192], expected_dirty[192];
        fc_format(expected_desc, sizeof expected_desc,
                  UI_WS_DELETE_DIR_DESC, "新 建 目录");
        assert(expected_desc[0]);
        assert(has_label(expected_desc));
        fc_format(expected_tabs, sizeof expected_tabs, UI_WS_DELETE_TABS, 2);
        assert(has_label(expected_tabs));
        fc_format(expected_dirty, sizeof expected_dirty, UI_WS_DELETE_TABS_DIRTY, 1);
        assert(has_label(expected_dirty));
        click_rect(menu_label_rect(T(&state, UI_CANCEL)));
        assert(!state.dlg.open[FC_DIALOG_WS_DELETE]);
        assert(fc_ws_is_dir(newdir));
        assert(state.session.count == 5);
        assert(state.session.tabs[2]->doc.dirty == 1);
        assert(!strcmp(state.dlg.git_diff_path, "新 建 目录/新 文件.c"));

        right_click_rect(tree_rect("新 建 目录"));
        choose_menu(T(&state, UI_WS_CTX_DELETE));
        assert(state.dlg.open[FC_DIALOG_WS_DELETE]);
        click_rect(bottom_label_rect(T(&state, UI_WS_CTX_DELETE)));
        assert(!state.dlg.open[FC_DIALOG_WS_DELETE]);
        assert(!fc_ws_exists(newdir));
        assert(state.session.count == 3);
        for (int i = 0; i < state.session.count; i++)
            assert(strncmp(state.session.tabs[i]->doc.path, newdir, strlen(newdir)) != 0);
        assert(!state.dlg.git_diff_path[0]);
        assert(!state.dlg.git_diff_loaded);
        bool deleted_folder_state = false;
        for (int i = 0; i < state.session.folder_count; i++)
            if (!strcmp(state.session.folders[i].path, newdir)) deleted_folder_state = true;
        assert(!deleted_folder_state);
        assert(fc_ws_load(ws, &probe));
        assert(probe.tab_count == 3);
        assert(!strcmp(probe.tabs[0].path, "alpha renamed.cpp"));
        assert(!strcmp(probe.tabs[1].path, "a renamed/util.c"));
        assert(!strcmp(probe.tabs[2].path, "b/fresh.c"));
        bool saved_deleted_folder = false;
        for (int i = 0; i < probe.folder_count; i++)
            if (!strcmp(probe.folders[i].path, "新 建 目录")) saved_deleted_folder = true;
        assert(!saved_deleted_folder);
        frame();
        assert(!has_label("新 建 目录"));
        assert(state.session.active >= 0 && state.session.active < state.session.count);

        /* Delete a plain file: description names the file, cancel then confirm. */
        right_click_rect(tree_rect("taken.c"));
        choose_menu(T(&state, UI_WS_CTX_DELETE));
        assert(state.dlg.open[FC_DIALOG_WS_DELETE]);
        char file_desc[FC_PATH_CAP + 160];
        fc_format(file_desc, sizeof file_desc, UI_WS_DELETE_FILE_DESC, "taken.c");
        assert(file_desc[0]);
        assert(has_label(file_desc));
        assert(!has_label(expected_tabs));
        click_rect(menu_label_rect(T(&state, UI_CANCEL)));
        assert(!state.dlg.open[FC_DIALOG_WS_DELETE]);
        assert(fc_ws_exists(taken));
        right_click_rect(tree_rect("taken.c"));
        choose_menu(T(&state, UI_WS_CTX_DELETE));
        assert(state.dlg.open[FC_DIALOG_WS_DELETE]);
        click_rect(bottom_label_rect(T(&state, UI_WS_CTX_DELETE)));
        assert(!state.dlg.open[FC_DIALOG_WS_DELETE]);
        assert(!fc_ws_exists(taken));

        /* Dirty tabs keep the close-folder menu on the existing confirmation flow. */
        state.session.tabs[0]->doc.dirty = 1;
        right_click_rect(tree_rect("ws"));
        choose_menu(T(&state, UI_CLOSE_FOLDER));
        assert(state.dlg.confirm_close_folder);
        assert(state.session.workspace[0] && state.session.count == 3);
        assert(has_label(T(&state, UI_CLOSE_FOLDER_TITLE)));
        assert(has_label(T(&state, UI_CLOSE_FOLDER_DESC)));
        click_rect(menu_label_rect(T(&state, UI_CANCEL)));
        assert(!state.dlg.confirm_close_folder);
        assert(state.session.workspace[0] && state.session.count == 3);
        for (int i = 0; i < state.session.count; i++) state.session.tabs[i]->doc.dirty = 0;
    }

    /* Close folder from the root menu follows the existing close flow. */
    right_click_rect(tree_rect("ws"));
    choose_menu(T(&state, UI_CLOSE_FOLDER));
    assert(!state.session.workspace[0]);
    /* 0083 S2：关闭文件夹＝请求回欢迎阶段；欢迎页只在欢迎窗回调里渲染。 */
    assert(state.session.back_to_welcome);
    assert(state.session.count == 0);
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_welcome_frame(ui, NULL);
    cui_end_frame(ui);
    assert(has_label(T(&state, UI_WELCOME_TITLE)));

    assert(!setenv("PATH", old_path, 1));
    cui_destroy(ui);
    puts("PASS: workspace tree context menus open, reveal, refresh, create, rename and delete entries via the real UI with state sync, validate names, keep duplicate names separate, fold the root and close the folder");
    return 0;
}
