/* Workspace tree context menu (stage 1): file/directory/root menus, right click
   does not open or fold nodes, copy path, reveal via a fake open script, refresh,
   duplicate names at different paths, root fold and root close-folder.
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
    state.active = state.pending_close = -1;
    state.preferences = ui_default_settings();
    state.last_message_key = UI_TEXT_COUNT;
    state.sidebar_ratio = 0.22f;
    state.editor_ratio = 0.72f;
    state.bottom_ratio = 0.32f;
    state.project_panel_visible = true;
    state.agent_panel_visible = false;
    state.git_panel_visible = false;
    state.git_log_visible = false;
    snprintf(state.workspace, sizeof state.workspace, "%s", ws);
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
    assert(has_label(T(&state, UI_WS_CTX_REVEAL)));
    assert(!has_label(T(&state, UI_WS_CTX_REFRESH)));
    assert(state.count == 0); /* right click must not open a tab */

    choose_menu(T(&state, UI_WS_CTX_COPY_PATH));
    assert(!strcmp(clipboard, alpha));
    assert(!strcmp(state.message, T(&state, UI_WS_PATH_COPIED)));
    assert(!has_label(T(&state, UI_WS_CTX_COPY_PATH))); /* menu closed */
    assert(state.count == 0);

    /* Reveal failure (helper missing) surfaces a readable status message. */
    assert(!setenv("PATH", empty, 1));
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_REVEAL));
    assert(!strcmp(state.message, T(&state, UI_WS_ERR_REVEAL)));
    assert(state.count == 0);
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
    assert(!state.message[0]);

    /* Open from the menu opens the file as a tab. */
    right_click_rect(tree_rect("alpha.c"));
    choose_menu(T(&state, UI_WS_CTX_OPEN));
    assert(state.count == 1 && state.active == 0);
    assert(state.tabs[0]->doc.has_path && !strcmp(state.tabs[0]->doc.path, alpha));

    /* === Directory node: right click keeps the expanded state. === */
    bool *stale_open = folder_open(&state, stale);
    if (stale_open) *stale_open = true;
    int beta_visible = 0;
    right_click_rect(tree_rect("src"));
    assert(has_label(T(&state, UI_WS_CTX_COPY_PATH)));
    assert(has_label(T(&state, UI_WS_CTX_REVEAL)));
    assert(has_label(T(&state, UI_WS_CTX_REFRESH)));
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
    for (int i = 0; i < state.folder_count; i++)
        if (!strcmp(state.folders[i].path, stale)) stale_found = true;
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
    assert(state.count == 1);
    right_click_rect(utils[0]); /* upper row: a/util.c */
    choose_menu(T(&state, UI_WS_CTX_OPEN));
    assert(state.count == 2 && state.active == 1);
    assert(!strcmp(state.tabs[1]->doc.path, util_a));

    /* === Workspace root row: menu, open-directory reveal, refresh, fold. === */
    right_click_rect(tree_rect("ws"));
    assert(has_label(T(&state, UI_WS_CTX_REFRESH)));
    assert(has_label(T(&state, UI_WS_CTX_REVEAL_OPEN)));
    assert(has_label(T(&state, UI_CLOSE_FOLDER)));
    assert(!has_label(T(&state, UI_WS_CTX_COPY_PATH)));

    assert(!remove(log));
    choose_menu(T(&state, UI_WS_CTX_REVEAL_OPEN));
    read_all(log, got, sizeof got);
    assert(snprintf(expected, sizeof expected, "%s\n", ws) < (int)sizeof expected);
    assert(!strcmp(got, expected));
    assert(!state.message[0]);

    bool *ghost_open = folder_open(&state, ghost);
    if (ghost_open) *ghost_open = true;
    right_click_rect(tree_rect("ws"));
    choose_menu(T(&state, UI_WS_CTX_REFRESH));
    bool ghost_found = false;
    for (int i = 0; i < state.folder_count; i++)
        if (!strcmp(state.folders[i].path, ghost)) ghost_found = true;
    assert(!ghost_found);

    /* Left click on the root row folds and unfolds the tree. */
    click_rect(tree_rect("ws"));
    assert(state.ws_root_collapsed);
    assert(!has_label("src"));
    click_rect(tree_rect("ws"));
    assert(!state.ws_root_collapsed);
    assert(has_label("src"));

    /* Close folder from the root menu follows the existing close flow. */
    right_click_rect(tree_rect("ws"));
    choose_menu(T(&state, UI_CLOSE_FOLDER));
    assert(!state.workspace[0]);
    assert(state.welcome_page);
    assert(state.count == 0);
    frame();
    assert(has_label(T(&state, UI_WELCOME_TITLE)));

    assert(!setenv("PATH", old_path, 1));
    cui_destroy(ui);
    puts("PASS: workspace tree context menus open files, copy paths, reveal and refresh via the real UI, keep duplicate names separate, fold the root and close the folder");
    return 0;
}
