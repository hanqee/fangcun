#define _DARWIN_C_SOURCE
#include "cui.h"
#include "single_file.h"
#include "ui_settings.h"
#include "font_support.h"
#include "shortcuts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TABS 12
#define MAX_FOLDERS 128
#define MAX_DEPTH 8
#define MAX_ENTRIES 256

typedef struct {
    fc_document doc;
    fc_execution execution;
    unsigned id;
} editor_tab;

typedef struct {
    char path[FC_PATH_CAP];
    bool open;
} folder_state;

typedef struct {
    editor_tab *tabs[MAX_TABS];
    int count, active, pending_close;
    unsigned next_id;
    bool confirm_close, confirm_exit, exit_approved, output_visible;
    char workspace[FC_PATH_CAP];
    folder_state folders[MAX_FOLDERS];
    int folder_count;
    char message[256];
    float sidebar_ratio, editor_ratio;
    int text_zoom_step; /* -3..5; one step = 10% */
    int output_tab; /* Build / Run */
    ui_settings preferences;
    char preferences_path[FC_PATH_CAP];
    bool preferences_ready;
    bool has_result_message;
    ui_text_key last_message_key;
    fc_result last_result;
    fc_shortcut_state shortcuts;
    bool compiler_dialog_open;
    char dialog_cc[FC_PATH_CAP], dialog_cxx[FC_PATH_CAP];
} app_state;

#define T(a, key) ui_text((a)->preferences.language, (key))

static float text_scale(const app_state *a) { return 1.0f + 0.1f * a->text_zoom_step; }

static void apply_text_scale(app_state *a, cui_ctx *ui) {
    cui_theme_get(ui)->font_scale = text_scale(a);
}

static void set_text_zoom(app_state *a, cui_ctx *ui, int step) {
    if (step < -3) step = -3;
    if (step > 5) step = 5;
    a->text_zoom_step = step;
    if (ui) apply_text_scale(a, ui);
}

static void apply_theme(cui_app *app, cui_ctx *ui, ui_theme theme) {
    cui_app_follow_system_theme(app, theme == UI_THEME_SYSTEM);
    if (theme != UI_THEME_SYSTEM)
        cui_set_theme(ui, theme == UI_THEME_DARK ? CUI_THEME_DARK : CUI_THEME_LIGHT);
}

static void persist_preferences(app_state *a) {
    if (a->preferences_ready && !ui_save_settings(a->preferences_path, a->preferences))
        fprintf(stderr, "Fangcun: could not save UI settings\n");
}

static void change_language(app_state *a, ui_language language) {
    a->preferences.language = language;
    cui_app_set_title(NULL, language == UI_EN ? "Fangcun IDE" : "方寸 IDE");
    if (a->has_result_message)
        snprintf(a->message, sizeof a->message, "%s", ui_result_text(language, a->last_result));
    else if (a->message[0] && a->last_message_key != UI_TEXT_COUNT) {
        if (a->last_message_key == UI_TOO_MANY_TABS)
            snprintf(a->message, sizeof a->message, T(a, UI_TOO_MANY_TABS), MAX_TABS);
        else snprintf(a->message, sizeof a->message, "%s", T(a, a->last_message_key));
    }
    persist_preferences(a);
}

static void change_theme(app_state *a, cui_app *app, cui_ctx *ui, ui_theme theme) {
    a->preferences.theme = theme;
    apply_theme(app, ui, theme);
    apply_text_scale(a, ui);
    persist_preferences(a);
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (backslash && (!slash || backslash > slash)) slash = backslash;
    return slash ? slash + 1 : path;
}

static const char *tab_name(const app_state *a, const editor_tab *tab) {
    return tab->doc.has_path ? base_name(tab->doc.path) :
        T(a, tab->doc.language == FC_C ? UI_UNTITLED_C : UI_UNTITLED_CPP);
}

static editor_tab *current(app_state *a) {
    return a->active >= 0 && a->active < a->count ? a->tabs[a->active] : NULL;
}

static void status(app_state *a, fc_result result) {
    a->last_result = result;
    a->last_message_key = UI_TEXT_COUNT;
    a->has_result_message = true;
    snprintf(a->message, sizeof a->message, "%s", ui_result_text(a->preferences.language, result));
}

static void message_text(app_state *a, ui_text_key key) {
    a->last_message_key = key;
    a->has_result_message = false;
    snprintf(a->message, sizeof a->message, "%s", T(a, key));
}

static void reset_execution(editor_tab *tab) {
    memset(&tab->execution, 0, sizeof tab->execution);
    tab->execution.compile_exit = tab->execution.run_exit = -1;
}

