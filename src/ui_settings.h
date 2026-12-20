#ifndef FANGCUN_UI_SETTINGS_H
#define FANGCUN_UI_SETTINGS_H

#include "single_file.h"

typedef enum { UI_ZH_CN = 0, UI_EN = 1 } ui_language;
typedef enum { UI_THEME_SYSTEM = 0, UI_THEME_LIGHT = 1, UI_THEME_DARK = 2 } ui_theme;
typedef struct { ui_language language; ui_theme theme; char cc_path[FC_PATH_CAP]; char cxx_path[FC_PATH_CAP]; } ui_settings;

typedef enum {
    UI_FILE, UI_BUILD_MENU, UI_HELP, UI_SETTINGS, UI_NEW_C, UI_NEW_CPP,
    UI_OPEN_FILE, UI_OPEN_FOLDER, UI_SAVE, UI_CLOSE_TAB, UI_BUILD_RUN,
    UI_SHOW_OUTPUT, UI_HIDE_OUTPUT, UI_OUTPUT, UI_ABOUT, UI_ABOUT_MESSAGE,
    UI_LANGUAGE, UI_ZH_LABEL, UI_EN_LABEL, UI_THEME, UI_SYSTEM, UI_LIGHT, UI_DARK,
    UI_OPEN_SOURCE_TITLE, UI_SOURCE_FILTER, UI_OPEN_FOLDER_TITLE, UI_SAVE_SOURCE_TITLE,
    UI_EXPLORER, UI_NO_FOLDER, UI_OPEN_FOLDER_ACTION, UI_OPEN_FOLDER_HINT,
    UI_UNSAVED_FILE, UI_CLOSE_TAB_TOOLTIP, UI_UNTITLED_C, UI_UNTITLED_CPP,
    UI_TOO_MANY_TABS, UI_EDITOR_LIMIT, UI_DEPTH_LIMIT, UI_CANNOT_READ_FOLDER,
    UI_CANNOT_READ_WORKSPACE, UI_FOLDER_LIMIT, UI_ENTRY_LIMIT, UI_ONLY_SOURCE,
    UI_EMPTY_EDITOR, UI_BUILD_TAB, UI_RUN_TAB, UI_NO_ACTIVE_FILE, UI_NO_FILE,
    UI_COMPILE_STATUS, UI_RUN_STATUS, UI_EXIT_TITLE, UI_EXIT_DESC, UI_CANCEL,
    UI_DISCARD_EXIT, UI_SAVE_ALL_EXIT, UI_CLOSE_TITLE, UI_CLOSE_DESC, UI_DISCARD,
    UI_SAVE_CLOSE, UI_RESULT_OK, UI_RESULT_INVALID, UI_RESULT_IO, UI_RESULT_CONFLICT,
    UI_RESULT_TOO_LARGE, UI_RESULT_TOOL_MISSING, UI_RESULT_COMPILE_FAILED,
    UI_RESULT_RUN_FAILED, UI_RESULT_TIMED_OUT, UI_RESULT_UNSUPPORTED,
    UI_RESULT_UNKNOWN, UI_VIEW, UI_ZOOM_IN, UI_ZOOM_OUT, UI_ZOOM_RESET,
    UI_NEXT_TAB, UI_PREV_TAB,
    UI_COMPILER_SETTINGS, UI_C_COMPILER, UI_CXX_COMPILER, UI_COMPILER_APPLY,
    UI_TEXT_COUNT
} ui_text_key;

const char *ui_text(ui_language language, ui_text_key key);
const char *ui_result_text(ui_language language, fc_result result);
ui_settings ui_default_settings(void);
int ui_load_settings(const char *path, ui_settings *out); /* 1=valid, 0=missing/invalid */
int ui_save_settings(const char *path, ui_settings settings); /* 1=written, 0=error */
int ui_settings_path(char *out, size_t cap); /* private per-user file */

#endif
