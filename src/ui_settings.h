#ifndef FANGCUN_UI_SETTINGS_H
#define FANGCUN_UI_SETTINGS_H

#include "single_file.h"
#include "toolchain.h"

typedef enum { UI_ZH_CN = 0, UI_EN = 1 } ui_language;
typedef enum { UI_THEME_SYSTEM = 0, UI_THEME_LIGHT = 1, UI_THEME_DARK = 2 } ui_theme;
typedef enum { FC_AGENT_NONE = 0, FC_AGENT_ANTHROPIC = 1, FC_AGENT_OPENAI = 2, FC_AGENT_CUSTOM = 3 } fc_agent_provider;
#define UI_GENERATOR_MAX 64
#define FC_RECENT_MAX 8
#define FC_MODEL_MAX 8
/* v12: one configured chat model. provider is never FC_AGENT_NONE here. */
typedef struct {
    char name[64];                    /* display name in the panel picker */
    fc_agent_provider provider;       /* 1 anthropic, 2 openai, 3 custom */
    char base_url[256];               /* endpoint base, e.g. https://api.example.com/v1 */
    char api_key[256];                /* user's own key; stored as-is, this machine only */
    char model[128];                  /* model id sent to the provider */
    int context_window;               /* token budget; 0 = FC_AGENT_CTX_DEFAULT */
} fc_model;
typedef struct {
    ui_language language; ui_theme theme;
    int text_zoom;                    /* default editor scale: -3..5 (10% steps) */
    char cc_path[FC_PATH_CAP], cxx_path[FC_PATH_CAP];
    char cmake_path[FC_PATH_CAP];      /* empty = env FC_CMAKE / PATH "cmake" */
    char git_path[FC_PATH_CAP];        /* empty = env FC_GIT / PATH / common dirs */
    char compiler_root[FC_PATH_CAP];   /* user-pinned compiler folder, scanned first */
    char generator[UI_GENERATOR_MAX];  /* empty = platform default */
    /* v5: extra toolchain search roots; each is also scanned one level deep
       (its bin/ and every subdirectory + that subdirectory's bin/). */
    char toolchain_dirs[FC_TOOLCHAIN_DIRS_MAX][FC_PATH_CAP];
    /* welcome page: recently opened folders, most recent first */
    char recent_folders[FC_RECENT_MAX][FC_PATH_CAP];
    int recent_count;
    /* v8: editor behavior */
    int open_last_project;    /* reopen the most recent folder at startup when it still exists */
    int default_encoding;     /* fc_encoding: 0 UTF-8, 1 GBK */
    int default_eol;          /* fc_eol: 0 LF, 1 CRLF */
    int show_line_numbers;    /* 1: editor gutter (default) */
    /* v9: editor font and typing */
    char font_family[64];     /* empty: bundled Sarasa Fixed SC */
    int font_size;            /* 6..72, default 13 */
    int tab_size;             /* 1..16, default 4 */
    int use_tabs;             /* 1: Tab key inserts a tab character */
    int soft_wrap;            /* 1: fold long lines at the right edge */
    int auto_close_brackets;  /* 1: brackets and quotes insert their pair */
    /* v12: BYOK model list; the whole block lives in the install-dir config
       file. default_model indexes models, -1 when the list is empty. */
    fc_model models[FC_MODEL_MAX];
    int model_count;
    int default_model;
    /* logging: hidden developer mode state. dev_mode 0/1; log_level indexes
       fc_log_level (0 error .. 3 debug). Absent keys keep the defaults. */
    int dev_mode;
    int log_level;
    /* v13: build/run configuration. Flag strings are whitespace separated and
       appended to the compile command; run_cwd empty keeps the mode default
       (single file: source dir, project: project dir); run_env holds
       "NAME=value" pairs separated by ';' (empty = inherit current env). */
    char extra_cflags[FC_RUN_FLAGS_CAP];
    char extra_cxxflags[FC_RUN_FLAGS_CAP];
    char link_libs[FC_RUN_FLAGS_CAP];
    char run_args[FC_RUN_FLAGS_CAP];
    char run_cwd[FC_PATH_CAP];
    char run_env[FC_RUN_ENV_CAP];
} ui_settings;