static editor_tab *add_tab(app_state *a) {
    if (a->count == MAX_TABS) {
        a->has_result_message = false;
        a->last_message_key = UI_TOO_MANY_TABS;
        snprintf(a->message, sizeof a->message, T(a, UI_TOO_MANY_TABS), MAX_TABS);
        return NULL;
    }
    editor_tab *tab = calloc(1, sizeof *tab);
    if (!tab) { status(a, FC_IO); return NULL; }
    tab->id = ++a->next_id;
    reset_execution(tab);
    a->tabs[a->count] = tab;
    a->active = a->count++;
    a->message[0] = 0;
    a->has_result_message = false;
    a->last_message_key = UI_TEXT_COUNT;
    return tab;
}

static void new_file(app_state *a, fc_language language) {
    editor_tab *tab = add_tab(a);
    if (tab) fc_new(&tab->doc, language);
}

static void open_path(app_state *a, const char *path) {
    for (int i = 0; i < a->count; i++) {
        if (a->tabs[i]->doc.has_path && !strcmp(a->tabs[i]->doc.path, path)) {
            a->active = i;
            a->message[0] = 0;
            a->has_result_message = false;
            a->last_message_key = UI_TEXT_COUNT;
            return;
        }
    }
    if (a->count == MAX_TABS) {
        a->has_result_message = false;
        a->last_message_key = UI_TOO_MANY_TABS;
        snprintf(a->message, sizeof a->message, T(a, UI_TOO_MANY_TABS), MAX_TABS);
        return;
    }
    editor_tab *tab = calloc(1, sizeof *tab);
    if (!tab) { status(a, FC_IO); return; }
    fc_result result = fc_open(&tab->doc, path);
    if (result != FC_OK) { free(tab); status(a, result); return; }
    tab->id = ++a->next_id;
    reset_execution(tab);
    a->tabs[a->count] = tab;
    a->active = a->count++;
    a->message[0] = 0;
    a->has_result_message = false;
    a->last_message_key = UI_TEXT_COUNT;
}

static void open_file(app_state *a) {
    char path[FC_PATH_CAP];
    if (cui_app_file_dialog(NULL, &(cui_file_dialog_opts){
            .kind = CUI_FILE_OPEN, .title = T(a, UI_OPEN_SOURCE_TITLE),
            .filter_name = T(a, UI_SOURCE_FILTER), .filter = "c;cpp"
        }, path, sizeof path)) open_path(a, path);
}

static void open_folder(app_state *a) {
    char path[FC_PATH_CAP];
    if (!cui_app_file_dialog(NULL, &(cui_file_dialog_opts){
            .kind = CUI_FILE_FOLDER, .title = T(a, UI_OPEN_FOLDER_TITLE)
        }, path, sizeof path)) return;
    size_t length = strlen(path);
    while (length > 1 && (path[length - 1] == '/' || path[length - 1] == '\\') &&
           !(length == 3 && path[1] == ':')) path[--length] = 0;
    snprintf(a->workspace, sizeof a->workspace, "%s", path);
    a->folder_count = 0;
    a->message[0] = 0;
    a->has_result_message = false;
    a->last_message_key = UI_TEXT_COUNT;
}

static bool save_file(app_state *a) {
    editor_tab *tab = current(a);
    if (!tab) return false;
    char path[FC_PATH_CAP];
    if (tab->doc.has_path) {
        snprintf(path, sizeof path, "%s", tab->doc.path);
    } else if (!cui_app_file_dialog(NULL, &(cui_file_dialog_opts){
            .kind = CUI_FILE_SAVE, .title = T(a, UI_SAVE_SOURCE_TITLE),
            .filter_name = T(a, UI_SOURCE_FILTER), .filter = "c;cpp",
            .default_name = tab->doc.language == FC_C ? "main.c" : "main.cpp"
        }, path, sizeof path)) return false;
    fc_result result = fc_save(&tab->doc, path);
    status(a, result);
    return result == FC_OK;
}

static void run_file(app_state *a) {
    editor_tab *tab = current(a);
    if (!tab) return;
    if ((tab->doc.dirty || !tab->doc.has_path) && !save_file(a)) return;
    reset_execution(tab);
    const char *env_cc = getenv("FC_CC"), *env_cxx = getenv("FC_CXX");
    const char *cc = a->preferences.cc_path[0] ? a->preferences.cc_path :
                     (env_cc && *env_cc ? env_cc : "cc");
    const char *cxx = a->preferences.cxx_path[0] ? a->preferences.cxx_path :
                      (env_cxx && *env_cxx ? env_cxx : "c++");
    fc_result result = fc_build_run(&tab->doc, cc, cxx, &tab->execution);
    status(a, result);
    a->output_visible = true;
    a->output_tab = tab->execution.compile_exit == 0 ? 1 : 0;
}

