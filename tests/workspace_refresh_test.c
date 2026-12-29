/* Workspace panel refresh: folder-state pruning, MAX_FOLDERS slot reclamation,
   scroll reset on the header refresh button, and preserved expansion state.
   Includes the real CUI frame so the click travels the app's own path.
   Compile (macOS, after make; this file includes cui.c, so do not link build/cui.o):
   clang -std=c99 -O2 -Wall -Wextra -Ithird_party/cui -Ithird_party/cjson \
     -c tests/workspace_refresh_test.c -o build/workspace_refresh_test.o
   clang build/workspace_refresh_test.o build/single_file.o build/process.o \
     build/log.o build/project.o build/ui_settings.o build/font_support.o \
     build/shortcuts.o build/toolchain.o build/git.o build/agent_adam.o \
     build/adam/*.o build/workspace_state.o build/workspace_files.o \
     build/cJSON.o build/i18n.o build/i18n_zh.o build/i18n_en.o \
     -o build/workspace_refresh_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -framework Foundation \
     -framework AVFoundation -framework CoreAudio -framework AudioToolbox \
     -framework Security -framework SystemConfiguration -liconv -lz -pthread
   Run: build/workspace_refresh_test <临时目录> */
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
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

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

static cui_rect refresh_glyph_rect(void) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, CUI_ICON_REFRESH_CW)) return n->rect;
    }
    assert(0 && "refresh glyph not found");
    cui_rect zero = {0};
    return zero;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char ws[FC_PATH_CAP], outside[FC_PATH_CAP], sub[FC_PATH_CAP], other[FC_PATH_CAP];
    char gone[FC_PATH_CAP], notes[FC_PATH_CAP], linkout[FC_PATH_CAP], many[FC_PATH_CAP];
    char vanished[FC_PATH_CAP], fresh[FC_PATH_CAP];
    assert(snprintf(ws, sizeof ws, "%s/ws", argv[1]) < (int)sizeof ws);
    assert(snprintf(outside, sizeof outside, "%s/outside", argv[1]) < (int)sizeof outside);
    assert(snprintf(sub, sizeof sub, "%s/sub", ws) < (int)sizeof sub);
    assert(snprintf(other, sizeof other, "%s/other", ws) < (int)sizeof other);
    assert(snprintf(gone, sizeof gone, "%s/gone", ws) < (int)sizeof gone);
    assert(snprintf(notes, sizeof notes, "%s/notes.txt", ws) < (int)sizeof notes);
    assert(snprintf(linkout, sizeof linkout, "%s/linkout", ws) < (int)sizeof linkout);
    assert(snprintf(many, sizeof many, "%s/many", ws) < (int)sizeof many);
    assert(snprintf(vanished, sizeof vanished, "%s/vanished", ws) < (int)sizeof vanished);
    assert(snprintf(fresh, sizeof fresh, "%s/fresh.c", ws) < (int)sizeof fresh);
    make_dir(ws);
    make_dir(outside);
    make_dir(sub);
    make_dir(other);
    write_file(notes, "note\n");
#ifndef _WIN32
    assert(symlink(outside, linkout) == 0);
#endif

    /* === Pure state pruning: only existing in-workspace directories survive,
       in their original order and with their expanded flag intact. === */
    app_state *a = calloc(1, sizeof *a);
    assert(a);
    snprintf(a->session.workspace, sizeof a->session.workspace, "%s", ws);
    snprintf(a->session.folders[0].path, FC_PATH_CAP, "%s", sub); a->session.folders[0].open = true;
    snprintf(a->session.folders[1].path, FC_PATH_CAP, "%s", gone); a->session.folders[1].open = true;
    snprintf(a->session.folders[2].path, FC_PATH_CAP, "%s", other); a->session.folders[2].open = false;
    snprintf(a->session.folders[3].path, FC_PATH_CAP, "%s", outside); a->session.folders[3].open = true;
    snprintf(a->session.folders[4].path, FC_PATH_CAP, "%s", notes); a->session.folders[4].open = true;
    a->session.folder_count = 5;
#ifndef _WIN32
    snprintf(a->session.folders[5].path, FC_PATH_CAP, "%s", linkout); a->session.folders[5].open = true;
    a->session.folder_count = 6;
