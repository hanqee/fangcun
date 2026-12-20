#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>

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
    assert(a->count == 1 && a->tabs[0]->doc.language == FC_C);
    perform_action(a, NULL, FC_ACTION_NEW_CPP);
    assert(a->count == 2 && a->tabs[1]->doc.language == FC_CPP);
    perform_action(a, NULL, FC_ACTION_CLOSE_TAB);
    assert(a->count == 2 && a->confirm_close && a->pending_close == 1);
    a->confirm_close = false;
    a->pending_close = -1;
    perform_action(a, NULL, FC_ACTION_TOGGLE_OUTPUT);
    assert(a->output_visible);
    perform_action(a, NULL, FC_ACTION_TOGGLE_OUTPUT);
    assert(!a->output_visible);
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
    assert(!a->output_visible);
    run_file(a);
    assert(a->output_visible && a->output_tab == 1);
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
    puts("PASS: new/switch/reopen/close tabs, unsaved close request, active selection, folder and tab limits");
    return 0;
}
