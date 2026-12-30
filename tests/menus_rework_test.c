/* 0083 S3：顶层菜单重排的无头回归——七菜单结构、编辑菜单延后命令回投、
   运行菜单输出单切换项、Git 顶层化、工具瘦身、视图承接标签切换、文件最近项目。 */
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
static void frame(void) {
    cui_begin_frame(ui, 1.0f / 60);
    apply_text_scale(&state, ui);
    draw_frame(ui, NULL);
    cui_end_frame(ui);
}

static bool rect_for_text(const char *s, cui_rect *r) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strcmp(n->text, s)) { *r = n->rect; return true; }
    }
    return false;
}

/* 等浮层动画落位后再取条目 rect，最多 20 帧 */
static bool item_rect(const char *s, cui_rect *r) {
    for (int i = 0; i < 20; i++) {
        if (rect_for_text(s, r)) return true;
        frame();
    }
    return rect_for_text(s, r);
}

static void click_rect(cui_rect r) {
    float x = r.x + r.w / 2, y = r.y + r.h / 2;
    cui_input_mouse_move(ui, x, y); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true); frame();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); frame();
    frame();
}

static void close_menus(void) {
    /* 点正文空白处收起任何浮层菜单 */
    cui_push_id_int(ui, (int)state.session.tabs[0]->id);
    cui_id id = cui_make_id(ui, "source") ^ 0xED1B0D1u;
    cui_pop_id(ui);
    cui_rect ed = {0};
    for (int i = 0; i < ui->node_count; i++)
        if (ui->nodes[i].id == id) { ed = ui->nodes[i].rect; break; }
    assert(ed.w > 0);
    click_rect((cui_rect){ ed.x + ed.w / 2, ed.y + ed.h - 4, 10, 2 });
    for (int i = 0; i < 20; i++) frame();
}

static void open_menu(const char *label) {
    close_menus();
    cui_rect r;
    assert(rect_for_text(label, &r));
    click_rect(r);
    for (int i = 0; i < 5; i++) frame();
}

/* 条目激活后菜单已自动收起；此变体不点正文，避免折叠选区。 */
static void open_menu_quiet(const char *label) {
    cui_rect r;
    assert(rect_for_text(label, &r));
    click_rect(r);
    for (int i = 0; i < 5; i++) frame();
}

static void hover_rect(cui_rect r) {
    cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2);
    frame();
}