static void remove_tab(app_state *a, int index) {
    free(a->tabs[index]);
    for (int i = index; i < a->count - 1; i++) a->tabs[i] = a->tabs[i + 1];
    a->tabs[--a->count] = NULL;
    if (!a->count) a->active = -1;
    else if (a->active > index) a->active--;
    else if (a->active == index && a->active >= a->count) a->active = a->count - 1;
    /* Output belongs to each tab; closing one should not hide another tab's panel. */
}

static void request_close(app_state *a, int index) {
    if (index < 0 || index >= a->count) return;
    if (a->tabs[index]->doc.dirty) {
        a->pending_close = index;
        a->confirm_close = true;
    } else remove_tab(a, index);
}

static int dirty_tabs(const app_state *a) {
    int count = 0;
    for (int i = 0; i < a->count; i++) if (a->tabs[i]->doc.dirty) count++;
    return count;
}

/* A close event ends the CUI loop immediately. The caller can start a new
   frame to ask what to do, then quit explicitly only after the choice. */
static bool handle_window_close(app_state *a) {
    if (a->exit_approved || !dirty_tabs(a)) return false;
    /* A rejected/cancelled exit must never authorize a later close. */
    a->exit_approved = false;
    a->confirm_close = false;
    a->pending_close = -1;
    a->confirm_exit = true;
    return true;
}

static bool save_all(app_state *a) {
    int previously_active = a->active;
    for (int i = 0; i < a->count; i++) {
        if (!a->tabs[i]->doc.dirty) continue;
        a->active = i;
        if (!save_file(a)) {
            a->active = previously_active;
            return false;
        }
    }
    a->active = previously_active;
    return true;
}

static bool source_file(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && (!strcmp(dot, ".c") || !strcmp(dot, ".cpp"));
}

static bool *folder_open(app_state *a, const char *path) {
    for (int i = 0; i < a->folder_count; i++)
        if (!strcmp(a->folders[i].path, path)) return &a->folders[i].open;
    if (a->folder_count == MAX_FOLDERS) return NULL;
    folder_state *folder = &a->folders[a->folder_count++];
    snprintf(folder->path, sizeof folder->path, "%s", path);
    folder->open = false;
    return &folder->open;
}

/* Enumerate only expanded directories. Limit depth and rows so a large folder
   cannot freeze the immediate-mode UI. */
static void draw_folder(cui_ctx *ui, app_state *a, const char *path, int depth) {
    if (depth >= MAX_DEPTH) { cui_muted(ui, T(a, UI_DEPTH_LIMIT)); return; }
    cui_file_entry entries[MAX_ENTRIES];
    char names[32768];
    int count = cui_fs_list(NULL, path, entries, MAX_ENTRIES, names, sizeof names, false);
    if (count < 0) { cui_muted(ui, T(a, UI_CANNOT_READ_FOLDER)); return; }
#ifndef _WIN32
    char root[FC_PATH_CAP];
    if (!realpath(a->workspace, root)) { cui_muted(ui, T(a, UI_CANNOT_READ_WORKSPACE)); return; }
    size_t root_len = strlen(root);
#endif
    for (int i = 0; i < count; i++) {
        const char *name = entries[i].name;
        if (!name || !strcmp(name, ".") || !strcmp(name, "..")) continue;
        /* Prevent a symlinked directory from escaping the selected workspace. */
#ifndef _WIN32
        char physical[FC_PATH_CAP];
#endif
        char child[FC_PATH_CAP];
        int n = snprintf(child, sizeof child, "%s%s%s", path,
                         path[strlen(path) - 1] == '/' || path[strlen(path) - 1] == '\\' ? "" : "/", name);
        if (n < 0 || n >= (int)sizeof child) continue;
#ifndef _WIN32
        if (!realpath(child, physical) || strncmp(physical, root, root_len) ||
            (physical[root_len] && physical[root_len] != '/')) continue;
#endif
        if (entries[i].dir) {
            bool *expanded = folder_open(a, child);
            if (!expanded) { cui_muted(ui, T(a, UI_FOLDER_LIMIT)); break; }
            if (cui_tree_begin(ui, name, expanded, &(cui_tree_opts){0})) {
                draw_folder(ui, a, child, depth + 1);
                cui_tree_end(ui);
            }
        } else {
            bool ignored = false;
            cui_tree_begin(ui, name, &ignored, &(cui_tree_opts){ .leaf = true,
                .selected = current(a) && current(a)->doc.has_path &&
                    !strcmp(current(a)->doc.path, child) });
            if (cui_tree_clicked(ui)) {
                if (source_file(name)) open_path(a, child);
                else message_text(a, UI_ONLY_SOURCE);
            }
        }
    }
    if (count == MAX_ENTRIES) cui_muted(ui, T(a, UI_ENTRY_LIMIT));
}

