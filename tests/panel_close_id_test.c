/* CUI derives an icon button's id from its tooltip (cui_icon_button_ex), so
   two buttons sharing icon+tooltip in the same frame are ONE control: a click
   on the commit-log X also fired the project-panel X. The Git commit panel now
   shares the left slot with the project panel (never both in one frame), but
   its X and refresh buttons still sit beside the log panel's; the workspace
   panel's refresh button shares the log panel's glyph too. This test renders
   those frames and asserts the ids stay pairwise distinct. */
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
#include <stdio.h>
#include <string.h>

static cui_ctx *ui;
static int welcome_mode;   /* 0083 S2：欢迎态帧走欢迎窗回调，主界面帧走主回调 */
static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    if (welcome_mode) draw_welcome_frame(ui, NULL);
    else draw_frame(ui, NULL);
    cui_end_frame(ui);
}

int main(void) {
    cui_ctx_desc d = {0};
    ui = cui_create(&d);
    assert(ui);
    memset(&state, 0, sizeof state);
    state.session.active = state.session.pending_close = -1;
    state.prefs.preferences = ui_default_settings();
    state.session.last_message_key = UI_TEXT_COUNT;
    state.ui.sidebar_ratio = 0.22f;
    state.ui.bottom_ratio = 0.32f;
    state.ui.project_panel_visible = false; /* the Git commit panel holds the left slot */
    state.ui.git_panel_visible = true;
    state.ui.bottom_visible = true;
    state.ui.bottom_tab = 4;  /* 0123：页序调整后提交记录在第 5 槽 */
    state.git.git_state.is_repo = true;
    state.git.git_state.git_available = true;
    snprintf(state.git.git_state.branch, sizeof state.git.git_state.branch, "main");
    state.git.git_state.file_count = 1;
    snprintf(state.git.git_state.files[0].status, 8, "M ");
    snprintf(state.git.git_state.files[0].path, FC_PATH_CAP, "src/main.c");
    state.git.git_state.commit_count = 1;
    snprintf(state.git.git_state.commits[0].hash, FC_GIT_HASH_MAX, "a1b2c3d");
    snprintf(state.git.git_state.commits[0].subject, 256, "test commit");
    snprintf(state.git.git_state.commits[0].author, 128, "tester");
    cui_set_viewport(ui, 1200, 780, 1.0f);
    for (int i = 0; i < 3; i++) frame();

    /* Each X glyph node belongs to an icon button (its parent). Collect the
       button ids and require them pairwise distinct. */
    cui_id ids[16];
    int n_ids = 0;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, CUI_ICON_X)) continue;
        int p = n->parent;
        assert(p >= 0);
        assert(n_ids < (int)(sizeof ids / sizeof ids[0]));
        ids[n_ids++] = ui->nodes[p].id;
    }
    assert(n_ids >= 2); /* 左侧提交面板的 X 与底部工具窗口的 X 同时存在 */
    for (int a = 0; a < n_ids; a++)
        for (int b = a + 1; b < n_ids; b++)
            assert(ids[a] != ids[b]);

    /* Same rule for the two refresh buttons (changes panel vs log panel). */
    int refresh = 0;
    cui_id refresh_ids[4];
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, CUI_ICON_REFRESH_CW)) continue;
        assert(refresh < (int)(sizeof refresh_ids / sizeof refresh_ids[0]));
        refresh_ids[refresh++] = ui->nodes[n->parent].id;
    }
    assert(refresh >= 2);
    for (int a = 0; a < refresh; a++)
        for (int b = a + 1; b < refresh; b++)
            assert(refresh_ids[a] != refresh_ids[b]);

    /* === Welcome recent list: row cards and X buttons must be per-row unique.
       With a shared "welcome-row" id every click resolved to the first row
       (clicking any project opened the most recent one). === */
    welcome_mode = 1;
    state.prefs.preferences.recent_count = 3;
    snprintf(state.prefs.preferences.recent_folders[0], FC_PATH_CAP, "/tmp/fc_w_alpha");
    snprintf(state.prefs.preferences.recent_folders[1], FC_PATH_CAP, "/tmp/fc_w_beta");
    snprintf(state.prefs.preferences.recent_folders[2], FC_PATH_CAP, "/tmp/fc_w_gamma");
    for (int i = 0; i < 3; i++) frame();

    int xcount = 0;
    cui_id xids[8];
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, CUI_ICON_X)) continue;
        assert(xcount < (int)(sizeof xids / sizeof xids[0]));
        xids[xcount++] = ui->nodes[n->parent].id;
    }
    assert(xcount == 3); /* one remove button per row, none shared */
    for (int a = 0; a < xcount; a++)
        for (int b = a + 1; b < xcount; b++)
            assert(xids[a] != xids[b]);

    /* A real click at the middle row's centre must open that row's folder. */
    cui_id row2 = cui_make_id(ui, "welcome-row-1");
    cui_node *target = NULL;
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].id == row2) target = &ui->nodes[i];
    assert(target && target->rect.w > 100 && target->rect.h > 10);
    cui_input_mouse_move(ui, target->rect.x + target->rect.w / 2,
                         target->rect.y + target->rect.h / 2);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frame();
    assert(!strcmp(state.session.workspace, "/tmp/fc_w_beta"));

    /* === Workspace panel refresh button beside the bottom commit-log refresh:
       same icon glyph, both in one frame, ids must stay pairwise distinct.
       With no folder open the workspace panel header keeps only its X. === */
    welcome_mode = 0;
    state.ui.project_panel_visible = true;
    state.ui.git_panel_visible = false;
    state.ui.bottom_visible = true;
    state.ui.bottom_tab = 4;  /* 0123：页序调整后提交记录在第 5 槽 */
    state.git.git_state.is_repo = true;
    state.git.git_state.git_available = true;
    state.git.git_state.file_count = 0;
    for (int i = 0; i < 3; i++) frame();
    int prefresh = 0;
    cui_id pids[4];
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, CUI_ICON_REFRESH_CW)) continue;
        assert(prefresh < (int)(sizeof pids / sizeof pids[0]));
        pids[prefresh++] = ui->nodes[n->parent].id;
    }
    assert(prefresh == 2); /* workspace panel refresh + commit log refresh */
    assert(pids[0] != pids[1]);

    state.session.workspace[0] = 0; /* no folder open: workspace refresh button is hidden */
    for (int i = 0; i < 3; i++) frame();
    int nobs = 0;
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (!n->text || strcmp(n->text, CUI_ICON_REFRESH_CW)) continue;
        cui_id id = ui->nodes[n->parent].id;
        assert(id == pids[0] || id == pids[1]);
        nobs++;
    }
    assert(nobs == 1); /* only the commit log refresh remains */

    cui_destroy(ui);
    puts("PASS: panel buttons and welcome rows keep distinct CUI ids; middle-row click opens its own folder; workspace refresh hides without a folder");
    return 0;
}