static cui__ed_state *ed_state(void) {
    cui_push_id_int(ui, (int)state.session.tabs[0]->id);
    cui__ed_state *s = cui__ed_get(ui, "source");
    cui_pop_id(ui);
    return s;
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
    new_file(&state, FC_C);
    cui_set_viewport(ui, 1200, 780, 1);
    for (int i = 0; i < 4; i++) frame();

    /* A. 顶层结构：文件/编辑/视图/运行/Git/工具/帮助，横排递增；旧“窗口”菜单已删 */
    const ui_text_key tops[7] = { UI_FILE, UI_EDIT_MENU, UI_VIEW, UI_RUN_MENU,
                                  UI_GIT_MENU, UI_TOOLS_MENU, UI_HELP };
    cui_rect tr[7];
    for (int i = 0; i < 7; i++) {
        assert(rect_for_text(T(&state, tops[i]), &tr[i]));
        if (i) assert(tr[i].x > tr[i - 1].x);
    }
    cui_rect gone;
    assert(!rect_for_text("窗口", &gone));
    assert(!rect_for_text("Window", &gone));

    /* B. 编辑菜单：条目齐全；无历史时“撤销”禁用（点击不改状态） */
    open_menu(T(&state, UI_EDIT_MENU));
    cui_rect undo, redo, cut, copy, selall, find;
    assert(item_rect(T(&state, UI_CTX_UNDO), &undo));
    assert(item_rect(T(&state, UI_CTX_REDO), &redo));
    assert(item_rect(T(&state, UI_CTX_CUT), &cut));
    assert(item_rect(T(&state, UI_CTX_COPY), &copy));
    assert(item_rect(T(&state, UI_CTX_SELECT_ALL), &selall));
    assert(item_rect(T(&state, UI_CTX_FIND), &find));
    assert(undo.y < redo.y && redo.y < cut.y && cut.y < copy.y && copy.y < find.y);
    size_t before = strlen(state.session.tabs[0]->doc.text);
    click_rect(undo);
    frame();
    assert(state.ui.edit_cmd == 0);           /* 禁用项不挂命令 */
    assert(strlen(state.session.tabs[0]->doc.text) == before);

    /* C. 全选 → 剪切（真实改动入历史）→ 撤销回投，全走 perform_action 单路径 */
    open_menu(T(&state, UI_EDIT_MENU));
    assert(item_rect(T(&state, UI_CTX_SELECT_ALL), &selall));
    click_rect(selall);
    frame();
    assert(state.ui.edit_cmd == 0);           /* 命令已在 draw_editor 作用域消费 */
    cui__ed_state *st = ed_state();
    assert(st->ed.anchor == 0 &&
           st->ed.cursor == (int)strlen(state.session.tabs[0]->doc.text));
    open_menu_quiet(T(&state, UI_EDIT_MENU));
    assert(item_rect(T(&state, UI_CTX_CUT), &cut));
    click_rect(cut);
    for (int i = 0; i < 3; i++) frame();      /* 编辑器缓冲回写 doc.text 需下一帧 */
    assert(strlen(state.session.tabs[0]->doc.text) == 0);
    for (int i = 0; i < 3; i++) frame();      /* 让 undo 可用性快照刷新 */
    open_menu(T(&state, UI_EDIT_MENU));
    assert(item_rect(T(&state, UI_CTX_UNDO), &undo));
    click_rect(undo);
    for (int i = 0; i < 3; i++) frame();
    assert(strlen(state.session.tabs[0]->doc.text) == before);

    /* D. 查找：edit_find 置位与消费 */
    perform_action(&state, ui, FC_ACTION_EDIT_FIND);
    assert(state.ui.edit_find);
    frame();
    assert(!state.ui.edit_find);

    /* E. 运行菜单：输出合并为单切换项，标签随状态翻转 */
    assert(!state.ui.bottom_visible);
    open_menu(T(&state, UI_RUN_MENU));
    assert(item_rect(T(&state, UI_SHOW_OUTPUT), &cut));
    assert(!rect_for_text(T(&state, UI_HIDE_OUTPUT), &gone));
    click_rect(cut);
    assert(state.ui.bottom_visible);
    open_menu(T(&state, UI_RUN_MENU));
    assert(item_rect(T(&state, UI_HIDE_OUTPUT), &cut));
    assert(!rect_for_text(T(&state, UI_SHOW_OUTPUT), &gone));
    click_rect(cut);
    assert(!state.ui.bottom_visible);

    /* F. Git 顶层菜单：非仓库时面板/历史/暂存/推送/拉取禁用，初始化可点（不实际点） */
    open_menu(T(&state, UI_GIT_MENU));
    assert(item_rect(T(&state, UI_GIT_PANEL), &undo));
    assert(item_rect(T(&state, UI_GIT_LOG_PANEL), &redo));
    assert(item_rect(T(&state, UI_GIT_INIT_REPO), &cut));
    assert(item_rect(T(&state, UI_GIT_STAGE_ALL), &copy));
    assert(item_rect(T(&state, UI_GIT_PUSH), &selall));
    assert(item_rect(T(&state, UI_GIT_PULL), &find));
    bool vis0 = state.ui.git_panel_visible;
    click_rect(undo);                          /* 禁用项：点击无效 */
    assert(state.ui.git_panel_visible == vis0);

    /* G. 工具菜单已瘦身：仅剩选项，Git 项不再出现于此 */
    open_menu(T(&state, UI_TOOLS_MENU));
    assert(item_rect(T(&state, UI_OPTIONS), &cut));
    assert(!rect_for_text(T(&state, UI_GIT_PUSH), &gone));

    /* H. 视图菜单：承接标签切换项，快捷键文案走 Cmd/Ctrl 分支 */
    open_menu(T(&state, UI_VIEW));
    assert(item_rect(T(&state, UI_NEXT_TAB), &cut));
    assert(item_rect(T(&state, UI_PREV_TAB), &copy));
    char want[32];
    snprintf(want, sizeof want, "%s PageDown",
             CUI_MOD_PRIMARY == CUI_MOD_SUPER ? "Cmd" : "Ctrl");
    assert(item_rect(want, &selall));          /* 提示文案同走主修饰键 */
    assert(!rect_for_text(T(&state, UI_CLOSE_ALL_MENU), &gone)); /* 关全部只在文件菜单 */

    /* I. 文件菜单：最近打开为子菜单——主菜单体只有触发行，路径与清空项在右侧子层 */
    open_menu(T(&state, UI_FILE));
    assert(item_rect(T(&state, UI_RECENT_PROJECTS), &cut));
    assert(state.prefs.preferences.recent_count == 0);
    assert(item_rect(T(&state, UI_EXIT), &copy));
    assert(copy.y > cut.y);                       /* 退出紧跟触发行，不被条目挤出 */

    snprintf(state.prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", "/work/one");
    snprintf(state.prefs.preferences.recent_folders[1], FC_PATH_CAP, "%s", "/work/two");
    state.prefs.preferences.recent_count = 2;
    open_menu(T(&state, UI_FILE));
    assert(item_rect(T(&state, UI_RECENT_PROJECTS), &cut));
    cui_rect one, two, clear;
    assert(!rect_for_text("/work/one", &one));    /* 未展开时路径不在主菜单体 */
    hover_rect(cut);
    assert(item_rect("/work/one", &one));         /* 悬停若干帧后子菜单展开 */
    assert(item_rect("/work/two", &two));
    assert(item_rect(T(&state, UI_CLEAR_RECENT), &clear));
    assert(one.x > cut.x + cut.w);                /* 子菜单在触发行右侧 */
    assert(clear.y < one.y);                      /* 首项是清空记录 */
    assert(one.y > cut.y && two.y > one.y);       /* 路径整体下移，最新在前 */

    hover_rect(clear);                            /* 浮层动画中先落位，再点 */
    frame(); frame();
    click_rect(clear);                            /* 清空打开记录 */
    for (int i = 0; i < 4; i++) frame();
    assert(state.prefs.preferences.recent_count == 0);
    assert(!rect_for_text("/work/one", &one));    /* 条目点击后子菜单随主菜单收起 */

    open_menu(T(&state, UI_FILE));
    assert(item_rect(T(&state, UI_RECENT_PROJECTS), &cut));
    /* 未悬停即不展开：清空项也不该出现在主菜单体里 */
    assert(!rect_for_text(T(&state, UI_CLEAR_RECENT), &two));
    hover_rect(cut);
    assert(item_rect(T(&state, UI_NO_RECENT), &one));    /* 空列表只剩占位 */
    assert(item_rect(T(&state, UI_CLEAR_RECENT), &two)); /* 清空项恒为首项 */
    assert(two.y < one.y);

    close_menus();

    /* J. 0114：最近打开子菜单的键盘导航——键高亮停留触发展开（与鼠标 dwell
       同阈值）、Enter 定向到子层（父层先 take 挡住触发行、子层块内 post 回放）、
       Esc 收子层而父菜单保持、帧戳灭跨开的残留高亮。 */
    {
        snprintf(state.prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", "/kbd/one");
        snprintf(state.prefs.preferences.recent_folders[1], FC_PATH_CAP, "%s", "/kbd/two");
        state.prefs.preferences.recent_count = 2;
        open_menu(T(&state, UI_FILE));

        /* J1 键高亮移到触发行：DOWN 循环直至键 dwell 自动展开子层——
           命中触发行后 2 帧开层并 prime 首项，slot 随即为子层首条（清空）
           占据，不能再用触发行标签做命中判定。 */
        for (int i = 0; i < 24 && !cui_kbd_highlighted(ui, T(&state, UI_CLEAR_RECENT)); i++) {
            cui_input_key(ui, CUI_KEY_DOWN, true, 0);
            frame();
            cui_input_key(ui, CUI_KEY_DOWN, false, 0);
            frame();
        }
        assert(cui_kbd_highlighted(ui, T(&state, UI_CLEAR_RECENT)));

        /* J2 dwell：高亮停留数帧后子层展开，路径出现在触发行右侧 */
        for (int i = 0; i < 4 && !rect_for_text("/kbd/one", &one); i++) frame();
        assert(rect_for_text("/kbd/one", &one));
        assert(rect_for_text(T(&state, UI_CLEAR_RECENT), &clear));
        assert(one.x > cut.x + cut.w);

        /* J3 Enter 定向：命中的应是子层首条（清空打开记录）——recent 归零即证
           走了子层路径（父层触发行吃 Enter 只会关整菜单、recent 不动） */
        cui_input_key(ui, CUI_KEY_ENTER, true, 0);
        frame();
        cui_input_key(ui, CUI_KEY_ENTER, false, 0);
        for (int i = 0; i < 20 && rect_for_text(T(&state, UI_NEW), &gone); i++) frame();
        assert(state.prefs.preferences.recent_count == 0);
        assert(!rect_for_text(T(&state, UI_NEW), &gone));

        /* J4 Esc 收子层：子层条目消失而父菜单体仍在 */
        snprintf(state.prefs.preferences.recent_folders[0], FC_PATH_CAP, "%s", "/kbd/esc");
        state.prefs.preferences.recent_count = 1;
        open_menu(T(&state, UI_FILE));
        for (int i = 0; i < 24 && !cui_kbd_highlighted(ui, T(&state, UI_CLEAR_RECENT)); i++) {
            cui_input_key(ui, CUI_KEY_DOWN, true, 0);
            frame();
            cui_input_key(ui, CUI_KEY_DOWN, false, 0);
            frame();
        }
        for (int i = 0; i < 4 && !rect_for_text("/kbd/esc", &one); i++) frame();
        assert(rect_for_text("/kbd/esc", &one));
        cui_input_key(ui, CUI_KEY_ESCAPE, true, 0);
        frame();
        cui_input_key(ui, CUI_KEY_ESCAPE, false, 0);
        for (int i = 0; i < 20 && rect_for_text("/kbd/esc", &one); i++) frame();
        assert(!rect_for_text("/kbd/esc", &one));
        assert(rect_for_text(T(&state, UI_NEW), &copy));
        close_menus();

        /* J5 帧戳防残留：键高亮记录在菜单关闭后成为陈值，重开不得因此展开 */
        open_menu(T(&state, UI_FILE));
        for (int i = 0; i < 6; i++) frame();
        assert(!rect_for_text("/kbd/esc", &one));
        close_menus();
    }

    puts("PASS: menubar rework headless regression (recent submenu opens and drives from the keyboard; Enter routes to the submenu layer while Esc keeps the parent menu)");
    return 0;
}