static void switch_tab(app_state *a, int step) {
    if (!a->count) { message_text(a, UI_NO_FILE); return; }
    a->active = (a->active + step + a->count) % a->count;
    a->message[0] = 0;
    a->has_result_message = false;
    a->last_message_key = UI_TEXT_COUNT;
}

static void perform_action(app_state *a, cui_ctx *ui, fc_action action) {
    switch (action) {
    case FC_ACTION_NEW_C: new_file(a, FC_C); break;
    case FC_ACTION_NEW_CPP: new_file(a, FC_CPP); break;
    case FC_ACTION_OPEN_FILE: open_file(a); break;
    case FC_ACTION_OPEN_FOLDER: open_folder(a); break;
    case FC_ACTION_SAVE:
        if (current(a)) save_file(a);
        else message_text(a, UI_NO_FILE);
        break;
    case FC_ACTION_CLOSE_TAB: request_close(a, a->active); break;
    case FC_ACTION_BUILD_RUN: run_file(a); break;
    case FC_ACTION_TOGGLE_OUTPUT: a->output_visible = !a->output_visible; break;
    case FC_ACTION_ZOOM_IN: set_text_zoom(a, ui, a->text_zoom_step + 1); break;
    case FC_ACTION_ZOOM_OUT: set_text_zoom(a, ui, a->text_zoom_step - 1); break;
    case FC_ACTION_ZOOM_RESET: set_text_zoom(a, ui, 0); break;
    case FC_ACTION_TAB_NEXT: switch_tab(a, 1); break;
    case FC_ACTION_TAB_PREV: switch_tab(a, -1); break;
    case FC_ACTION_NONE: break;
    }
}

static void draw_empty_editor(cui_ctx *ui, const app_state *a) {
    cui_column(ui, .id = "empty-editor", .width = CUI_FILL, .height = CUI_FILL,
               .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
        cui_secondary(ui, T(a, UI_EMPTY_EDITOR));
    }
}

static app_state state;
static cui_app *app;

static void draw_frame(cui_ctx *ui, void *user);

int main(void) {
    state.active = -1;
    state.pending_close = -1;
    state.sidebar_ratio = 0.22f;
    state.editor_ratio = 0.72f;
    state.last_message_key = UI_TEXT_COUNT;
    state.preferences = ui_default_settings();
    state.preferences_ready = ui_settings_path(state.preferences_path, sizeof state.preferences_path);
    if (state.preferences_ready) ui_load_settings(state.preferences_path, &state.preferences);
    new_file(&state, FC_C);

    app = cui_app_create(&(cui_app_desc){
        .title = state.preferences.language == UI_EN ? "Fangcun IDE" : "方寸 IDE",
        .width = 1200, .height = 780,
        .follow_system_theme = state.preferences.theme == UI_THEME_SYSTEM,
        .theme = state.preferences.theme == UI_THEME_DARK ? CUI_THEME_DARK : CUI_THEME_LIGHT });
    if (!app) return 1;
    if (fc_font_setup(cui_app_ui(app)) == FC_FONT_MISSING) {
        fprintf(stderr, "Fangcun: assets/fonts/SarasaFixedSC-Regular.ttf is required\n");
        cui_app_destroy(app);
        for (int i = 0; i < state.count; i++) free(state.tabs[i]);
        return 1;
    }
    apply_text_scale(&state, cui_app_ui(app));
    fc_shortcut_attach(cui_app_ui(app), &state.shortcuts);
    cui_app_set_frame_callback(app, draw_frame, NULL);

    for (;;) {
        if (!cui_app_frame(app)) {
            /* CUI's screenshot harness intentionally stops the loop after
               writing a PNG; it is not a user-requested window close. */
            if (getenv("CUI_SCREENSHOT") || !handle_window_close(&state)) break;
            /* CUI does not expose a cancellable close event. Reopen the window
               after the loop stops so the user can choose without data loss. */
            cui_app_destroy(app);
            app = cui_app_create(&(cui_app_desc){
                .title = state.preferences.language == UI_EN ? "Fangcun IDE" : "方寸 IDE",
                .width = 1200, .height = 780,
                .follow_system_theme = state.preferences.theme == UI_THEME_SYSTEM,
                .theme = state.preferences.theme == UI_THEME_DARK ? CUI_THEME_DARK : CUI_THEME_LIGHT });
            if (!app) {
                fprintf(stderr, "Fangcun: could not reopen window with unsaved files\n");
                for (int i = 0; i < state.count; i++) free(state.tabs[i]);
                return 1;
            }
            if (fc_font_setup(cui_app_ui(app)) == FC_FONT_MISSING) {
                fprintf(stderr, "Fangcun: assets/fonts/SarasaFixedSC-Regular.ttf is required\n");
                cui_app_destroy(app);
                for (int i = 0; i < state.count; i++) free(state.tabs[i]);
                return 1;
            }
            apply_text_scale(&state, cui_app_ui(app));
            fc_shortcut_attach(cui_app_ui(app), &state.shortcuts);
            cui_app_set_frame_callback(app, draw_frame, NULL);
            continue;
        }
        draw_frame(cui_app_ui(app), NULL);
        continue;
    }
    for (int i = 0; i < state.count; i++) free(state.tabs[i]);
    cui_app_destroy(app);
    return 0;
}

