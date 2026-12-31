/* 工作区状态切换/恢复集成测试：包含 main.c，直接驱动 apply_workspace。
   编译（macOS，先 make 出 cui.o 等）：
   clang -std=c99 -O2 -Wall -Wextra -Ithird_party/cui -Ithird_party/cjson \
     -c tests/workspace_state_flow_test.c -o build/workspace_state_flow_test.o
   clang build/workspace_state_flow_test.o build/single_file.o build/process.o \
     build/log.o build/project.o build/ui_settings.o build/font_support.o \
     build/shortcuts.o build/toolchain.o build/git.o build/agent.o \
     build/workspace_state.o build/workspace_files.o build/cJSON.o build/cui.o \
     -o build/workspace_state_flow_test -framework Cocoa -framework QuartzCore \
     -framework CoreGraphics -framework OpenGL -liconv -pthread
   运行：build/workspace_state_flow_test <临时目录> */
#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <errno.h>
#include <sys/stat.h>

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static bool file_exists(const char *path) {
    struct stat st;
    return !stat(path, &st);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char dir_a[FC_PATH_CAP], dir_b[FC_PATH_CAP], src_a[FC_PATH_CAP], ws[FC_PATH_CAP];
    assert(snprintf(dir_a, sizeof dir_a, "%s/projA", argv[1]) < (int)sizeof dir_a);
    assert(snprintf(dir_b, sizeof dir_b, "%s/projB", argv[1]) < (int)sizeof dir_b);
    assert(snprintf(src_a, sizeof src_a, "%s/src", dir_a) < (int)sizeof src_a);
    assert(!mkdir(dir_a, 0777) || errno == EEXIST);
    assert(!mkdir(dir_b, 0777) || errno == EEXIST);
    assert(!mkdir(src_a, 0777) || errno == EEXIST);
    char main_c[FC_PATH_CAP], readme[FC_PATH_CAP], other_c[FC_PATH_CAP];
    assert(snprintf(main_c, sizeof main_c, "%s/src/main.c", dir_a) < (int)sizeof main_c);
    assert(snprintf(readme, sizeof readme, "%s/readme.md", dir_a) < (int)sizeof readme);
    assert(snprintf(other_c, sizeof other_c, "%s/other.c", dir_b) < (int)sizeof other_c);
    write_file(main_c, "int main(void) { return 0; }\n");
    write_file(readme, "# note\n");
    write_file(other_c, "int x;\n");

    app_state *a = calloc(1, sizeof *a);
    assert(a);
    a->session.active = -1;
    a->session.pending_close = -1;
    a->prefs.preferences = ui_default_settings();
    a->session.last_message_key = UI_TEXT_COUNT;

    /* 首次打开 A：无状态文件 → 默认布局 */
    apply_workspace(a, dir_a);
    assert(!strcmp(a->session.workspace, dir_a));
    assert(a->ui.sidebar_ratio == 0.22f && !a->ui.bottom_visible);
    assert(a->session.count == 0 && a->session.active == -1);

    /* 布置 A 的使用状态：两个文件 tab（其一开 MD 预览）、一个脏未命名 tab、目录展开 */
    open_path(a, main_c);
    open_path(a, readme);
    set_md_preview(a, current(a), true);
    new_file(a, FC_C);
    assert(a->session.count == 3 && a->session.tabs[2]->doc.dirty);
    a->ui.sidebar_ratio = 0.35f;
    a->ui.agent_ratio = 0.8f;
    a->ui.bottom_visible = true;
    a->ui.project_panel_visible = true;
    snprintf(ws, sizeof ws, "%s/src", dir_a);
    bool *expanded = folder_open(a, ws);
    assert(expanded);
    *expanded = true;

    /* 切到 B：先为 A 落盘，再关闭干净 tab（脏 tab 保留），B 无状态 → 默认布局
       （0115 切①：预置在途作业，断言切换工作区时置停） */
    g_job.active = 1;
    g_job.cancel = 0;
    apply_workspace(a, dir_b);
    assert(g_job.cancel == 1); /* 在途构建/运行作业获停 */
    g_job.cancel = 0;
    char json_path[FC_PATH_CAP];
    assert(snprintf(json_path, sizeof json_path, "%s/.fangcun/workspace.json", dir_a)
           < (int)sizeof json_path);
    assert(file_exists(json_path));
    assert(a->session.count == 1 && a->session.tabs[0]->doc.dirty); /* 仅剩脏标签 */
    assert(a->ui.sidebar_ratio == 0.22f && !a->ui.bottom_visible && !a->ui.agent_panel_visible);
    assert(a->session.folder_count == 0);

    /* 回到 A：布局、面板、目录树与标签页全部恢复，脏标签仍在（脏 1 + 恢复 2）
       （0115 切①：再次切换同样置停） */
    g_job.cancel = 0;
    apply_workspace(a, dir_a);
    assert(g_job.cancel == 1);
    g_job.cancel = 0;
    g_job.active = 0;
    assert(a->session.count == 3);
    bool saw_main = false, saw_md = false;
    for (int i = 0; i < a->session.count; i++) {
        if (!strcmp(a->session.tabs[i]->doc.path, main_c)) saw_main = true;
        if (!strcmp(a->session.tabs[i]->doc.path, readme)) {
            saw_md = true;
            assert(a->session.tabs[i]->md_preview); /* MD 预览恢复 */
            assert(a->session.active == i);          /* 活动标签 = 离开时的 readme */
        }
    }
    assert(saw_main && saw_md);
    assert(a->ui.sidebar_ratio == 0.35f && a->ui.agent_ratio == 0.8f);
    assert(a->ui.bottom_visible && a->ui.project_panel_visible);
    expanded = folder_open(a, ws);
    assert(expanded && *expanded);

    /* tab 关闭动作即时落盘：只改比例不触发写，删 tab 触发 */
    fc_ws_state probe;
    assert(fc_ws_load(dir_a, &probe) && probe.tab_count == 2);
    int idx = -1;
    for (int i = 0; i < a->session.count; i++)
        if (a->session.tabs[i]->doc.has_path && !strcmp(a->session.tabs[i]->doc.path, main_c)) idx = i;
    assert(idx >= 0);
    a->ui.sidebar_ratio = 0.5f;
    remove_tab(a, idx); /* 关闭 main_c 标签 → 落盘，带路径的只剩 readme */
    assert(fc_ws_load(dir_a, &probe) && probe.tab_count == 1);
    assert(!strcmp(probe.tabs[0].path, "readme.md"));
    assert(probe.sidebar_ratio == 0.5f); /* 落盘发生在 remove_tab 内 */

    /* 状态文件可移植性：同一相对路径，换个位置打开也认 */
    char proj_a2[FC_PATH_CAP];
    assert(snprintf(proj_a2, sizeof proj_a2, "%s/projA_copy", argv[1]) < (int)sizeof proj_a2);
    char cmd[FC_PATH_CAP * 2];
    assert(snprintf(cmd, sizeof cmd, "cp -R \"%s\" \"%s\"", dir_a, proj_a2) < (int)sizeof cmd);
    assert(!system(cmd));
    apply_workspace(a, proj_a2);
    bool found = false;
    for (int i = 0; i < a->session.count; i++) {
        size_t len = strlen(proj_a2);
        if (!strncmp(a->session.tabs[i]->doc.path, proj_a2, len) &&
            !strcmp(a->session.tabs[i]->doc.path + len, "/readme.md")) found = true;
    }
    assert(found); /* 复制后的项目目录同样恢复出 readme tab */

    /* git 仓库且未忽略 .fangcun/ 时触发确认弹窗；git 不可用则静默跳过 */
    char repo[FC_PATH_CAP];
    assert(snprintf(repo, sizeof repo, "%s/repo", argv[1]) < (int)sizeof repo);
    assert(!mkdir(repo, 0777) || errno == EEXIST);
    char cmd2[FC_PATH_CAP + 32];
    assert(snprintf(cmd2, sizeof cmd2, "cd \"%s\" && git init -q .", repo) < (int)sizeof cmd2);
    if (!system(cmd2)) {
        assert(fc_git_check_ignored("git", repo, ".fangcun") == 0);
        apply_workspace(a, repo);
        assert(a->ws.ws_ignore_ask); /* 首次打开未被忽略的仓库 → 询问 */
        /* 模拟“不加入”并记住：再来不弹 */
        a->ws.ws_ignore_ask = false;
        a->ws.ws_ignore_asked = true;
        ws_persist(a);
        apply_workspace(a, dir_b);
        apply_workspace(a, repo);
        assert(!a->ws.ws_ignore_ask);
        apply_workspace(a, dir_b);
        /* 模拟“加入”：check-ignore 生效后即使忘掉选择也不再弹 */
        assert(fc_ws_update_gitignore(repo));
        assert(fc_git_check_ignored("git", repo, ".fangcun") == 1);
        fc_ws_state pr;
        assert(fc_ws_load(repo, &pr));
        pr.ignore_asked = false;
        assert(fc_ws_save(repo, &pr));
        apply_workspace(a, repo);
        assert(!a->ws.ws_ignore_ask);
    } else {
        puts("note: git unavailable, prompt path not exercised");
    }

    /* 弹窗渲染冒烟：全局 state 打开 ws_ignore_ask，隐藏窗口连续绘帧 */
    memset(&state, 0, sizeof state);
    state.session.active = -1;
    state.session.pending_close = -1;
    state.session.last_message_key = UI_TEXT_COUNT;
    state.prefs.preferences = ui_default_settings();
    state.ws.ws_ignore_ask = true;
    app = cui_app_create(&(cui_app_desc){ .title = "ws dialog smoke", .hidden = true,
                                        .continuous = true, .no_vsync = true });
    assert(app);
    for (int frame = 0; frame < 3; frame++) {
        cui_app_frame(app);
        draw_frame(cui_app_ui(app), NULL);
    }
    cui_app_destroy(app);
    app = NULL;

    /* 0115 切①：关闭文件夹同样置停在途作业 */
    g_job.active = 1;
    g_job.cancel = 0;
    close_folder(a);
    assert(g_job.cancel == 1);
    g_job.active = 0;
    g_job.cancel = 0;

    while (a->session.count) remove_tab(a, a->session.count - 1);
    free(a);
    puts("PASS: workspace save-on-switch, clean-tab close with dirty keep, layout/tabs/"
         "folders/md/active restore, persist-on-tab-edit, portable rel paths, "
         "gitignore prompt gating, dialog render, job stop on switch/close");
    return 0;
}