typedef enum {
    UI_FILE, UI_EXECUTE_MENU, UI_HELP, UI_TOOLS_MENU, UI_NEW_C, UI_NEW_CPP,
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
    UI_RESULT_RUN_FAILED, UI_RESULT_TIMED_OUT, UI_RESULT_CMAKE_MISSING, UI_RESULT_UNSUPPORTED,
    UI_RESULT_UNKNOWN, UI_VIEW, UI_ZOOM_IN, UI_ZOOM_OUT, UI_ZOOM_RESET,
    UI_NEXT_TAB, UI_PREV_TAB,
    UI_OPTIONS, UI_C_COMPILER, UI_CXX_COMPILER, UI_COMPILER_APPLY,
    UI_LIB_STATIC, UI_LIB_SHARED, UI_PROJECT_NAME_LABEL, UI_PROJECT_NAME_RULE,
    UI_PROJECT_LOCATION, UI_BROWSE, UI_PROJECT_PREVIEW, UI_PROJECT_EXISTS,
    UI_PROJECT_NO_DIR, UI_CREATE, UI_PROJECT_CREATED, UI_BUILD_PROJECT,
    UI_PROJECT_LIB_ONLY, UI_PROJECT_NOT_TARGET, UI_CMAKE_PATH, UI_GENERATOR,
    UI_CONFIGURE_STATUS, UI_BUILD_STATUS,
    UI_APP_TYPE_TITLE, UI_APP_TYPE_DESC, UI_LIB_TYPE_TITLE, UI_LIB_TYPE_DESC,
    UI_STATIC_DESC, UI_SHARED_DESC, UI_WIZARD_HINT,
    UI_WINDOW_MENU, UI_SAVE_ALL_MENU, UI_CLOSE_ALL_MENU, UI_EXIT, UI_COMPILE,
    UI_CLOSE_ALL_TITLE, UI_CLOSE_ALL_DESC, UI_DISCARD_ALL_CLOSE, UI_SAVE_ALL_CLOSE,
    UI_ALL_SAVED, UI_SUITE_AUTO, UI_SUITE_MANUAL, UI_RESCAN,
    UI_CMAKE_TOOL_LABEL,
    UI_NEW, UI_NEW_PAGE_TITLE, UI_SECTION_PROJECT, UI_C_FILE_DESC, UI_CPP_FILE_DESC,
    UI_TEMPLATE_PREVIEW, UI_APPEARANCE, UI_TOOLCHAIN_PAGE, UI_DEFAULT_TEXT_SIZE,
    UI_LIB_KIND_LABEL,
    UI_TOOLCHAIN_HINT, UI_PICK_CMAKE,
    UI_SHOW_PROJECT_PANEL, UI_HIDE_PROJECT_PANEL,
    UI_GIT_PANEL, UI_GIT_LOG_PANEL, UI_GIT_NO_REPO, UI_GIT_NOT_INSTALLED,
    UI_GIT_CHANGES, UI_GIT_STAGED, UI_GIT_COMMIT_MSG, UI_GIT_COMMIT_BTN,
    UI_GIT_INIT_REPO, UI_GIT_STAGE_ALL, UI_GIT_PUSH, UI_GIT_PULL,
    UI_GIT_NO_CHANGES, UI_GIT_NOTHING_TO_COMMIT, UI_GIT_COMMIT_FAILED,
    UI_GIT_SELECT_FILE, UI_GIT_DIFF_PREVIEW, UI_GIT_BRANCH_LABEL,
    UI_GIT_FILE_MODIFIED, UI_GIT_FILE_ADDED, UI_GIT_FILE_DELETED,
    UI_GIT_FILE_UNTRACKED, UI_GIT_PICK_GIT,
    UI_WELCOME_TITLE, UI_WELCOME_DESC, UI_SEARCH_PROJECTS, UI_RECENT_PROJECTS,
    UI_NO_RECENT, UI_NO_MATCH, UI_WELCOME_PAGE, UI_REMOVE_RECENT,
    UI_NEW_PROJECT, UI_OPEN, UI_CLONE_REPO, UI_WELCOME_TAGLINE, UI_QUICK_SINGLE,
    UI_CLONE_URL, UI_CLONE_TARGET, UI_CLONE_START, UI_CLONE_PICK,
    UI_CLONE_NEED_URL, UI_CLONE_NEED_DIR, UI_CLONE_NO_GIT, UI_CLONE_FAILED,
    UI_CLONE_EXISTS,
    UI_HIDE_LOG_PANEL, UI_REFRESH_LOG, UI_HIDE_GIT_PANEL,
    UI_AGENT_PANEL, UI_AGENT_CLOSE, UI_AGENT_INPUT, UI_AGENT_SEND, UI_AGENT_NOT_READY,
    UI_AGENT_APPROVE, UI_AGENT_REJECT,
    UI_GIT_SECTION_STAGED, UI_GIT_SECTION_UNTRACKED,
    UI_GIT_STAGE, UI_GIT_UNSTAGE, UI_GIT_UNSTAGE_ALL,
    UI_EDITOR_PAGE, UI_OPEN_LAST_PROJECT, UI_DEFAULT_ENCODING,
    UI_UTF8_LABEL, UI_GBK_LABEL, UI_DEFAULT_EOL, UI_LF_LABEL, UI_CRLF_LABEL,
    UI_SHOW_LINE_NUMBERS, UI_CURSOR_POS,
    UI_CLOSE_FOLDER, UI_CLOSE_FOLDER_TITLE, UI_CLOSE_FOLDER_DESC,
    UI_SECTION_FONT, UI_FONT_SIZE_LABEL, UI_TAB_WIDTH_LABEL, UI_USE_TABS_LABEL,
    UI_SOFT_WRAP_LABEL, UI_AUTO_CLOSE_LABEL,
    UI_SECTION_TABS, UI_SECTION_INPUT, UI_SECTION_DISPLAY,
    UI_INDENT_SPACES, UI_INDENT_TAB, UI_INDENT_CONFIGURE, UI_FONT_BUNDLED_LABEL,
    UI_AGENT_PAGE, UI_AGENT_PROVIDER, UI_AGENT_PROVIDER_ANTHROPIC, UI_AGENT_PROVIDER_OPENAI,
    UI_AGENT_PROVIDER_CUSTOM, UI_AGENT_BASE_URL, UI_AGENT_API_KEY, UI_AGENT_MODEL,
    UI_AGENT_CLEAR_KEY, UI_AGENT_KEY_HINT,
    UI_AGENT_CONTEXT, UI_AGENT_TRIMMED,
    UI_MODEL_PAGE, UI_MODEL_ADD, UI_MODEL_NAME, UI_MODEL_IS_DEFAULT, UI_MODEL_SET_DEFAULT,
    UI_MODEL_EDIT, UI_MODEL_DELETE, UI_MODEL_FORM_SAVE, UI_MODEL_EMPTY_HINT,
    UI_MODEL_VALIDATE_FAIL, UI_MODEL_CHECKING,
    UI_CLONE_RUNNING, UI_CLONE_CANCEL, UI_CLONE_CANCELLING, UI_RESULT_CANCELLED,
    UI_DEVELOPER, UI_DEV_ON, UI_DEV_OFF, UI_DEV_HINT, UI_LOG_LEVEL,
    UI_LEVEL_ERROR, UI_LEVEL_WARN, UI_LEVEL_INFO, UI_LEVEL_DEBUG,
    UI_OPEN_LOG_FOLDER, UI_DEV_DISABLE,
    UI_NEW_MD, UI_UNTITLED_MD, UI_MD_FILE_DESC, UI_MD_PREVIEW,
    UI_AGENT_IMG_ADD, UI_AGENT_IMG_HINT, UI_AGENT_IMG_LIMIT, UI_AGENT_IMG_TOOLARGE,
    UI_AGENT_IMG_BAD, UI_AGENT_IMG_DUP, UI_AGENT_IMG_SKIPPED, UI_AGENT_IMG_VIEW,
    UI_AGENT_MODEL_NONE,
    UI_WS_IGNORE_TITLE, UI_WS_IGNORE_DESC, UI_WS_IGNORE_ADD, UI_WS_IGNORE_KEEP,
    UI_AGENT_SESSION_SAVE, UI_AGENT_SESSION_NEW, UI_AGENT_SESSIONS,
    UI_AGENT_SESSION_DEL, UI_AGENT_SESSION_SAVED, UI_AGENT_SESSION_RESTORED,
    UI_AGENT_SESSION_DELETED, UI_AGENT_SESSION_UNSUPPORTED, UI_AGENT_SESSION_FAIL,
    UI_REFRESH_WORKSPACE, UI_SECTION_STARTUP,
    UI_WS_CTX_OPEN, UI_WS_CTX_COPY_PATH, UI_WS_CTX_REVEAL, UI_WS_CTX_REVEAL_OPEN,
    UI_WS_CTX_REFRESH, UI_WS_PATH_COPIED, UI_WS_ERR_REVEAL,
    UI_WS_CTX_NEW_FILE, UI_WS_CTX_NEW_FOLDER, UI_WS_CTX_RENAME, UI_WS_CTX_DELETE,
    UI_WS_NEW_FILE_TITLE, UI_WS_NEW_FOLDER_TITLE, UI_WS_RENAME_TITLE,
    UI_WS_RENAME_ACTION, UI_WS_NAME_LABEL, UI_WS_NAME_PLACEHOLDER,
    UI_WS_CREATE_HINT, UI_WS_RENAME_HINT,
    UI_WS_DELETE_TITLE, UI_WS_DELETE_FILE_DESC, UI_WS_DELETE_DIR_DESC,
    UI_WS_DELETE_TABS, UI_WS_DELETE_TABS_DIRTY,
    UI_WS_ERR_NAME_EMPTY, UI_WS_ERR_NAME_DOT, UI_WS_ERR_NAME_CHARS,
    UI_WS_ERR_NAME_TRAILING, UI_WS_ERR_NAME_RESERVED, UI_WS_ERR_NAME_LONG,
    UI_WS_ERR_EXISTS, UI_WS_ERR_IO, UI_WS_ERR_OUTSIDE,
    UI_AGENT_TITLE, UI_AGENT_TASK_NEW, UI_AGENT_TASK_HISTORY, UI_AGENT_TASK_SEARCH,
    UI_AGENT_SESSION_EMPTY, UI_AGENT_SEARCH_PLACE, UI_AGENT_NO_MATCH_SESS,
    UI_WS_CTX_COPY_PATH_REL,
    UI_RUN_PAGE, UI_SECTION_COMPILE, UI_SECTION_RUNTIME,
    UI_EXTRA_C_FLAGS, UI_EXTRA_CXX_FLAGS, UI_LINK_LIBS,
    UI_RUN_ARGS, UI_WORKING_DIR, UI_ENV_VARS,
    UI_COMPILE_HINT, UI_ARGS_HINT, UI_CWD_HINT, UI_ENV_HINT,
    UI_ABOUT_CLOSE,
    UI_COMPILER_DIR, UI_PICK_COMPILER_DIR, UI_DETECTED, UI_GIT_AUTO_HINT,
    UI_TEXT_COUNT
} ui_text_key;

const char *ui_text(ui_language language, ui_text_key key);
const char *ui_result_text(ui_language language, fc_result result);
ui_settings ui_default_settings(void);
int ui_load_settings(const char *path, ui_settings *out); /* 1=valid, 0=missing/invalid */
int ui_save_settings(const char *path, ui_settings settings); /* 1=written, 0=error */
int ui_settings_path(char *out, size_t cap); /* <install dir>/config/ui-settings.json */
int ui_load_settings_migrating(const char *path, ui_settings *out); /* new file, else legacy upgrade */
void ui_note_recent_folder(ui_settings *s, const char *path); /* dedupe, most recent first */

#endif