/* Also runs from inside the backend's modal resize loop (cui_app_set_frame_callback):
   while the main loop is blocked there, CUI re-runs this frame with the new viewport
   instead of replaying stale draw data, so the picture follows the window being dragged. */
static void draw_frame(cui_ctx *ui, void *user) {
    (void)user;
        /* F5, like the menu/toolbar, is available even while the editor has focus.
           CUI's own find/copy/undo bindings are untouched. */
        const char *primary = CUI_MOD_PRIMARY == CUI_MOD_SUPER ? "Cmd" : "Ctrl";
        char hint_new[32], hint_new_cpp[32], hint_open[32], hint_open_folder[32];
        char hint_save[32], hint_close[32], hint_output[32], hint_zoom_in[32], hint_zoom_out[32], hint_zoom_reset[32];
        snprintf(hint_new, sizeof hint_new, "%s N", primary);
        snprintf(hint_new_cpp, sizeof hint_new_cpp, "%s Shift N", primary);
        snprintf(hint_open, sizeof hint_open, "%s O", primary);
        snprintf(hint_open_folder, sizeof hint_open_folder, "%s Shift O", primary);
        snprintf(hint_save, sizeof hint_save, "%s S", primary);
        snprintf(hint_close, sizeof hint_close, "%s W", primary);
        snprintf(hint_output, sizeof hint_output, "%s J", primary);
        snprintf(hint_zoom_in, sizeof hint_zoom_in, "%s =", primary);
        snprintf(hint_zoom_out, sizeof hint_zoom_out, "%s -", primary);
        snprintf(hint_zoom_reset, sizeof hint_zoom_reset, "%s 0", primary);
        fc_action shortcut = fc_shortcut_poll(&state.shortcuts,
                                               state.confirm_close || state.confirm_exit);
        if (shortcut != FC_ACTION_NONE) perform_action(&state, ui, shortcut);
        cui_menu_bar(ui, "menubar") {
            cui_menu_bar_menu(ui, T(&state, UI_FILE)) {
                if (cui_menu_item(ui, T(&state, UI_NEW_C), .shortcut = hint_new)) new_file(&state, FC_C);
                if (cui_menu_item(ui, T(&state, UI_NEW_CPP), .shortcut = hint_new_cpp)) new_file(&state, FC_CPP);
                cui_menu_separator(ui);
                if (cui_menu_item(ui, T(&state, UI_OPEN_FILE), .shortcut = hint_open)) open_file(&state);
                if (cui_menu_item(ui, T(&state, UI_OPEN_FOLDER), .shortcut = hint_open_folder)) open_folder(&state);
                if (cui_menu_item(ui, T(&state, UI_SAVE), .shortcut = hint_save)) save_file(&state);
                if (cui_menu_item(ui, T(&state, UI_CLOSE_TAB), .shortcut = hint_close)) request_close(&state, state.active);
                if (cui_menu_item(ui, T(&state, UI_NEXT_TAB), .shortcut = "Ctrl PageDown")) switch_tab(&state, 1);
                if (cui_menu_item(ui, T(&state, UI_PREV_TAB), .shortcut = "Ctrl PageUp")) switch_tab(&state, -1);
            }
            cui_menu_bar_menu(ui, T(&state, UI_BUILD_MENU)) {
                if (cui_menu_item(ui, T(&state, UI_BUILD_RUN), .shortcut = "F5")) run_file(&state);
                if (cui_menu_item(ui, T(&state, UI_SHOW_OUTPUT))) state.output_visible = true;
                if (cui_menu_item(ui, T(&state, UI_HIDE_OUTPUT))) state.output_visible = false;
            }
            cui_menu_bar_menu(ui, T(&state, UI_VIEW)) {
                if (cui_menu_item(ui, T(&state, UI_ZOOM_IN), .shortcut = hint_zoom_in,
                                 .disabled = state.text_zoom_step >= 5))
                    set_text_zoom(&state, ui, state.text_zoom_step + 1);
                if (cui_menu_item(ui, T(&state, UI_ZOOM_OUT), .shortcut = hint_zoom_out,
                                 .disabled = state.text_zoom_step <= -3))
                    set_text_zoom(&state, ui, state.text_zoom_step - 1);
                if (cui_menu_item(ui, T(&state, UI_ZOOM_RESET), .shortcut = hint_zoom_reset))
                    set_text_zoom(&state, ui, 0);
            }
            cui_menu_bar_menu(ui, T(&state, UI_SETTINGS)) {
                cui_menu_label(ui, T(&state, UI_LANGUAGE));
                if (cui_menu_item(ui, T(&state, UI_ZH_LABEL), .checked = state.preferences.language == UI_ZH_CN))
                    change_language(&state, UI_ZH_CN);
                if (cui_menu_item(ui, T(&state, UI_EN_LABEL), .checked = state.preferences.language == UI_EN))
                    change_language(&state, UI_EN);
                cui_menu_separator(ui);
                cui_menu_label(ui, T(&state, UI_THEME));
                if (cui_menu_item(ui, T(&state, UI_SYSTEM), .checked = state.preferences.theme == UI_THEME_SYSTEM))
                    change_theme(&state, app, ui, UI_THEME_SYSTEM);
                if (cui_menu_item(ui, T(&state, UI_LIGHT), .checked = state.preferences.theme == UI_THEME_LIGHT))
                    change_theme(&state, app, ui, UI_THEME_LIGHT);
                if (cui_menu_item(ui, T(&state, UI_DARK), .checked = state.preferences.theme == UI_THEME_DARK))
                    change_theme(&state, app, ui, UI_THEME_DARK);
                cui_menu_separator(ui);
                if (cui_menu_item(ui, T(&state, UI_COMPILER_SETTINGS))) {
                    snprintf(state.dialog_cc, sizeof state.dialog_cc, "%s", state.preferences.cc_path);
                    snprintf(state.dialog_cxx, sizeof state.dialog_cxx, "%s", state.preferences.cxx_path);
                    state.compiler_dialog_open = true;
                }
            }
            cui_menu_bar_menu(ui, T(&state, UI_HELP)) {
                if (cui_menu_item(ui, T(&state, UI_ABOUT))) message_text(&state, UI_ABOUT_MESSAGE);
            }
        }
        cui_toolbar(ui, "toolbar", .style = CUI_TOOLBAR_PLAIN) {
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_PLUS, .tooltip = T(&state, UI_NEW_C), .shortcut = hint_new)) new_file(&state, FC_C);
                if (cui_toolbar_button(ui, CUI_ICON_CODE, .tooltip = T(&state, UI_NEW_CPP), .shortcut = hint_new_cpp)) new_file(&state, FC_CPP);
                if (cui_toolbar_button(ui, CUI_ICON_FILE, .tooltip = T(&state, UI_OPEN_FILE), .shortcut = hint_open)) open_file(&state);
                if (cui_toolbar_button(ui, CUI_ICON_FOLDER, .tooltip = T(&state, UI_OPEN_FOLDER), .shortcut = hint_open_folder)) open_folder(&state);
                if (cui_toolbar_button(ui, CUI_ICON_SAVE, .tooltip = T(&state, UI_SAVE), .shortcut = hint_save,
                                       .disabled = !current(&state))) save_file(&state);
            }
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_PLAY, .tooltip = T(&state, UI_BUILD_RUN), .shortcut = "F5",
                                       .disabled = !current(&state))) run_file(&state);
                cui_toolbar_button(ui, CUI_ICON_SQUARE_TERMINAL, .tooltip = T(&state, UI_OUTPUT), .shortcut = hint_output,
                                   .toggle = &state.output_visible);
            }
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_ZOOM_OUT, .tooltip = T(&state, UI_ZOOM_OUT), .shortcut = hint_zoom_out,
                                       .disabled = state.text_zoom_step <= -3))
                    set_text_zoom(&state, ui, state.text_zoom_step - 1);
                if (cui_toolbar_button(ui, CUI_ICON_ZOOM_IN, .tooltip = T(&state, UI_ZOOM_IN), .shortcut = hint_zoom_in,
                                       .disabled = state.text_zoom_step >= 5))
                    set_text_zoom(&state, ui, state.text_zoom_step + 1);
                if (cui_toolbar_button(ui, CUI_ICON_TYPE, .tooltip = T(&state, UI_ZOOM_RESET), .shortcut = hint_zoom_reset))
                    set_text_zoom(&state, ui, 0);
            }
        }

        cui_split(ui, "main", &state.sidebar_ratio,
                  .vertical = false, .min_first = 190, .min_second = 440,
                  .width = CUI_FILL, .height = CUI_FILL) {
            cui_column(ui, .pad = 8, .gap = 6, .width = CUI_FILL, .height = CUI_FILL) {
                cui_label(ui, T(&state, UI_EXPLORER));
                cui_separator(ui);
                if (state.workspace[0]) {
                    cui_muted(ui, base_name(state.workspace));
                    cui_scroll(ui, .id = "workspace-tree", .width = CUI_FILL, .height = CUI_FILL) {
                        draw_folder(ui, &state, state.workspace, 0);
                    }
                } else {
                    cui_muted(ui, T(&state, UI_NO_FOLDER));
                    if (cui_button(ui, T(&state, UI_OPEN_FOLDER_ACTION), .size = CUI_SIZE_SM)) open_folder(&state);
                    cui_secondary(ui, T(&state, UI_OPEN_FOLDER_HINT));
                }
            }
            cui_split_next(ui);
            cui_column(ui, .gap = 0, .width = CUI_FILL, .height = CUI_FILL) {
                cui_row(ui, .id = "editor-tabs", .pad_x = 8, .pad_y = 5,
                        .gap = 3, .width = CUI_FILL, .scroll_x = true, .align = CUI_ALIGN_CENTER) {
                    for (int i = 0; i < state.count; i++) {
                        editor_tab *tab = state.tabs[i];
                        cui_push_id_int(ui, (int)tab->id);
                        /* Dirty star and close button belong to the button itself, so the
                           selected background covers them; a click on the trailing icon
                           area closes the tab instead of activating it. */
                        char label[FC_PATH_CAP + 8];
                        snprintf(label, sizeof label, "%s%s", tab_name(&state, tab),
                                 tab->doc.dirty ? " *" : "");
                        if (cui_button(ui, label, .size = CUI_SIZE_SM,
                                       .variant = CUI_BUTTON_GHOST, .selected = i == state.active,
                                       .icon = CUI_ICON_FILE, .icon_right = CUI_ICON_X,
                                       .tooltip = tab->doc.has_path ? tab->doc.path : T(&state, UI_UNSAVED_FILE))) {
                            cui_rect r = cui_last_rect(ui);
                            cui_vec2 m = cui_mouse_pos(ui);
                            if (m.x >= r.x + r.w - 30.0f) request_close(&state, i);
                            else state.active = i;
                        }
                        cui_pop_id(ui);
                    }
                }
                cui_separator(ui);
                if (state.output_visible) {
                    cui_split(ui, "editor-output", &state.editor_ratio,
                              .vertical = true, .min_first = 200, .min_second = 100,
                              .width = CUI_FILL, .height = CUI_FILL) {
                        editor_tab *tab = current(&state);
                        if (tab) {
                            cui_push_id_int(ui, (int)tab->id);
                            cui_code_editor_result edit = cui_code_editor(ui, "source",
                                tab->doc.text, sizeof tab->doc.text,
                                .lang = tab->doc.language == FC_C ? "c" : "cpp", .height = -1,
                                .size = 13.0f);
                            if (edit.changed) tab->doc.dirty = 1;
                            if (edit.refused) message_text(&state, UI_EDITOR_LIMIT);
                            cui_pop_id(ui);
                        } else draw_empty_editor(ui, &state);
                        cui_split_next(ui);
                        cui_column(ui, .pad = 8, .gap = 4, .width = CUI_FILL, .height = CUI_FILL) {
                            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                const char *output_items[] = { T(&state, UI_BUILD_TAB), T(&state, UI_RUN_TAB) };
                                cui_tabs(ui, "output-tabs", output_items, 2, &state.output_tab,
                                         .variant = CUI_TABS_UNDERLINE);
                                cui_spacer(ui);
                                if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(&state, UI_HIDE_OUTPUT)))
                                    state.output_visible = false;
                            }
                            if (tab) {
                                cui_textarea(ui, state.output_tab == 0 ? "build-output" : "run-output",
                                    state.output_tab == 0 ? tab->execution.build_output : tab->execution.run_output,
                                    FC_OUTPUT_CAP, .read_only = true, .height = -1);
                            } else cui_muted(ui, T(&state, UI_NO_ACTIVE_FILE));
                        }
                    }
                } else {
                    editor_tab *tab = current(&state);
                    if (tab) {
                        cui_push_id_int(ui, (int)tab->id);
                        cui_code_editor_result edit = cui_code_editor(ui, "source",
                            tab->doc.text, sizeof tab->doc.text,
                            .lang = tab->doc.language == FC_C ? "c" : "cpp", .height = -1,
                            .size = 13.0f);
                        if (edit.changed) tab->doc.dirty = 1;
                        if (edit.refused) message_text(&state, UI_EDITOR_LIMIT);
                        cui_pop_id(ui);
                    } else draw_empty_editor(ui, &state);
                }
            }
        }
        cui_status_bar(ui, "statusbar") {
            editor_tab *tab = current(&state);
            cui_status_bar_text(ui, tab ? tab_name(&state, tab) : T(&state, UI_NO_FILE));
            cui_status_bar_spacer(ui);
            if (tab) {
                cui_status_bar_text(ui, tab->doc.language == FC_C ? "C" : "C++");
                if (tab->execution.compile_exit >= 0) {
                    char buf[64];
                    snprintf(buf, sizeof buf, T(&state, UI_COMPILE_STATUS), tab->execution.compile_exit);
                    cui_status_bar_text(ui, buf);
                }
                if (tab->execution.run_exit >= 0) {
                    char buf[64];
                    snprintf(buf, sizeof buf, T(&state, UI_RUN_STATUS), tab->execution.run_exit);
                    cui_status_bar_text(ui, buf);
                }
            }
            if (state.message[0]) cui_status_bar_text(ui, state.message);
        }
        if (state.confirm_exit) {
            cui_dialog(ui, T(&state, UI_EXIT_TITLE), &state.confirm_exit,
                       .description = T(&state, UI_EXIT_DESC)) {
                cui_dialog_footer(ui) {
                    if (cui_button(ui, T(&state, UI_CANCEL))) state.confirm_exit = false;
                    if (cui_button(ui, T(&state, UI_DISCARD_EXIT), .variant = CUI_BUTTON_DANGER)) {
                        state.exit_approved = true;
                        state.confirm_exit = false;
                        cui_app_quit(app);
                    }
                    if (cui_button(ui, T(&state, UI_SAVE_ALL_EXIT), .variant = CUI_BUTTON_PRIMARY)) {
                        if (save_all(&state)) {
                            state.exit_approved = true;
                            state.confirm_exit = false;
                            cui_app_quit(app);
                        }
                    }
                }
            }
        }
        if (state.confirm_close && state.pending_close >= 0 && state.pending_close < state.count) {
            cui_dialog(ui, T(&state, UI_CLOSE_TITLE), &state.confirm_close,
                       .description = T(&state, UI_CLOSE_DESC)) {
                cui_dialog_footer(ui) {
                    if (cui_button(ui, T(&state, UI_CANCEL))) state.confirm_close = false;
                    if (cui_button(ui, T(&state, UI_DISCARD), .variant = CUI_BUTTON_DANGER)) {
                        remove_tab(&state, state.pending_close);
                        state.confirm_close = false;
                    }
                    if (cui_button(ui, T(&state, UI_SAVE_CLOSE), .variant = CUI_BUTTON_PRIMARY)) {
                        int index = state.pending_close;
                        int previously_active = state.active;
                        state.active = index;
                        if (save_file(&state)) {
                            remove_tab(&state, index);
                            state.confirm_close = false;
                        } else state.active = previously_active;
                    }
                }
            }
        }
        if (!state.confirm_close) state.pending_close = -1;
        if (state.compiler_dialog_open) {
            cui_dialog(ui, T(&state, UI_COMPILER_SETTINGS), &state.compiler_dialog_open, .description = T(&state, UI_C_COMPILER)) {
                cui_column(ui, .gap = 8, .width = CUI_FILL) {
                    cui_label(ui, T(&state, UI_C_COMPILER));
                    cui_input(ui, "dialog-cc", state.dialog_cc, sizeof state.dialog_cc, .size = 13.0f);
                    cui_label(ui, T(&state, UI_CXX_COMPILER));
                    cui_input(ui, "dialog-cxx", state.dialog_cxx, sizeof state.dialog_cxx, .size = 13.0f);
                }
                cui_dialog_footer(ui) {
                    if (cui_button(ui, T(&state, UI_CANCEL))) state.compiler_dialog_open = false;
                    if (cui_button(ui, T(&state, UI_COMPILER_APPLY), .variant = CUI_BUTTON_PRIMARY)) {
                        snprintf(state.preferences.cc_path, sizeof state.preferences.cc_path, "%s", state.dialog_cc);
                        snprintf(state.preferences.cxx_path, sizeof state.preferences.cxx_path, "%s", state.dialog_cxx);
                        persist_preferences(&state);
                        state.compiler_dialog_open = false;
                    }
                }
            }
        }
}
