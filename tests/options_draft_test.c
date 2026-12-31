/* 0083 S1 选项对话框草稿管线 headless 回归：
   1) 取消＝零回写：草稿改动不落 prefs、不落盘；
   2) 应用＝校验通过后整表回写并落盘一次，窗口保持打开；
   3) 模型未变更＝不触发 Agent 重建（哨兵指针原样保留）；
   4) 校验失败＝提示且不回写；
   5) 模型真实变更且会话在跑＝应用被重建确认挂起；无会话＝直接提交；
   6) 确定＝提交成功才关窗；
   7) 圆角草稿经"应用"覆写全局主题半径，"取消"零触碰；
   8) CUI__R_ITEM 下限随 radius_panel 比例化（14→8、0→0）；
   9) 0105 S1 导航历史：重开复位、同页去重、前进分支截断、
      编辑器子页联动展开、后退/前进仅移指针;
   10) 0105 S3 树顶搜索：重开复位、空查询恒过、大小写不敏感子串、
       未命中拒绝、标签前缀只命中该页;
   11) 0115 切④：预览污染后草稿改回保存值再“确定”，运行时表按保存根
       重扫（draft_preview_rescan 被消费，污染不留存）。
   编译（macOS，先 make 出对象；自带 CUI_NO_APP 打桩，故不得链 build/cui.o）：
   见 .temp/run_tests2.sh 的 NO_CUI 分支。
   运行：build/t_options_draft_test <临时目录> */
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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* 哨兵：非 NULL 即“有活会话”。模型未变更路径必须不碰它；模型变更且要提交时
   先清 NULL，避免对假指针调 fc_agent_destroy。 */
#define AGENT_SENTINEL ((fc_agent_session *)(uintptr_t)0xBADF00D)

