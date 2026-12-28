#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <errno.h>
#include <sys/stat.h>

/* 0081：构建/运行改为异步任务，测试里自旋泵送直到 worker 收尾。 */
static void wait_job(app_state *a) {
    for (int spin = 0; g_job.active && spin < 10000; spin++) {
        struct timespec nap = { 0, 20 * 1000000L };
        job_pump(a);
        nanosleep(&nap, NULL);
    }
    assert(!g_job.active);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    app_state *a = calloc(1, sizeof *a);
    assert(a);
    a->active = -1;
    a->pending_close = -1;
    a->preferences = ui_default_settings();
    a->last_message_key = UI_TEXT_COUNT;
    assert(text_scale(a) == 1.0f);
    set_text_zoom(a, NULL, 8);
    assert(a->text_zoom_step == 5);
    set_text_zoom(a, NULL, -8);
    assert(a->text_zoom_step == -3);
    set_text_zoom(a, NULL, 0);
    assert(a->text_zoom_step == 0);
    cui_app *zoom_app = cui_app_create(&(cui_app_desc){ .title = "Zoom test", .hidden = true });
    assert(zoom_app);
    cui_ctx *zoom_ui = cui_app_ui(zoom_app);
    set_text_zoom(a, zoom_ui, 2);
    assert(cui_theme_get(zoom_ui)->font_scale > 1.19f && cui_theme_get(zoom_ui)->font_scale < 1.21f);
    change_theme(a, zoom_app, zoom_ui, UI_THEME_DARK);
    assert(cui_theme_get(zoom_ui)->font_scale > 1.19f && cui_theme_get(zoom_ui)->font_scale < 1.21f);
    set_text_zoom(a, zoom_ui, 0);
    assert(cui_theme_get(zoom_ui)->font_scale == 1.0f);
    cui_app_destroy(zoom_app);

    perform_action(a, NULL, FC_ACTION_NEW_C);
    assert(a->new_page_open && a->new_kind == 0 && a->count == 0);
    create_from_page(a);
    assert(!a->new_page_open && a->count == 1 && a->tabs[0]->doc.language == FC_C);
    perform_action(a, NULL, FC_ACTION_NEW_CPP);
    assert(a->new_page_open && a->new_kind == 1);
    create_from_page(a);
    assert(a->count == 2 && a->tabs[1]->doc.language == FC_CPP);
    perform_action(a, NULL, FC_ACTION_CLOSE_TAB);
    assert(a->count == 2 && a->confirm_close && a->pending_close == 1);
    a->confirm_close = false;
    a->pending_close = -1;
    perform_action(a, NULL, FC_ACTION_TOGGLE_OUTPUT);
    assert(a->bottom_visible);
    perform_action(a, NULL, FC_ACTION_TOGGLE_OUTPUT);
    assert(!a->bottom_visible);
    perform_action(a, NULL, FC_ACTION_ZOOM_IN);
    assert(a->text_zoom_step == 1);
    perform_action(a, NULL, FC_ACTION_ZOOM_RESET);
    assert(a->text_zoom_step == 0);
    remove_tab(a, 1);
    remove_tab(a, 0);

    new_file(a, FC_C);
    assert(a->count == 1 && a->active == 0 && a->tabs[0]->doc.dirty);
    new_file(a, FC_CPP);
    assert(a->count == 2 && a->active == 1 && a->tabs[1]->doc.language == FC_CPP);
    assert(dirty_tabs(a) == 2);
    assert(handle_window_close(a) && a->confirm_exit && a->count == 2);
    a->confirm_exit = false; /* Cancel leaves all documents intact. */
    assert(a->count == 2 && dirty_tabs(a) == 2);
    unsigned first_id = a->tabs[0]->id;
    request_close(a, 0);
    assert(a->confirm_close && a->pending_close == 0 && a->count == 2);
    a->confirm_close = false; /* Cancel does not remove the unsaved document. */
    assert(a->count == 2 && a->tabs[0]->id == first_id);

    char path[FC_PATH_CAP];
    assert(snprintf(path, sizeof path, "%s/example.c", argv[1]) < (int)sizeof path);
    FILE *f = fopen(path, "wb");
    assert(f && fputs("int main(void) { return 0; }\n", f) >= 0 && !fclose(f));
    open_path(a, path);
    assert(a->count == 3 && a->active == 2 && a->tabs[2]->doc.language == FC_C);
    assert(!a->bottom_visible);
    run_file(a);
    wait_job(a);
    assert(a->bottom_visible && a->bottom_tab == 1);
    assert(a->tabs[2]->execution.compile_exit == 0 && a->tabs[2]->execution.run_exit == 0);
    strcpy(a->tabs[2]->doc.text, "int main(void) { return 3; }\n");
    a->tabs[2]->doc.dirty = 1;
    assert(dirty_tabs(a) == 3);
    /* Save All can finish saved-path tabs, but an untitled tab still needs
       a native path choice. Test the saved-path case independently. */
    app_state *saved = calloc(1, sizeof *saved);
    assert(saved);
    saved->active = -1;
    saved->preferences = ui_default_settings();
    saved->last_message_key = UI_TEXT_COUNT;
    open_path(saved, path);
    strcpy(saved->tabs[0]->doc.text, "int main(void) { return 4; }\n");
    saved->tabs[0]->doc.dirty = 1;
    assert(save_all(saved) && !dirty_tabs(saved));
    remove_tab(saved, 0);
    free(saved);
    /* The other tab now observes an external modification and cannot be
       silently overwritten by Save All. */
    assert(!save_all(a) && a->tabs[2]->doc.dirty);
    open_path(a, path);
    assert(a->count == 3 && a->active == 2); /* Reopen selects existing tab. */
    assert(dirty_tabs(a) == 3);
    remove_tab(a, 2);
    assert(a->count == 2 && a->active == 1);
    remove_tab(a, 0);
    assert(a->count == 1 && a->active == 0 && a->tabs[0]->doc.language == FC_CPP);
    remove_tab(a, 0);
    assert(a->count == 0 && a->active == -1);
    assert(!handle_window_close(a));
    new_file(a, FC_C);
    assert(handle_window_close(a) && a->confirm_exit);
    a->exit_approved = true;
    assert(!handle_window_close(a));
    a->exit_approved = false;
    a->confirm_exit = false;
    assert(a->tabs[0]->id != first_id);
    remove_tab(a, 0);
    bool *expanded = folder_open(a, argv[1]);
    assert(expanded && !*expanded);
    *expanded = true;
    assert(folder_open(a, argv[1]) == expanded && *expanded);
    for (int i = 0; i < MAX_TABS; i++) new_file(a, i % 2 ? FC_CPP : FC_C);
    assert(a->count == MAX_TABS);
    new_file(a, FC_C);
    assert(a->count == MAX_TABS && strstr(a->message, "最多"));
    while (a->count) remove_tab(a, a->count - 1);
    free(a);

    /* Project wizard, workspace switch and project-mode F5 (decision 0002). */
    app_state *p = calloc(1, sizeof *p);
    assert(p);
    p->active = -1;
    p->pending_close = -1;
    p->preferences = ui_default_settings();
    p->last_message_key = UI_TEXT_COUNT;
    open_new_page(p, 2);
    assert(p->new_page_open && !p->wizard_name[0] && p->new_kind == 2);
    snprintf(p->wizard_dir, sizeof p->wizard_dir, "%s", argv[1]);
    snprintf(p->wizard_name, sizeof p->wizard_name, "projapp");
    p->wizard_lang = FC_CPP;
    create_from_page(p);
    assert(!p->new_page_open && p->project_mode && fc_project_is_valid(p->workspace));
    assert(p->count == 1 && p->tabs[0]->doc.has_path);
    assert(strstr(p->tabs[0]->doc.path, "src/main.cpp"));
    assert(p->last_message_key == UI_PROJECT_CREATED);
    /* Re-creating the same name conflicts and keeps the page open. */
    open_new_page(p, 2);
    snprintf(p->wizard_dir, sizeof p->wizard_dir, "%s", argv[1]);
    snprintf(p->wizard_name, sizeof p->wizard_name, "projapp");
    create_from_page(p);
    assert(p->new_page_open && p->last_result == FC_CONFLICT);
    p->new_page_open = false;

    int cmake_available;
    {
        char probe[FC_PATH_CAP];
        assert(snprintf(probe, sizeof probe, "%s/probe", argv[1]) < (int)sizeof probe);
        assert(!mkdir(probe, 0777) || errno == EEXIST);
        fc_project_execution probe_exec;
        fc_result r = fc_project_build(probe, "cmake", NULL, NULL, NULL, NULL, NULL, &probe_exec, 2000);
        cmake_available = r == FC_COMPILE_FAILED || r == FC_OK;
        assert(cmake_available || r == FC_CMAKE_MISSING);
    }
    build_run_action(p); /* project workspace: app flow = configure+build+run */
    wait_job(p);
    if (cmake_available) {
        assert(p->bottom_visible && p->bottom_tab == 1);
        assert(p->project_exec.configure_exit == 0 && p->project_exec.build_exit == 0);
        assert(p->project_exec.run_exit == 0);
        assert(strstr(p->project_exec.run_output, "Hello, Fangcun!"));
    }
    /* A non-project workspace keeps the single-file F5 semantics. */
    p->project_mode = false;
    p->bottom_visible = false;
    build_run_action(p);
    wait_job(p);
    assert(p->bottom_visible && p->tabs[p->active]->execution.compile_exit == 0);
    /* F9 compiles without running: a fresh compile, no run stage. */
    p->bottom_visible = false;
    perform_action(p, NULL, FC_ACTION_COMPILE);
    wait_job(p);
    assert(p->bottom_visible && p->bottom_tab == 0);
    assert(p->tabs[p->active]->execution.compile_exit == 0);
    assert(p->tabs[p->active]->execution.run_exit == -1);
    remove_tab(p, p->active);

    /* Library project from the 项目 side: two entry tabs, build-only F5. */
    open_new_page(p, 3);
    snprintf(p->wizard_dir, sizeof p->wizard_dir, "%s", argv[1]);
    snprintf(p->wizard_name, sizeof p->wizard_name, "projlib");
    p->wizard_lang = FC_C;
    p->wizard_shared = 1;
    create_from_page(p);
    assert(!p->new_page_open && p->project_mode && fc_project_is_valid(p->workspace));
    assert(p->count == 2);
    assert(strstr(p->tabs[0]->doc.path, "src/projlib.c"));
    assert(strstr(p->tabs[1]->doc.path, "examples/usage.c"));
    build_run_action(p);
    wait_job(p);
    if (cmake_available) {
        assert(p->project_exec.build_exit == 0 && p->project_exec.run_exit == -1);
        assert(p->last_message_key == UI_PROJECT_LIB_ONLY);
    }
    /* F9 in project mode is configure+build with no run stage. */
    p->project_exec.build_exit = -1;
    p->bottom_tab = 1;
    perform_action(p, NULL, FC_ACTION_COMPILE);
    wait_job(p);
    if (cmake_available) {
        assert(p->project_exec.build_exit == 0 && p->project_exec.run_exit == -1);
        assert(p->bottom_tab == 0 && p->bottom_visible);
    }
    while (p->count) remove_tab(p, p->count - 1);
    free(p);

    /* 选项: the CMake dropdown maps settings to auto / detected / manual. */
    app_state *o = calloc(1, sizeof *o);
    assert(o);
    o->active = -1;
    o->pending_close = -1;
    o->preferences = ui_default_settings();
    o->last_message_key = UI_TEXT_COUNT;
    strcpy(o->toolchains.suites[0].cc, "/usr/bin/clang");
    strcpy(o->toolchains.suites[0].cxx, "/usr/bin/clang++");
    strcpy(o->toolchains.cmake, "/opt/homebrew/bin/cmake");
    o->toolchains.count = 1;
    sync_dialog_choices(o);
    assert(o->dialog_cmake_choice == 0); /* 未配置 = 自动 */
    strcpy(o->preferences.cmake_path, "/usr/local/bin/cmake");
    sync_dialog_choices(o);
    assert(o->dialog_cmake_choice == 2); /* manual is the last item */
    strcpy(o->preferences.cmake_path, "/opt/homebrew/bin/cmake");
    sync_dialog_choices(o);
    assert(o->dialog_cmake_choice == 1); /* the detected entry */
    /* 全部保存消息走 save_all 的既有路径；关闭全部走 dirty 确认门。 */
    new_file(o, FC_C);
    request_close_all(o);
    assert(o->confirm_close_all && o->count == 1);
    o->confirm_close_all = false;
    close_all_tabs(o);
    assert(o->count == 0 && o->active == -1);
    free(o);

    /* Render smoke: the 新建 page (all four kinds), the two 选项 pages and the
       close-all dialog must draw without crashing, using the global state
       draw_frame reads. continuous keeps frame pumping without wait-for-event. */
    memset(&state, 0, sizeof state);
    state.active = -1;
    state.pending_close = -1;
    state.last_message_key = UI_TEXT_COUNT;
    state.preferences = ui_default_settings();
    strcpy(state.toolchains.suites[0].cc, "/usr/bin/clang");
    strcpy(state.toolchains.suites[0].cxx, "/usr/bin/clang++");
    strcpy(state.toolchains.suites[0].version, "Apple clang version 17 (test)");
    strcpy(state.toolchains.cmake, "/opt/homebrew/bin/cmake");
    strcpy(state.toolchains.cmake_version, "cmake version 4.0 (test)");
    state.toolchains.count = 1;
    sync_dialog_choices(&state);
    new_file(&state, FC_C);
    app = cui_app_create(&(cui_app_desc){ .title = "Render smoke", .hidden = true,
                                         .continuous = true, .no_vsync = true });
    assert(app);
    for (int pass = 0; pass < 6; pass++) {
        state.dialog_cmake_choice = pass % 3;
        state.confirm_close_all = pass == 2;
        state.options_dialog_open = pass >= 4;
        state.options_page = pass == 5;
        state.new_page_open = pass < 4;
        state.new_kind = pass;
        if (pass == 5) strcpy(state.dialog_compiler_root, "/opt/homebrew");
        for (int frame = 0; frame < 3; frame++) {
            cui_app_frame(app);
            draw_frame(cui_app_ui(app), NULL);
        }
    }
    cui_app_destroy(app);
    app = NULL;
    puts("PASS: new/switch/reopen/close tabs, unsaved close request, active selection, folder and tab limits, merged new page, project-mode F5");
    return 0;
}
