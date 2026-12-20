#include "cui.h"
#include "single_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    fc_document doc;
    fc_execution execution;
    char message[256];
    int pending_open;
    int pending_new; /* 1=C, 2=C++ */
    bool confirm_discard;
} app_state;

static void status(app_state *a, fc_result r) {
    snprintf(a->message, sizeof a->message, "%s", fc_result_name(r));
}

static void open_file(app_state *a) {
    char path[FC_PATH_CAP];
    if (!cui_app_file_dialog(NULL, &(cui_file_dialog_opts){
            .kind = CUI_FILE_OPEN, .title = "Open C/C++ source", .filter_name = "C/C++ source", .filter = "c;cpp"
        }, path, sizeof path)) return;
    fc_result r = fc_open(&a->doc, path);
    if (r == FC_OK) {
        memset(&a->execution, 0, sizeof a->execution);
        a->execution.compile_exit = a->execution.run_exit = -1;
    }
    status(a, r);
}

static void save_file(app_state *a) {
    char path[FC_PATH_CAP];
    if (a->doc.has_path) {
        snprintf(path, sizeof path, "%s", a->doc.path);
    } else {
        if (!cui_app_file_dialog(NULL, &(cui_file_dialog_opts){
                .kind = CUI_FILE_SAVE, .title = "Save C/C++ source",
                .filter_name = "C/C++ source", .filter = "c;cpp",
                .default_name = a->doc.language == FC_C ? "main.c" : "main.cpp"
            }, path, sizeof path)) return;
    }
    status(a, fc_save(&a->doc, path));
}

static void run_file(app_state *a) {
    if (a->doc.dirty || !a->doc.has_path) {
        save_file(a);
        if (a->doc.dirty || !a->doc.has_path) return;
    }
    memset(&a->execution, 0, sizeof a->execution);
    const char *cc = getenv("FC_CC"), *cxx = getenv("FC_CXX");
    fc_result r = fc_build_run(&a->doc, cc && *cc ? cc : "cc",
                               cxx && *cxx ? cxx : "c++", &a->execution);
    status(a, r);
}

static void request_new(app_state *a, int language) {
    if (a->doc.dirty) { a->pending_new = language; a->pending_open = 0; a->confirm_discard = true; return; }
    fc_new(&a->doc, language == 1 ? FC_C : FC_CPP);
    a->message[0] = 0;
    memset(&a->execution, 0, sizeof a->execution);
    a->execution.compile_exit = a->execution.run_exit = -1;
}

static void request_open(app_state *a) {
    if (a->doc.dirty) { a->pending_open = 1; a->pending_new = 0; a->confirm_discard = true; return; }
    open_file(a);
}

int main(void) {
    static app_state state;
    fc_new(&state.doc, FC_C);
    cui_app *app = cui_app_create(&(cui_app_desc){ .title = "Fangcun IDE", .width = 900, .height = 600 });
    if (!app) return 1;
    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        cui_column(ui, .pad = 16, .gap = 8, .width = CUI_FILL, .height = CUI_FILL) {
            cui_heading(ui, "Fangcun IDE — single file", 2);
            cui_row(ui, .gap = 6) {
                if (cui_button(ui, "New C")) request_new(&state, 1);
                if (cui_button(ui, "New C++")) request_new(&state, 2);
                if (cui_button(ui, "Open")) request_open(&state);
                if (cui_button(ui, "Save")) save_file(&state);
                if (cui_button(ui, "Build & Run", .variant = CUI_BUTTON_PRIMARY)) run_file(&state);
            }
            cui_textf(ui, "%s%s", state.doc.has_path ? state.doc.path :
                      (state.doc.language == FC_C ? "Untitled main.c" : "Untitled main.cpp"),
                      state.doc.dirty ? " *" : "");
            cui_code_editor_result edit = cui_code_editor(ui, "source", state.doc.text, sizeof state.doc.text,
                .lang = state.doc.language == FC_C ? "c" : "cpp",
                .height = state.execution.output[0] ? 220 : -1);
            if (edit.changed) state.doc.dirty = 1;
            if (edit.refused) snprintf(state.message, sizeof state.message, "Editor limit reached (256 KiB)");
            if (state.message[0]) cui_text(ui, state.message);
            if (state.execution.output[0] || state.execution.build_dir[0]) {
                cui_textf(ui, "Compile exit: %d  Run exit: %d  (-1 = not run; cwd: source folder)",
                          state.execution.compile_exit, state.execution.run_exit);
                cui_textarea(ui, "Output", state.execution.output, sizeof state.execution.output,
                             .read_only = true, .height = 140);
            }
        }
        if (!state.confirm_discard) state.pending_open = state.pending_new = 0;
        if (state.confirm_discard && (state.pending_open || state.pending_new)) {
            cui_dialog(ui, "Discard unsaved changes?", &state.confirm_discard,
                       .description = "The current source has unsaved changes.") {
                cui_dialog_footer(ui) {
                    if (cui_button(ui, "Cancel")) { state.pending_open = state.pending_new = 0; state.confirm_discard = false; }
                    if (cui_button(ui, "Discard", .variant = CUI_BUTTON_DANGER)) {
                        int open = state.pending_open, next = state.pending_new;
                        state.pending_open = state.pending_new = 0;
                        state.confirm_discard = false;
                        if (open) open_file(&state);
                        else request_new(&state, next);
                    }
                }
            }
        }
    }
    cui_app_destroy(app);
    return 0;
}