#endif
    prune_workspace_folders(a);
    assert(a->session.folder_count == 2);
    assert(!strcmp(a->session.folders[0].path, sub) && a->session.folders[0].open);
    assert(!strcmp(a->session.folders[1].path, other) && !a->session.folders[1].open);

    /* === A full table of stale entries is reclaimed: after pruning, new
       directories can be registered again instead of hitting the limit. === */
    a->session.folder_count = 0;
    for (int i = 0; i < MAX_FOLDERS - 1; i++) {
        assert(snprintf(a->session.folders[i].path, FC_PATH_CAP, "%s/stale-%d", ws, i) < FC_PATH_CAP);
        a->session.folders[i].open = true;
    }
    snprintf(a->session.folders[MAX_FOLDERS - 1].path, FC_PATH_CAP, "%s", sub);
    a->session.folders[MAX_FOLDERS - 1].open = true;
    a->session.folder_count = MAX_FOLDERS;
    assert(folder_open(a, other) == NULL); /* full: no room left */
    prune_workspace_folders(a);
    assert(a->session.folder_count == 1);
    assert(!strcmp(a->session.folders[0].path, sub) && a->session.folders[0].open);
    bool *regged = folder_open(a, other);
    assert(regged && !*regged);
    free(a);

    /* === Real frame: the refresh button sits in the workspace panel header;
       clicking it resets the tree scroll and prunes stale folder entries
       while still-existing expanded folders stay expanded. === */
    for (int i = 0; i < 40; i++) {
        char file[FC_PATH_CAP];
        assert(snprintf(file, sizeof file, "%s/f%02d.txt", many, i) < (int)sizeof file);
        if (i == 0) make_dir(many);
        write_file(file, "x\n");
    }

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
    bool *many_open = folder_open(&state, many);
    assert(many_open && !*many_open);
    *many_open = true;
    /* A stale entry left over from a folder deleted on disk. */
    snprintf(state.session.folders[state.session.folder_count].path, FC_PATH_CAP, "%s", vanished);
    state.session.folders[state.session.folder_count++].open = true;
    cui_set_viewport(ui, 1200, 780, 1.0f);
    for (int i = 0; i < 3; i++) frame();

    cui_rect btn = refresh_glyph_rect();
    assert(btn.w > 0 && btn.h > 0);
    assert(btn.x + btn.w < 300.0f); /* left column */
    cui_rect label = {0};
    bool saw_label = false;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, T(&state, UI_EXPLORER))) {
            label = n->rect;
            saw_label = true;
        }
    }
    assert(saw_label);
    assert(btn.x > label.x);
    assert(fabsf((btn.y + btn.h * 0.5f) - (label.y + label.h * 0.5f)) < 20.0f); /* same header row */

    /* Scroll the tree down (the tree table's grid owns its scroll area), then
       click the refresh button; the alternating table id starts a fresh grid
       state, which is the new scroll reset. */
    cui_scroll_state *gss = cui_state(ui, cui_make_id(ui, ws_tree_id(&state)) ^ CUI__GRID_SCROLL,
                                       sizeof *gss);
    assert(gss);
    gss->ty = 300.0f;
    frame();
    assert(gss->ty == 300.0f);

    write_file(fresh, "int main(void) { return 0; }\n");
    btn = refresh_glyph_rect();
    cui_input_mouse_move(ui, btn.x + btn.w * 0.5f, btn.y + btn.h * 0.5f);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    frame();

    cui_scroll_state *rs = cui_state(ui, cui_make_id(ui, ws_tree_id(&state)) ^ CUI__GRID_SCROLL,
                                      sizeof *rs);
    assert(rs && rs->ty == 0.0f); /* the refreshed id has its own scroll: at the top */
    bool saw_many = false;
    for (int i = 0; i < state.session.folder_count; i++) {
        const char *p = state.session.folders[i].path;
        assert(strncmp(p, ws, strlen(ws)) == 0); /* nothing outside the workspace survives */
        assert(strcmp(p, vanished) != 0);        /* stale entry pruned by the click */
        if (!strcmp(p, many) && state.session.folders[i].open) saw_many = true;
    }
    assert(saw_many); /* expanded folder kept its state */
    int saw_fresh = 0;
    for (int i = 0; i < state.ws.ws_node_count; i++)
        if (!strcmp(state.ws.ws_meta[i].name, "fresh.c")) saw_fresh++;
    assert(saw_fresh == 1); /* 树模型收录磁盘新建的文件（行虚拟化下不保证绘制） */

    cui_destroy(ui);
    puts("PASS: workspace refresh prunes stale folders, reclaims slots, resets scroll on click and keeps expanded state");
    return 0;
}
