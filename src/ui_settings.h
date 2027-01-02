#ifndef FANGCUN_UI_SETTINGS_H
#define FANGCUN_UI_SETTINGS_H

#include "single_file.h"
#include "toolchain.h"
#include "i18n.h"
#include <stdbool.h>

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
    /* 0118（批次 E）：内存中恒为明文；加密仅发生在落盘边界——
       Windows 按用户域 DPAPI 存 "fcenc:<base64>"，POSIX 明文直存但文件收紧 0600。 */
    char api_key[256];
    char model[128];                  /* model id sent to the provider */
    int context_window;               /* token budget; 0 = FC_AGENT_CTX_DEFAULT */
    /* 0083 S6（3.5）：离线降级保存——校验失败仍保存时置位，列表行标警示。 */
    bool unverified;
} fc_model;
typedef struct {
    /* v14: 语言改存 locale code（"zh-CN"／"en"／任意包 code），
       空串＝跟随系统。二进制降级或语言包卸载时旧值仍可按 code 找回。 */
    char lang_code[16];
    ui_theme theme;
    int text_zoom;                    /* UI font steps: -3..11 (1pt each, 10..24pt) */
    char cc_path[FC_PATH_CAP], cxx_path[FC_PATH_CAP];
    /* v15: kit 选择（0005 §四）。空＝未选：解析走 cc_path 手动伪 kit →
       FC_CC 环境 → 首个探测 kit，与 v14 行为逐路径一致。v14 的散字段
       cc/cxx 同时命中某 kit 时在重扫后转写为该 kit 的 id（无损迁移）。 */
    char kit_id[FC_KIT_ID_MAX];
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
    int show_line_numbers;    /* deprecated: 编辑区行号常显，仅为旧配置往返保留 */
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
    /* 0118（批次 E）：非持久化加载标志——读到旧式明文存储的 key 时置 1
       （Windows 才有意义），ui_load_settings_migrating 据此自动重写落盘
       迁入 DPAPI 密文；save 从不写出此字段，POSIX 恒 0。 */
    int raw_key_seen;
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
    /* v17（0111，0005 §10.4）：构建档。0＝默认，1＝调试档——单文件在
       用户 flags 后补 -g（用户无任何 -O* 时另补 -O0）；项目把
       CMAKE_BUILD_TYPE 切到 Debug 并覆写 FLAGS_DEBUG。 */
    int debug_build;
    /* v16（0105 R1）：边框圆角三档（px），直接覆写 CUI 主题的
       radius_control/panel/surface；默认 10/14/18，0＝直角。 */
    int radius_control;
    int radius_panel;
    int radius_surface;
    /* v18（0124）：面板间距（px），0..16，默认 6——窄条、工具窗与
       内容区之间预留的窗体底色空白，逐帧被 draw_main_layout 读取。 */
    int panel_gap;
} ui_settings;

/* 界面文案键 ui_text_key 与 ui_text()/ui_result_text() 已迁至 i18n.h。 */
ui_settings ui_default_settings(void);
int ui_load_settings(const char *path, ui_settings *out); /* 1=valid, 0=missing/invalid */
int ui_validate_settings(const ui_settings *s); /* 0083 S1：应用草稿前的范围预检 */
int ui_save_settings(const char *path, ui_settings settings); /* 1=written, 0=error */
int ui_settings_path(char *out, size_t cap); /* <install dir>/config/ui-settings.json */
int ui_load_settings_migrating(const char *path, ui_settings *out); /* new file, else legacy upgrade */
void ui_note_recent_folder(ui_settings *s, const char *path); /* dedupe, most recent first */

#endif