int main(int argc, char **argv) {
    assert(argc > 1);
    char cfg[FC_PATH_CAP];
    snprintf(cfg, sizeof cfg, "%s/ui-settings.json", argv[1]);
    remove(cfg);

    cui_ctx_desc desc;
    memset(&desc, 0, sizeof desc);
    cui_ctx *ui = cui_create(&desc);
    assert(ui);
    cui_set_viewport(ui, 1200, 780, 1.0f);

    memset(&state, 0, sizeof state);
    state.session.active = -1;
    state.session.pending_close = -1;
    state.session.last_message_key = UI_TEXT_COUNT;
    state.prefs.preferences = ui_default_settings();
    /* 预置探测结果，令 open_options 跳过真实工具链重扫（环境无关）。 */
    strcpy(state.session.toolchains.kits[0].cc, "/usr/bin/cc");
    strcpy(state.session.toolchains.kits[0].cxx, "/usr/bin/c++");
    strcpy(state.session.toolchains.kits[0].version, "stub 1.0");
    strcpy(state.session.toolchains.cmake, "/usr/bin/cmake");
    state.session.toolchains.count = 1;
    snprintf(state.prefs.preferences_path, sizeof state.prefs.preferences_path, "%s", cfg);
    state.prefs.preferences_ready = true;
    ui_settings baseline = state.prefs.preferences;

    /* 1) 取消零回写 */
    open_options(&state);
    state.dlg.draft.tab_size = 2;
    snprintf(state.dlg.draft.generator, sizeof state.dlg.draft.generator, "%s", "Ninja");
    snprintf(state.dlg.draft.git_path, sizeof state.dlg.draft.git_path, "%s", "/usr/bin/git");
    options_cancel(&state);
    assert(!state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.prefs.preferences.tab_size == baseline.tab_size);
    assert(state.prefs.preferences.generator[0] == 0);
    assert(state.prefs.preferences.git_path[0] == 0);
    ui_settings disk;
    assert(!ui_load_settings(cfg, &disk));   /* 取消不得落盘 */

    /* 2+3+6) 应用回写落盘、Agent 哨兵不碰、确定才关窗 */
    open_options(&state);
    state.dlg.draft.tab_size = 2;
    snprintf(state.dlg.draft.generator, sizeof state.dlg.draft.generator, "%s", "Ninja");
    state.agent.agent = AGENT_SENTINEL;
    options_apply(&state, ui, false);
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);        /* “应用”不关窗 */
    assert(state.prefs.preferences.tab_size == 2);
    assert(!strcmp(state.prefs.preferences.generator, "Ninja"));
    assert(state.agent.agent == AGENT_SENTINEL);      /* 模型未变不重建 */
    assert(ui_load_settings(cfg, &disk) && disk.tab_size == 2);
    assert(!strcmp(disk.generator, "Ninja"));
    options_apply(&state, ui, true);                  /* 无改动再点“确定” */
    assert(!state.dlg.open[FC_DIALOG_OPTIONS]);       /* 提交成功才关窗 */
    assert(state.agent.agent == AGENT_SENTINEL);

    /* 4) 校验失败＝零回写、保持开窗 */
    open_options(&state);
    state.dlg.draft.tab_size = 99;                    /* 越界，触发预检失败 */
    state.prefs.preferences.tab_size = 3;             /* 失败后必须保持此值 */
    options_apply(&state, ui, true);
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.dlg.open[FC_DIALOG_AGENT_REBUILD] == false);
    assert(state.prefs.preferences.tab_size == 3);

    /* 5) 模型变更：有活会话＝确认挂起，取消确认则草稿保留、prefs 不动 */
    state.prefs.preferences.model_count = 0;
    state.prefs.preferences.default_model = -1;
    open_options(&state);
    state.dlg.draft.model_count = 1;
    state.dlg.draft.default_model = 0;
    fc_model *m = &state.dlg.draft.models[0];
    snprintf(m->name, sizeof m->name, "%s", "t-model");
    m->provider = FC_AGENT_OPENAI;
    snprintf(m->base_url, sizeof m->base_url, "%s", "https://api.invalid.test/v1");
    snprintf(m->api_key, sizeof m->api_key, "%s", "k");
    snprintf(m->model, sizeof m->model, "%s", "gpt-test");
    state.agent.agent = AGENT_SENTINEL;
    options_apply(&state, ui, true);
    assert(state.dlg.open[FC_DIALOG_AGENT_REBUILD]);  /* 先弹重建确认 */
    assert(state.dlg.options_pending_close);          /* “确定”路径：确认后顺带关窗 */
    assert(state.prefs.preferences.model_count == 0); /* 提交被挂起 */
    /* 确认框“取消”＝中止本次应用，选项窗与草稿保留 */
    state.dlg.open[FC_DIALOG_AGENT_REBUILD] = false;
    state.dlg.options_pending_close = false;
    assert(state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(state.dlg.draft.model_count == 1);
    assert(state.agent.agent == AGENT_SENTINEL);
    /* 确认时假哨兵会喂给 fc_agent_destroy；按对话框语义（fc_agent_destroy
       后重建），测试以 NULL 会话验证“确定”续做提交。 */
    state.agent.agent = NULL;
    options_commit(&state, ui, true);
    assert(state.prefs.preferences.model_count == 1);
    assert(!strcmp(state.prefs.preferences.models[0].name, "t-model"));
    assert(!state.dlg.open[FC_DIALOG_OPTIONS]);
    assert(ui_load_settings(cfg, &disk) && disk.model_count == 1);
    assert(disk.default_model == 0);

    /* 7) 0105 R1 圆角生效链：应用＝草稿半径覆写全局主题并落盘；取消＝零触碰 */
    open_options(&state);
    state.dlg.draft.radius_control = 2;
    state.dlg.draft.radius_panel = 3;
    state.dlg.draft.radius_surface = 4;
    options_apply(&state, ui, true);
    assert(state.prefs.preferences.radius_control == 2);
    assert(ui_load_settings(cfg, &disk) && disk.radius_surface == 4);
    assert(cui_theme_get(ui)->radius_control == 2.0f &&
           cui_theme_get(ui)->radius_panel == 3.0f &&
           cui_theme_get(ui)->radius_surface == 4.0f);
    open_options(&state);
    state.dlg.draft.radius_control = 9;
    options_cancel(&state);
    assert(cui_theme_get(ui)->radius_control == 2.0f);
    assert(state.prefs.preferences.radius_control == 2);

    /* 8) 0105 R2 CUI 补丁：CUI__R_ITEM 下限随 radius_panel 比例化，
       默认档 14 观感不变（＝8），直角档 0 行圆角归零 */
    cui_theme_get(ui)->radius_panel = 14.0f;
    assert(CUI__R_ITEM(ui) == 8.0f);
    cui_theme_get(ui)->radius_panel = 0.0f;
    assert(CUI__R_ITEM(ui) == 0.0f);
    cui_theme_get(ui)->radius_panel = 6.0f;
    assert(CUI__R_ITEM(ui) == CUI_MAX(6.0f * 0.43f, 0.0f));

    /* 9) 0108 导航历史管线（扁平七页：0 外观 1 工具链 2 编辑器 3 运行 4 模型 5 Git 6 高级） */
    open_options(&state);
    assert(state.dlg.options_page == 0);
    assert(state.dlg.opt_hist_n == 1 && state.dlg.opt_hist_pos == 0);
    options_goto(&state, 1);
    options_goto(&state, 1);                          /* 同页重复：零追加 */
    assert(state.dlg.opt_hist_n == 2 && state.dlg.options_page == 1);
    options_goto(&state, 2);                          /* 编辑器合并页 */
    assert(state.dlg.options_page == 2);
    options_step(&state, -1);
    assert(state.dlg.options_page == 1 && state.dlg.opt_hist_pos == 1);
    options_step(&state, -1);
    assert(state.dlg.options_page == 0 && state.dlg.opt_hist_pos == 0);
    options_step(&state, -1);                         /* 顶格后退：不动 */
    assert(state.dlg.opt_hist_pos == 0);
    options_step(&state, 1);
    assert(state.dlg.options_page == 1 && state.dlg.opt_hist_n == 3); /* 前进不生新史 */
    options_goto(&state, 6);                          /* 新导航截断前进分支（高级页） */
    assert(state.dlg.opt_hist_n == 3 && state.dlg.opt_hist_pos == 2);
    assert(state.dlg.options_page == 6);
    /* 高级页草稿：dev_mode/log_level 经"应用"回写 prefs 并触发 log_apply，
       "取消"零回写（日志配置真源是 prefs，log_apply 以 prefs 为准）。 */
    state.agent.agent = NULL;
    open_options(&state);
    state.dlg.draft.dev_mode = 1;
    state.dlg.draft.log_level = 2;
    options_apply(&state, ui, false);
    assert(state.prefs.preferences.dev_mode == 1);
    assert(state.prefs.preferences.log_level == 2);
    assert(ui_load_settings(cfg, &disk) && disk.dev_mode == 1 && disk.log_level == 2);

    /* 10) 0105 S3 树顶搜索：重开复位＋页面级匹配语义 */
    strcpy(state.dlg.opt_search, "git");
    open_options(&state);
    assert(state.dlg.opt_search[0] == 0);          /* 搜索态不跨会话保留 */
    assert(opt_nav_match(UI_GIT_PAGE, ""));        /* 空查询恒过 */
    strcpy(state.dlg.opt_search, "git");
    assert(opt_nav_match(UI_GIT_PAGE, state.dlg.opt_search));
    strcpy(state.dlg.opt_search, "GIT");
    assert(opt_nav_match(UI_GIT_PAGE, state.dlg.opt_search));  /* ASCII 大小写不敏感 */
    strcpy(state.dlg.opt_search, "gitx");
    assert(!opt_nav_match(UI_GIT_PAGE, state.dlg.opt_search));
    assert(!opt_nav_match(UI_RUN_PAGE, state.dlg.opt_search));
    /* 查询＝某标签前缀时只命中该页（页面级过滤，不跨语言误伤） */
    snprintf(state.dlg.opt_search, sizeof state.dlg.opt_search, "%.3s",
             fc_text(UI_MODEL_PAGE));
    assert(opt_nav_match(UI_MODEL_PAGE, state.dlg.opt_search));
    assert(!opt_nav_match(UI_TOOLCHAIN_PAGE, state.dlg.opt_search));

    /* 11) 0115 切④：预览污染后草稿改回保存值再“确定”，运行时表必须重扫。
       场景：保存值＝rootA；用户曾钉到别的目录点“重新检测”（运行时表变成
       别的根的产物并置 draft_preview_rescan），随后把草稿改回 rootA 再点
       “确定”。此时 kit_changed 为假（草稿==保存值）但污染仍在，确定须按
       保存根重扫，否则污染表留存到重启。 */
    {
        char rootA[FC_PATH_CAP];
        assert(snprintf(rootA, sizeof rootA, "%s/rootA", argv[1]) < (int)sizeof rootA);
        assert(!mkdir(rootA, 0777) || errno == EEXIST);
        snprintf(state.prefs.preferences.compiler_root,
                 sizeof state.prefs.preferences.compiler_root, "%s", rootA);
        /* 模拟预览污染落点：运行时表是别的根（rootB）的产物。 */
        strcpy(state.session.toolchains.kits[0].cc, "/B/bin/gcc");
        strcpy(state.session.toolchains.kits[0].cxx, "/B/bin/g++");
        strcpy(state.session.toolchains.cmake, "POLLUTED");
        open_options(&state);
        state.dlg.draft_preview_rescan = true;  /* 预览已发生并已被改回 */
        options_commit(&state, ui, true);
        assert(!state.dlg.open[FC_DIALOG_OPTIONS]);       /* 确定关窗 */
        assert(!state.dlg.draft_preview_rescan);          /* 标志被消费 */
        int polluted = !strcmp(state.session.toolchains.cmake, "POLLUTED") ||
            (state.session.toolchains.count == 1 &&
             !strcmp(state.session.toolchains.kits[0].cc, "/B/bin/gcc"));
        assert(!polluted); /* 运行时表已按保存根重建，预览残留不再留存 */
    }

    puts("PASS: options draft pipeline — cancel no-op, apply persists, validate gate, model-change confirm defers, OK closes, preview pollution cleared on OK");
    cui_destroy(ui);
    return 0;
}
