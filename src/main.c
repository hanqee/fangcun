#define _DARWIN_C_SOURCE
#include "cui.h"
#include "single_file.h"
#include "ui_settings.h"
#include "project.h"
#include "font_support.h"
#include "shortcuts.h"
#include "fc_chrome.h"
#include "debug_ui.h"
#include "terminal.h"
#include "toolchain.h"
#include "edition.h"
#include "git.h"
#include "process.h"
#include "log.h"
#include "workspace_state.h"
#include "workspace_files.h"
#include "path_utils.h"
#include "agent.h"
#include "cJSON.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define MAX_TABS 12
#define MAX_FOLDERS 128
#define MAX_DEPTH 8
#define MAX_ENTRIES 256
#define MAX_TREE_NODES 4096
#define WS_TREE_NAME_CAP 256
#define FC_AGENT_BLOCK_MAX 96

/* One rendered line of the Agent conversation. Streaming TEXT events append
   to the last assistant block; a TOOL event becomes its own pending block. */
typedef struct {
    int kind;                 /* 0=user, 1=assistant, 2=tool, 3=note */
    char text[4096];          /* accumulated text (kind 1/3) or note */
    char tool[64];            /* kind 2: tool name */
    char args[FC_AGENT_ARGS_MAX]; /* kind 2: JSON arguments */
    bool pending;             /* kind 2: awaiting approve/reject */
    char imgs[FC_AGENT_ATTACH_MAX][FC_PATH_CAP]; /* kind 0: attached image paths */
    int img_count;            /* kind 0: attached image count */
} agent_block;

typedef struct {
    fc_document doc;
    fc_execution execution;
    unsigned id;
    bool md_preview;          /* Markdown tab: editor pane paired with a preview */
} editor_tab;

typedef struct {
    char path[FC_PATH_CAP];
    bool open;
} folder_state;

/* 树表节点的应用侧元数据：路径按父链即时拼接，不单独存储。 */
typedef struct {
    char name[WS_TREE_NAME_CAP];
    bool is_dir;
} ws_tree_meta;

/* ---- P1 子结构定义（决策 0004） ---- */

typedef struct {
    editor_tab *tabs[MAX_TABS];
    int count, active, pending_close;
    unsigned next_id;
    bool confirm_close, confirm_exit, exit_approved;
    bool back_to_welcome;            /* 0083 S2：关闭文件夹后回欢迎阶段 */
    char workspace[FC_PATH_CAP];
    folder_state folders[MAX_FOLDERS];
    int folder_count;
    char message[256];
    bool has_result_message;
    ui_text_key last_message_key;
    fc_result last_result;
    fc_shortcut_state shortcuts;
    bool output_autoscroll;
    fc_toolchains toolchains;
    bool project_mode;
    fc_project_execution project_exec;
} app_session;

typedef struct {
    bool project_panel_visible; /* session-only tool window state */
    float sidebar_ratio, bottom_ratio;
    char welcome_query[FC_PATH_CAP]; /* welcome page search filter */
    char welcome_branches[FC_RECENT_MAX][128]; /* branch cache per recent folder */
    int welcome_nav;                 /* welcome sidebar page: 0=projects, 1=plugins, 2=learn, 3=customize */
    int text_zoom_step; /* -3..11; one step = 1pt over 13pt base (10..24pt) */
    /* 底部工具窗口：构建输出／运行输出／提交记录共用同一块空间，
       提交记录标签仅在工作区是 Git 仓库时可选。 */
    bool bottom_visible;
    int bottom_tab;      /* 0=构建输出, 1=运行输出, 2=调试, 3=提交记录, 4=终端 */
    char run_input[1024];   /* 输出面板 stdin 输入栏草稿（0081） */
    int jump_tab_id;        /* 5.3：诊断跳转目标标签 id（0＝无待跳转） */
    int jump_line, jump_col;/* 5.3：跳转坐标（1 起） */
    bool git_panel_visible;        /* changes panel in sidebar */
    bool agent_panel_visible;      /* right-docked Agent chat panel */
    float agent_ratio;             /* editor:agent split, session-only like sidebar_ratio */
    float md_ratio;                /* editor:preview split for Markdown tabs, session-only */
    int editor_line, editor_column; /* caret of the active editor, for the status bar */
    int wrap_view;               /* View-menu soft wrap override: -1 follows settings */
    /* 0083 S3：编辑菜单命令延后一帧回投 draw_editor 作用域消费，
       与右键菜单同路径；undo/redo 可用性取上一帧快照供菜单禁用态。 */
    int edit_cmd;
    bool edit_find;
    bool editor_can_undo, editor_can_redo;
} app_ui;

typedef struct {
    ui_settings preferences;
    char preferences_path[FC_PATH_CAP];
    bool preferences_ready;
} app_prefs;

typedef struct {
    fc_git_state git_state;
} app_git;

typedef struct {
    char agent_input[256];         /* draft line of the chat input */
    fc_agent_session *agent;       /* BYOK session; created on first send */
    int agent_model_sel;           /* preferences.models index of the active model */
    int agent_mode;                /* 0=Chat (conversation only), 1=Agent (tools) */
    bool agent_busy;               /* a turn is in flight */
    int agent_block_count;
    agent_block agent_blocks[FC_AGENT_BLOCK_MAX];
    char agent_attach[FC_AGENT_ATTACH_MAX][FC_PATH_CAP]; /* staged image paths, send 时并入消息 */
    int agent_attach_count;
    char agent_attach_msg[256];  /* 拒收提示，一次显示，改动附件后清除 */
    /* 会话持久化（决策 0002 一期，Adam 后端）：sid 空＝当前对话尚未保存 */
    char agent_sid[40];
    fc_agent_store *agent_store;             /* 惰性打开，进程期缓存 */
    char agent_sess_msg[128];                /* 保存/恢复/删除结果，显示一次 */
    char agent_sess_ids[16][40];             /* 历史会话列表缓存 */
    char agent_sess_names[16][64];
    char agent_sess_query[64];     /* 历史搜索浮层的过滤关键词 */
    int agent_sess_count;
    int agent_sess_scanned;      /* 本开板周期已扫过存储，避免每帧重开/重查 */
    bool image_view_open;        /* 气泡缩略图点开放大查看 */
    char image_view_path[FC_PATH_CAP];
    cui_image_view image_view;   /* 查看器缩放/平移状态，打开时重置 */
} app_agent;

typedef struct {
    /* 工作区树表（cui_tree_table，支持行拖拽）：节点数组由应用持有，
       内容变更时失效重建；展开状态与持久化仍以 session.folders[] 为准。 */
    cui_tree_node ws_nodes[MAX_TREE_NODES];
    ws_tree_meta ws_meta[MAX_TREE_NODES];
    int ws_node_count, ws_tree_root, ws_cursor;
    bool ws_tree_ready, ws_tree_stale, ws_tree_full_reset;
    int ws_tree_gen;                /* 刷新/换工作区时交替表 id，重置网格滚动与光标 */
    ui_text_key ws_tree_note;       /* 越限提示：不可读/条目/深度上限，UI_TEXT_COUNT 为无 */
    char ws_tree_ws[FC_PATH_CAP];   /* 节点数组对应的根路径快照 */
    char ws_tree_tab_path[FC_PATH_CAP]; /* 上次跟随活动标签的树选中路径 */
    bool ws_root_collapsed;        /* workspace root row folded (session-only) */
    bool ws_ignore_asked;          /* 本项目已就 .fangcun/ 写入 .gitignore 做过选择 */
    bool ws_ignore_ask;            /* .gitignore 确认弹窗打开中 */
    bool ws_restoring;             /* apply_workspace 恢复期间抑制自动落盘 */
} app_ws;

/* ---- P2 对话框注册表（决策 0004） ---- */
enum fc_dialog_id {
    FC_DIALOG_ABOUT,
    FC_DIALOG_OPTIONS,
    FC_DIALOG_NEW_PAGE,
    FC_DIALOG_WS_NAME_FILE,
    FC_DIALOG_WS_NAME_FOLDER,
    FC_DIALOG_WS_RENAME,
    FC_DIALOG_WS_DELETE,
    FC_DIALOG_GIT_COMMIT,
    FC_DIALOG_GIT_INIT,
    FC_DIALOG_CLONE,
    FC_DIALOG_AGENT_REBUILD,   /* 0083 S1：模型变更重建 Agent 的确认弹窗 */
    FC_DIALOG_DEBUG_REBUILD,   /* 0111：非调试档产物重启调试前的确认弹窗（0005 §十二 P2） */
    FC_DIALOG_PAYLOAD_VERIFY,  /* 0112：启动载荷校验失败的一次性提示（0005 §227 P2） */
    FC_DIALOG_GIT_OP,          /* 0113：Git 提交/推送/拉取后台作业的进度窗 */
    FC_DIALOG_COUNT
};

typedef struct {
    bool open[FC_DIALOG_COUNT];       /* 对话框注册表：索引即对话框编号 */
    int about_clicks;                /* 弹窗内品牌行连点的开发者模式手势计数 */
    long long about_last_ms;         /* 上一次连点时刻，超 3 秒窗口清零 */
    char clone_url[512];
    char clone_dir[FC_PATH_CAP];
    char clone_status[256];
    fc_git_clone_job *clone_job;     /* 后台克隆任务，运行期间对话框显示进度 */
    char clone_target[FC_PATH_CAP];
    bool clone_cancelling;           /* 已请求取消，等待 worker 杀进程并清理目录 */
    /* 0083 S1（IDEA 草稿式）：选项对话框全部设置项先进 draft，点"应用/确定"
       才校验、按 diff 触发副作用、整体回写 preferences 并落盘一次；"取消"
       零回写。原先的 dialog_compiler_root/dialog_kit_id/dialog_cc/cxx/
       dialog_cmake/dialog_generator/dialog_git/dialog_models 等散草稿字段
       由本结构对应字段取代。 */
    ui_settings draft;
    bool draft_preview_rescan;       /* 预览重扫用过 draft.compiler_root，取消须按 prefs 还原 */
    /* 0083 S5（0005 R1）：完整版载荷清单只读缓存，随打开选项窗/重新检测刷新，
       不进草稿（无写点）。matched＝清单 kit 对应的探测 kit 下标，-1＝未找到。 */
    fc_edition edition;
    int edition_matched;
    int edition_gdb_py;              /* 哨兵：-1 未验证，0 干净，1 导入 libpython */
    /* 0112（0005 §五/§227）：载荷校验结果缓存（后台作业 pump 写入）；
       payload_shown 保证失败提示每次启动至多弹一次。 */
    fc_edition_verify_out payload;
    int payload_ran;                 /* 1＝已核对；0＝不可校验（无清单/整份不可读） */
    bool payload_shown;
    bool options_pending_close;      /* 重建确认通过后是否顺带关闭选项窗 */
    int agent_switch_pending;        /* 0083 S4（7.2）：Agent 面板模型切换待确认（sel+1，0=无） */
    int debug_rebuild_project;       /* 0111：调试重建确认的场景（1＝项目，0＝单文件） */
    int dialog_cmake_choice; /* dropdown index inside 选项 */
    bool dialog_advanced;
    bool confirm_close_all;
    bool confirm_close_folder;   /* unsaved-tabs prompt before closing the folder */
    bool confirm_ws_switch;      /* unsaved-tabs prompt before opening another workspace */
    char ws_switch_target[FC_PATH_CAP]; /* deferred switch target for that prompt */
    int ws_switch_post;          /* 1 = open wizard-project entries after the switch */
    bool disk_conflict;          /* fc_save met an on-disk change; user arbitrates */
    int disk_conflict_tab;       /* tab index the conflict dialog acts on */
    bool confirm_reload;         /* prompt before a reload discards dirty edits */
    int reload_tab_index;        /* tab index the reload prompt acts on */
    int new_kind;                  /* 0=C file, 1=C++ file, 2=app project, 3=library project, 4=Markdown file */
    char wizard_name[FC_PROJECT_NAME_MAX];
    char wizard_dir[FC_PATH_CAP];
    int wizard_lang, wizard_shared;
    /* 0108 扁平导航叶子页号：0=外观 1=工具链 2=编辑器 3=运行 4=模型 5=Git 6=高级 */
    int options_page;
    int opt_hist[16];              /* 页面访问历史（前进/后退），pos 指向当前 */
    int opt_hist_n, opt_hist_pos;
    char opt_search[64];           /* 0105 S3 树顶搜索框查询串（瞬时态，重开复位） */
    /* 模型页行内编辑表单（列表本体在 draft.models）；应用按钮统一回写。 */
    int dialog_edit_index;         /* -1 无, 0..MAX-1 编辑, FC_MODEL_MAX 新增 */
    char dialog_model_name[64];
    int dialog_model_provider;     /* fc_agent_provider, 1..3 */
    char dialog_model_url[256], dialog_model_key[256], dialog_model_id[128];
    char dialog_model_ctx[16];
    char dialog_model_err[256];   /* 保存前的模型校验失败原因，空为无 */
    fc_agent_check *model_check;  /* 保存模型时的后台可用性校验，NULL 为无 */
    bool model_check_failed;      /* 0083 S6（3.5）：校验已失败，表单出"忽略校验仍保存"降级钮 */
    char git_commit_msg[FC_GIT_MSG_MAX];
    char git_diff_path[FC_PATH_CAP]; /* selected file for diff preview */
    char git_diff_text[FC_OUTPUT_CAP]; /* cached diff output */
    bool git_diff_staged;          /* the selected diff is the staged (index) diff */
    bool git_diff_loaded;
    /* 0113（Git 异步化）：commit/push/pull 后台作业态（clone 模式；
       pump 每帧把作业进度回投到这些字段，对话框只读字段渲染）。 */
    fc_git_op_job *git_op_job;     /* NULL＝空闲；运行中显示进度，终态失败保留输出供查看 */
    int git_op_kind;               /* fc_git_op_kind，作业存续期间有效 */
    int git_op_pct;                /* 最新进度百分比（push/pull 有进度语义，commit 恒 0） */
    char git_op_phase[128];
    char git_op_output[FC_OUTPUT_CAP]; /* \r 压缩后的终态输出（失败时展示） */
    char git_op_err[512];          /* 一行式失败摘要（git 末条非空输出） */
    bool git_op_cancelling;        /* 已请求取消，等待 worker 杀进程收尾 */
    char ws_name_parent[FC_PATH_CAP]; /* 新建文件/文件夹的目标目录 */
    char ws_name_target[FC_PATH_CAP]; /* 重命名的原路径 */
    char ws_name_input[300];
    ui_text_key ws_name_error;     /* UI_TEXT_COUNT 表示无错误 */
    unsigned ws_name_epoch;        /* 每次打开名称对话框递增，使输入框重新获得自动聚焦 */
    bool ws_delete_open;
    char ws_delete_path[FC_PATH_CAP];
    ui_text_key ws_delete_error;
} app_dlg;

typedef struct {
    app_session session;
    app_ui ui;
    app_prefs prefs;
    app_git git;
    app_agent agent;
    app_ws ws;
    app_dlg dlg;
} app_state;

#define T(a, key) fc_text(key)

static int wrap_active(const app_state *a) {
    return a->ui.wrap_view >= 0 ? a->ui.wrap_view : a->prefs.preferences.soft_wrap;
}

static float text_scale(const app_state *a) { return (13.0f + (float)a->ui.text_zoom_step) / 13.0f; }

static void apply_text_scale(app_state *a, cui_ctx *ui) {
    cui_theme_get(ui)->font_scale = text_scale(a);
}

/* 0105 R1：圆角三档直接覆写主题字段，CUI 每帧从主题取值，下一帧全局生效。
   cui_set_theme 会重置主题，切主题后必须重放本函数。 */
static void apply_radius(cui_ctx *ui, const ui_settings *s) {
    cui_theme *t = cui_theme_get(ui);
    t->radius_control = (float)s->radius_control;
    t->radius_panel = (float)s->radius_panel;
    t->radius_surface = (float)s->radius_surface;
}

/* 0105 R2：方寸侧组件圆角从主题面板档派生（panel − inset），
   与 CUI 组件同一开关下同步直角化。默认 panel=14 时保持原观感。 */
static float fc_r_panel(cui_ctx *ui, float inset) {
    float r = cui_theme_get(ui)->radius_panel - inset;
    return r > 0.0f ? r : 0.0f;
}

static void set_text_zoom(app_state *a, cui_ctx *ui, int step) {
    if (step < -3) step = -3;
    if (step > 11) step = 11;
    a->ui.text_zoom_step = step;
    if (ui) apply_text_scale(a, ui);
}

static void apply_theme(cui_app *app, cui_ctx *ui, ui_theme theme) {
    cui_app_follow_system_theme(app, theme == UI_THEME_SYSTEM);
    if (theme != UI_THEME_SYSTEM)
        cui_set_theme(ui, theme == UI_THEME_DARK ? CUI_THEME_DARK : CUI_THEME_LIGHT);
}

static void persist_preferences(app_state *a) {
    if (a->prefs.preferences_ready && !ui_save_settings(a->prefs.preferences_path, a->prefs.preferences)) {
        fprintf(stderr, "Fangcun: could not save UI settings\n");
        FC_LOGE("cfg", "could not save UI settings to %s", a->prefs.preferences_path);
    }
}

/* Diagnostic log state: developer-mode settings plus environment overrides
   (FANGCUN_DEV=1, FANGCUN_LOG_LEVEL) which always win for remote debugging. */
static void log_apply(app_state *a) {
    int on = a->prefs.preferences.dev_mode;
    int level = a->prefs.preferences.log_level;
    const char *env = getenv("FANGCUN_DEV");
    const char *env_level = getenv("FANGCUN_LOG_LEVEL");
    if (env && !strcmp(env, "1")) on = 1;
    if (env_level) {
        int parsed = fc_log_level_from_name(env_level);
        if (parsed >= 0) level = parsed;
    }
    fc_log_init(on, (fc_log_level)level);
    FC_LOGI("cfg", "config=%s dev=%d level=%s", a->prefs.preferences_path,
            a->prefs.preferences.dev_mode, fc_log_level_name((fc_log_level)level));
}

static long long app_now_ms(void) {
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/* Android-style hidden toggle: the About menu closes after one click, so the
   gesture counts seven quick clicks on the brand line inside the About dialog
   (rolling 3s window); switching off stays an explicit menu item. */
static void message_text(app_state *a, ui_text_key key);

static void about_clicked(app_state *a) {
    long long now = app_now_ms();
    if (now - a->dlg.about_last_ms > 3000) a->dlg.about_clicks = 0;
    a->dlg.about_last_ms = now;
    if (a->prefs.preferences.dev_mode) return;
    a->dlg.about_clicks++;
    if (a->dlg.about_clicks >= 7) {
        a->dlg.about_clicks = 0;
        a->prefs.preferences.dev_mode = 1;
        if (a->prefs.preferences.log_level < 0 || a->prefs.preferences.log_level > 3)
            a->prefs.preferences.log_level = FC_LOG_INFO;
        persist_preferences(a);
        log_apply(a);
        message_text(a, UI_DEV_ON);
    }
}

static void about_dialog(cui_ctx *ui, app_state *a) {
    cui_dialog(ui, T(a, UI_ABOUT), &a->dlg.open[FC_DIALOG_ABOUT], .width = 420) {
        const char *brand = fc_brand_title();
        if (cui_button(ui, brand, .variant = CUI_BUTTON_LINK, .size = CUI_SIZE_LG))
            about_clicked(a);
        cui_text(ui, T(a, UI_ABOUT_MESSAGE), .size = 13);
        if (a->prefs.preferences.dev_mode) {
            cui_text(ui, T(a, UI_DEV_ON), .size = 13);
        } else if (a->dlg.about_clicks >= 3) {
            char hint[96];
            fc_format(hint, sizeof hint, UI_DEV_HINT, 7 - a->dlg.about_clicks);
            cui_text(ui, hint, .size = 13);
        }
        cui_dialog_footer(ui) {
            if (cui_button(ui, T(a, UI_ABOUT_CLOSE))) a->dlg.open[FC_DIALOG_ABOUT] = false;
        }
    }
}

/* set_* 只做生效副作用、不落盘：欢迎页等即时路径用 change_*（set＋persist），
   选项对话框"应用"路径用 set_* 后随整表回写统一 persist 一次（0083 S1）。 */
static void native_menubar_rebuild(void);
static void set_language(app_state *a, const fc_bundle *bundle) {
    if (!bundle) {   /* NULL＝跟随系统：清偏好并即时侦测激活 */
        a->prefs.preferences.lang_code[0] = 0;
        char code[32];
        bundle = fc_bundle_find(fc_locale_default_code(code, sizeof code));
        if (!bundle) bundle = fc_bundle_builtin(0);
    } else {
        snprintf(a->prefs.preferences.lang_code, sizeof a->prefs.preferences.lang_code,
                 "%s", bundle->code);
    }
    fc_bundle_activate(bundle);
    cui_app_set_title(NULL, fc_brand_title());
    native_menubar_rebuild();   /* 0129：系统菜单栏文案随语言即时重建 */
    if (a->session.has_result_message)
        snprintf(a->session.message, sizeof a->session.message, "%s", fc_result_text(a->session.last_result));
    else if (a->session.message[0] && a->session.last_message_key != UI_TEXT_COUNT) {
        if (a->session.last_message_key == UI_TOO_MANY_TABS)
            fc_format(a->session.message, sizeof a->session.message, UI_TOO_MANY_TABS, MAX_TABS);
        else {   /* 带占位符的模板无法重放参数，保留旧文案（P5 记参数后重渲染） */
            const char *tpl = T(a, a->session.last_message_key);
            if (!strchr(tpl, '{'))
                snprintf(a->session.message, sizeof a->session.message, "%s", tpl);
        }
    }
}

static void change_language(app_state *a, const fc_bundle *bundle) {
    set_language(a, bundle);
    persist_preferences(a);
}

static void set_theme(app_state *a, cui_app *app, cui_ctx *ui, ui_theme theme) {
    a->prefs.preferences.theme = theme;
    apply_theme(app, ui, theme);
    apply_text_scale(a, ui);
    apply_radius(ui, &a->prefs.preferences);
}

static void change_theme(app_state *a, cui_app *app, cui_ctx *ui, ui_theme theme) {
    set_theme(a, app, ui, theme);
    persist_preferences(a);
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (backslash && (!slash || backslash > slash)) slash = backslash;
    return slash ? slash + 1 : path;
}

static const char *tab_name(const app_state *a, const editor_tab *tab) {
    (void)a;
    return tab->doc.has_path ? base_name(tab->doc.path) :
        T(a, tab->doc.language == FC_C ? UI_UNTITLED_C :
          tab->doc.language == FC_CPP ? UI_UNTITLED_CPP : UI_UNTITLED_MD);
}

static editor_tab *current(app_state *a) {
    return a->session.active >= 0 && a->session.active < a->session.count ? a->session.tabs[a->session.active] : NULL;
}

/* Join a tool-supplied relative path onto the workspace. Absolute paths and
   ".." segments are refused so an agent cannot read or patch outside it. */
static bool join_workspace_path(char *out, size_t cap, const char *ws, const char *rel) {
    if (!rel[0] || rel[0] == '/' || rel[0] == '\\' || rel[1] == ':') return false;
    for (const char *p = rel; *p; ) {
        /* 0117（批次 D8）：两种分隔符都算段界——旧实现只切 '/'，
           "a\..\..\evil" 反斜杠形式在 Windows 下绕过 ".." 检查逃逸工作区。 */
        const char *slash = strpbrk(p, "/\\");
        size_t len = slash ? (size_t)(slash - p) : strlen(p);
        if (len == 2 && p[0] == '.' && p[1] == '.') return false;
        p = slash ? slash + 1 : p + len;
    }
    size_t wlen = strlen(ws);
    char sep[2] = { fc_path_sep(), 0 };
    if (wlen && (ws[wlen - 1] == '/' || ws[wlen - 1] == '\\')) sep[0] = 0;
    int n = snprintf(out, cap, "%s%s%s", ws, sep, rel);
    return n > 0 && (size_t)n < cap;
}

static void status(app_state *a, fc_result result) {
    a->session.last_result = result;
    a->session.last_message_key = UI_TEXT_COUNT;
    a->session.has_result_message = true;
    snprintf(a->session.message, sizeof a->session.message, "%s", fc_result_text(result));
}

static void message_text(app_state *a, ui_text_key key) {
    a->session.last_message_key = key;
    a->session.has_result_message = false;
    snprintf(a->session.message, sizeof a->session.message, "%s", T(a, key));
}

static void clear_message(app_state *a) {
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
}

/* 打开底部工具窗口并切到指定标签；构建/运行/Git 操作都靠它把结果送到用户眼前。 */
static void show_bottom(app_state *a, int tab) {
    a->ui.bottom_tab = tab;
    a->ui.bottom_visible = true;
}

/* 0125：rail 下半区钮的切换语义——已在该页签时收起整窗，否则打开并切页；
   与提交记录钮（toggle_git_log）同款。 */
static void toggle_bottom_tab(app_state *a, int tab) {
    if (a->ui.bottom_visible && a->ui.bottom_tab == tab) a->ui.bottom_visible = false;
    else show_bottom(a, tab);
}

static void reset_execution(editor_tab *tab) {
    memset(&tab->execution, 0, sizeof tab->execution);
    tab->execution.compile_exit = tab->execution.run_exit = -1;
}

/* 把当前窗口状态抄进待落盘的工作区结构；无路径的标签不进 JSON。 */
static void ws_capture(const app_state *a, fc_ws_state *s) {
    s->sidebar_ratio = a->ui.sidebar_ratio;
    s->bottom_ratio = a->ui.bottom_ratio;
    s->agent_ratio = a->ui.agent_ratio;
    s->md_ratio = a->ui.md_ratio;
    s->bottom_visible = a->ui.bottom_visible;
    s->bottom_tab = a->ui.bottom_tab;
    s->project_panel_visible = a->ui.project_panel_visible;
    s->agent_panel_visible = a->ui.agent_panel_visible;
    s->ignore_asked = a->ws.ws_ignore_asked;
    int recorded = 0, active = -1;
    for (int i = 0; i < a->session.count && recorded < FC_WS_TAB_MAX; i++) {
        if (!a->session.tabs[i]->doc.has_path || !a->session.tabs[i]->doc.path[0]) continue;
        fc_ws_rel(a->session.workspace, a->session.tabs[i]->doc.path,
                  s->tabs[recorded].path, sizeof s->tabs[recorded].path);
        if (!s->tabs[recorded].path[0]) continue;
        s->tabs[recorded].md_preview =
            a->session.tabs[i]->doc.language == FC_MD && a->session.tabs[i]->md_preview;
        if (i == a->session.active) active = recorded;
        recorded++;
    }
    s->tab_count = recorded;
    s->active = active;
    for (int i = 0; i < a->session.folder_count && i < FC_WS_FOLDER_MAX; i++) {
        fc_ws_rel(a->session.workspace, a->session.folders[i].path,
                  s->folders[s->folder_count].path, sizeof s->folders[s->folder_count].path);
        if (!s->folders[s->folder_count].path[0]) continue;
        s->folders[s->folder_count].open = a->session.folders[i].open;
        s->folder_count++;
    }
}

/* 落盘当前工作区状态；无工作区或恢复进行中跳过。写失败只记日志，不打断操作。 */
static void ws_persist(app_state *a) {
    if (!a->session.workspace[0] || a->ws.ws_restoring) return;
    static fc_ws_state s; /* 约 550KB，理由同 refresh_git 的 static 快照 */
    fc_ws_default(&s);
    ws_capture(a, &s);
    if (!fc_ws_save(a->session.workspace, &s))
        FC_LOGD("ws", "persist failed under %.128s", a->session.workspace);
}

static editor_tab *add_tab(app_state *a) {
    if (a->session.count == MAX_TABS) {
        a->session.has_result_message = false;
        a->session.last_message_key = UI_TOO_MANY_TABS;
        fc_format(a->session.message, sizeof a->session.message, UI_TOO_MANY_TABS, MAX_TABS);
        return NULL;
    }
    editor_tab *tab = calloc(1, sizeof *tab);
    if (!tab) { status(a, FC_IO); return NULL; }
    tab->id = ++a->session.next_id;
    reset_execution(tab);
    a->session.tabs[a->session.count] = tab;
    a->session.active = a->session.count++;
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
    return tab;
}

static void new_file(app_state *a, fc_language language) {
    editor_tab *tab = add_tab(a);
    if (!tab) return;
    fc_new(&tab->doc, language);
    tab->doc.encoding = (fc_encoding)a->prefs.preferences.default_encoding;
    tab->doc.eol = (fc_eol)a->prefs.preferences.default_eol;
}

static void welcome_refresh_branches(app_state *a);
static void apply_workspace(app_state *a, const char *path);
static void request_switch_workspace(app_state *a, const char *path, int post);

/* 原生文件对话框自带模态循环，期间 CUI 可能因重绘再次进入 draw_frame；
   不加保护会叠开多层选择器，用户要确定/取消好几次才能关完。此包装把
   对话框期间的重入调用直接判为取消。 */
static bool fc_file_dialog(const cui_file_dialog_opts *opts, char *out, size_t cap) {
    static bool open;
    if (open) { if (out && cap) out[0] = 0; return false; }
    open = true;
    bool ok = cui_app_file_dialog(NULL, opts, out, cap);
    open = false;
    return ok;
}

static void open_folder(app_state *a) {
    char path[FC_PATH_CAP];
    if (!fc_file_dialog(&(cui_file_dialog_opts){
            .kind = CUI_FILE_FOLDER, .title = T(a, UI_OPEN_FOLDER_TITLE)
        }, path, sizeof path)) return;
    size_t length = strlen(path);
    while (length > 1 && (path[length - 1] == '/' || path[length - 1] == '\\') &&
           !(length == 3 && path[1] == ':')) path[--length] = 0;
    fc_path_normalize(path);
    request_switch_workspace(a, path, 0);
}

/* Open a workspace from a known path (welcome page recent row). */
static void open_workspace(app_state *a, const char *path) {
    char normalized[FC_PATH_CAP];
    snprintf(normalized, sizeof normalized, "%s", path);
    fc_path_normalize(normalized);
    request_switch_workspace(a, normalized, 0);
}

static bool path_is_dir(const char *p) {
#ifdef _WIN32
    wchar_t *w = fc_wide(p);
    DWORD attrs = w ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    free(w);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return !stat(p, &st) && S_ISDIR(st.st_mode);
#endif
}

/* “启动时打开上次项目”：开启设置且最近列表首项仍是现存目录时直接打开并
   返回 true；否则返回 false，由启动流程回退欢迎页（不改动最近列表）。 */
static bool startup_open_last_project(app_state *a) {
    if (!a->prefs.preferences.open_last_project || a->prefs.preferences.recent_count <= 0) return false;
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s", a->prefs.preferences.recent_folders[0]);
    fc_path_normalize(path);
    if (!path[0] || !path_is_dir(path)) return false;
    open_workspace(a, path);
    return true;
}

static void open_path(app_state *a, const char *path) {
    for (int i = 0; i < a->session.count; i++) {
        if (a->session.tabs[i]->doc.has_path && !strcmp(a->session.tabs[i]->doc.path, path)) {
            a->session.active = i;
            a->session.message[0] = 0;
            a->session.has_result_message = false;
            a->session.last_message_key = UI_TEXT_COUNT;
            ws_persist(a);
            return;
        }
    }
    if (a->session.count == MAX_TABS) {
        a->session.has_result_message = false;
        a->session.last_message_key = UI_TOO_MANY_TABS;
        fc_format(a->session.message, sizeof a->session.message, UI_TOO_MANY_TABS, MAX_TABS);
        return;
    }
    editor_tab *tab = calloc(1, sizeof *tab);
    if (!tab) { status(a, FC_IO); return; }
    fc_result result = fc_open(&tab->doc, path, (fc_encoding)a->prefs.preferences.default_encoding);
    if (result != FC_OK) { free(tab); status(a, result); return; }
    tab->id = ++a->session.next_id;
    reset_execution(tab);
    a->session.tabs[a->session.count] = tab;
    a->session.active = a->session.count++;
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
    ws_persist(a);
}

static void open_file(app_state *a) {
    char path[FC_PATH_CAP];
    if (fc_file_dialog(&(cui_file_dialog_opts){
            .kind = CUI_FILE_OPEN, .title = T(a, UI_OPEN_SOURCE_TITLE)
        }, path, sizeof path)) open_path(a, path);
}

static void reset_project_exec(app_state *a) {
    memset(&a->session.project_exec, 0, sizeof a->session.project_exec);
    a->session.project_exec.configure_exit = a->session.project_exec.build_exit = a->session.project_exec.run_exit = -1;
}

static void refresh_git(app_state *a);
static bool *folder_open(app_state *a, const char *path);
static void set_md_preview(app_state *a, editor_tab *tab, bool on);
static void remove_tab(app_state *a, int index);
static int dirty_tabs(const app_state *a);
static const char *git_tool(const app_state *a);
static void job_stop(app_state *a);

static void ws_reset_dialogs(app_state *a) {
    a->dlg.open[FC_DIALOG_WS_NAME_FILE] = a->dlg.open[FC_DIALOG_WS_NAME_FOLDER] = a->dlg.open[FC_DIALOG_WS_RENAME] = false;
    a->dlg.open[FC_DIALOG_WS_DELETE] = false;
    a->dlg.ws_name_error = a->dlg.ws_delete_error = UI_TEXT_COUNT;
    a->dlg.ws_name_parent[0] = a->dlg.ws_name_target[0] = a->dlg.ws_name_input[0] = 0;
    a->dlg.ws_delete_path[0] = 0;
}

/* 工作区切换的执行体（request_switch_workspace 处理完脏标签后调用）：
   先为旧项目落盘，再关闭旧项目的标签，装载新项目后恢复其布局比例、
   面板、目录树与标签页。脏标签的保留策略由切换入口负责处置。 */
static void apply_workspace(app_state *a, const char *path) {
    /* 换工作区先收尾调试会话，避免 worker 拿着旧路径的命令。 */
    fc_dbgui_stop();
    /* 0123：终端会话同理由本模块收尾，不留游离 shell。 */
    fc_term_stop();
    /* 0115 切①：换工作区同时在途构建/运行作业置停（旧口径仅停调试
       会话，job 继续跑在已关闭的工作区且输出无处投递）；
       job_stop 只置 cancel 标志，worker 在编译流/运行循环轮询退出。 */
    job_stop(a);
    /* 先为旧项目落盘（此时 ws_restoring 尚未置位），再进入恢复态。 */
    if (a->session.workspace[0] && strcmp(a->session.workspace, path)) ws_persist(a);
    a->ws.ws_restoring = true;
    for (int i = a->session.count - 1; i >= 0; i--)
        if (!a->session.tabs[i]->doc.dirty) remove_tab(a, i);
    snprintf(a->session.workspace, sizeof a->session.workspace, "%s", path);
    a->session.folder_count = 0;
    a->ws.ws_root_collapsed = false;
    ws_reset_dialogs(a);
    a->session.project_mode = fc_project_is_valid(path);
    reset_project_exec(a);
    a->git.git_state.is_repo = false;
    a->git.git_state.git_available = false;
    refresh_git(a);
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
    ui_note_recent_folder(&a->prefs.preferences, path);
    persist_preferences(a);
    welcome_refresh_branches(a);

    static fc_ws_state s; /* 约 550KB，不能放 Windows 默认 1MB 栈上 */
    fc_ws_load(path, &s);
    a->ui.sidebar_ratio = s.sidebar_ratio;
    a->ui.bottom_ratio = s.bottom_ratio;
    a->ui.agent_ratio = s.agent_ratio;
    a->ui.md_ratio = s.md_ratio;
    a->ui.bottom_visible = s.bottom_visible;
    a->ui.bottom_tab = s.bottom_tab;
    a->ui.project_panel_visible = s.project_panel_visible;
    a->ui.agent_panel_visible = s.agent_panel_visible;
    a->ws.ws_ignore_asked = s.ignore_asked;
    for (int i = 0; i < s.folder_count; i++) {
        char abs[FC_PATH_CAP];
        if (!fc_ws_abs(path, s.folders[i].path, abs, sizeof abs)) continue;
        bool *expanded = folder_open(a, abs);
        if (expanded) *expanded = s.folders[i].open;
    }
    char want_active[FC_PATH_CAP] = "";
    if (s.active >= 0 && s.active < s.tab_count)
        fc_ws_abs(path, s.tabs[s.active].path, want_active, sizeof want_active);
    for (int i = 0; i < s.tab_count; i++) {
        if (a->session.count >= MAX_TABS) break;
        char abs[FC_PATH_CAP];
        if (!fc_ws_abs(path, s.tabs[i].path, abs, sizeof abs)) continue;
        open_path(a, abs);
        editor_tab *hit = a->session.count ? a->session.tabs[a->session.active] : NULL;
        /* open_path 要么新开要么去重选中；命中标签才套用预览开关。 */
        if (hit && hit->doc.has_path && !strcmp(hit->doc.path, abs) &&
            s.tabs[i].md_preview && hit->doc.language == FC_MD)
            set_md_preview(a, hit, true);
    }
    if (a->session.count) {
        a->session.active = a->session.count - 1;
        for (int i = 0; i < a->session.count; i++)
            if (want_active[0] && a->session.tabs[i]->doc.has_path &&
                !strcmp(a->session.tabs[i]->doc.path, want_active)) { a->session.active = i; break; }
    } else a->session.active = -1;
    a->ws.ws_restoring = false;

    /* 已有 Git 仓库且未做过选择：询问是否把 .fangcun/ 加入 .gitignore。 */
    if (a->git.git_state.is_repo && !a->ws.ws_ignore_asked &&
        fc_git_check_ignored(git_tool(a), a->session.workspace, ".fangcun") == 0)
        a->ws.ws_ignore_ask = true;
    ws_persist(a);
}

static bool save_file(app_state *a) {
    editor_tab *tab = current(a);
    if (!tab) return false;
    char path[FC_PATH_CAP];
    if (tab->doc.has_path) {
        snprintf(path, sizeof path, "%s", tab->doc.path);
    } else if (!fc_file_dialog(&(cui_file_dialog_opts){
            .kind = CUI_FILE_SAVE, .title = T(a, tab->doc.language == FC_MD ?
                UI_SAVE_MD_TITLE : UI_SAVE_SOURCE_TITLE),
            .filter_name = T(a, tab->doc.language == FC_MD ?
                UI_MD_FILTER : UI_SOURCE_FILTER),
            /* 0117（批次 D2）：Markdown 标签保存不再套 C/C++ 过滤器；
               文本类维持现状（c;cpp），HEADER 归 C/C++ 面板。 */
            .filter = tab->doc.language == FC_MD ? "md;markdown" : "c;cpp",
            .default_name = tab->doc.language == FC_C ? "main.c" :
                tab->doc.language == FC_CPP ? "main.cpp" :
                tab->doc.language == FC_HEADER ? "header.h" :
                tab->doc.language == FC_MD ? "note.md" : "untitled.txt"
        }, path, sizeof path)) return false;
    fc_result result = fc_save(&tab->doc, path);
    if (result == FC_CONFLICT && tab->doc.has_path) {
        /* 磁盘在载入后被改动（Agent 补丁或外部编辑器）：交给用户裁决，
           不再一闪而过（6.1）。 */
        a->dlg.disk_conflict_tab = a->session.active;
        a->dlg.disk_conflict = true;
        return false;
    }
    status(a, result);
    return result == FC_OK;
}

/* 用磁盘内容重载标签（放弃编辑器内改动）；成功后清掉该标签的构建运行结果。
   fc_open 会先清空 doc，故路径必须在调用前独立成副本，不能用 doc->path 自身。 */
static bool reload_tab(app_state *a, editor_tab *tab) {
    if (!tab->doc.has_path) return false;
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s", tab->doc.path);
    fc_result r = fc_open(&tab->doc, path, a->prefs.preferences.default_encoding);
    if (r != FC_OK) { status(a, r); return false; }
    reset_execution(tab);
    ws_persist(a);
    return true;
}

/* “从磁盘重新载入”命令入口：脏标签先弹窗确认，防止静默丢改动。 */
static void request_reload(app_state *a) {
    editor_tab *tab = current(a);
    if (!tab || !tab->doc.has_path) return;
    if (tab->doc.dirty) {
        a->dlg.reload_tab_index = a->session.active;
        a->dlg.confirm_reload = true;
        return;
    }
    reload_tab(a, tab);
}

/* 0005 §四：解析顺序 kitId（未选时回退首套）＞ v14 手动散字段 ＞ FC_CC/FC_CXX
   环境 ＞ NULL（提示去配置）。 */
static const fc_kit *active_kit(const app_state *a) {
    return fc_kits_select(a->session.toolchains.kits, a->session.toolchains.count,
                          a->prefs.preferences.kit_id);
}

static const char *compiler_cc(const app_state *a) {
    const fc_kit *kit = active_kit(a);
    if (a->prefs.preferences.kit_id[0] && kit && kit->cc[0]) return kit->cc;
    if (a->prefs.preferences.cc_path[0]) return a->prefs.preferences.cc_path;
    const char *env = getenv("FC_CC");
    if (env && *env) return env;
    if (kit && kit->cc[0]) return kit->cc;
    return NULL;
}

static const char *compiler_cxx(const app_state *a) {
    const fc_kit *kit = active_kit(a);
    if (a->prefs.preferences.kit_id[0] && kit && kit->cxx[0]) return kit->cxx;
    if (a->prefs.preferences.cxx_path[0]) return a->prefs.preferences.cxx_path;
    const char *env = getenv("FC_CXX");
    if (env && *env) return env;
    if (kit && kit->cxx[0]) return kit->cxx;
    return NULL;
}

/* 异步构建/运行任务层（0081）：实现在 cmake_tool 之后，此处先行声明入口。 */
static int job_busy(app_state *a);
static int job_start(app_state *a, editor_tab *tab, int do_run, int project_mode, int debug_force);
static void debug_start_action(app_state *a);

/* F9 in single-file mode: compile and link, but never execute. */
static void compile_file(app_state *a) {
    editor_tab *tab = current(a);
    if (!tab || job_busy(a)) return;
    if ((tab->doc.dirty || !tab->doc.has_path) && !save_file(a)) return;
    reset_execution(tab);
    if (!job_start(a, tab, 0, 0, 0)) return;
    show_bottom(a, 0);
}

static void remove_tab(app_state *a, int index) {
    free(a->session.tabs[index]);
    for (int i = index; i < a->session.count - 1; i++) a->session.tabs[i] = a->session.tabs[i + 1];
    a->session.tabs[--a->session.count] = NULL;
    if (!a->session.count) a->session.active = -1;
    else if (a->session.active > index) a->session.active--;
    else if (a->session.active == index && a->session.active >= a->session.count) a->session.active = a->session.count - 1;
    /* Output belongs to each tab; closing one should not hide another tab's panel. */
    ws_persist(a);
}

static void request_close(app_state *a, int index) {
    if (index < 0 || index >= a->session.count) return;
    if (a->session.tabs[index]->doc.dirty) {
        a->session.pending_close = index;
        a->session.confirm_close = true;
    } else remove_tab(a, index);
}

static int dirty_tabs(const app_state *a) {
    int count = 0;
    for (int i = 0; i < a->session.count; i++) if (a->session.tabs[i]->doc.dirty) count++;
    return count;
}

static void close_all_tabs(app_state *a) {
    while (a->session.count) remove_tab(a, a->session.count - 1);
}

static void request_close_all(app_state *a) {
    if (!a->session.count) return;
    if (dirty_tabs(a)) a->dlg.confirm_close_all = true;
    else close_all_tabs(a);
}

/* IDEA "Detach Project" equivalent: forget the workspace and show the welcome
   page in place, so the user picks the next action. Tabs close first
   (with a save prompt when dirty). */
static void close_folder(app_state *a) {
    fc_dbgui_stop();
    fc_term_stop();  /* 0123：同 apply_workspace，回欢迎页前收终端会话 */
    /* 0115 切①：关闭文件夹同上，停掉在途构建/运行作业再回欢迎页。 */
    job_stop(a);
    ws_persist(a);
    a->ws.ws_ignore_ask = false;
    a->ws.ws_ignore_asked = false;
    a->session.workspace[0] = 0;
    a->session.folder_count = 0;
    a->ws.ws_root_collapsed = false;
    a->ws.ws_tree_ready = false;
    a->ws.ws_node_count = 0;
    a->ws.ws_tree_ws[0] = 0;
    a->ws.ws_tree_tab_path[0] = 0;
    ws_reset_dialogs(a);
    a->session.project_mode = false;
    reset_project_exec(a);
    a->git.git_state.is_repo = false;
    a->ui.git_panel_visible = false;
    if (a->ui.bottom_tab == 4) a->ui.bottom_tab = 0;
    a->dlg.git_commit_msg[0] = 0;
    a->dlg.git_diff_path[0] = 0;
    a->dlg.git_diff_loaded = false;
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
    a->ui.welcome_nav = 0;
    /* 0083 S2：关闭文件夹＝回欢迎阶段（IDEA Close Project），
       由主循环销毁主窗并重开欢迎窗。 */
    a->session.back_to_welcome = true;
}

static void request_close_folder(app_state *a) {
    if (!a->session.workspace[0]) return;
    if (dirty_tabs(a)) a->dlg.confirm_close_folder = true;
    else {
        request_close_all(a);
        close_folder(a);
    }
}

/* A close event ends the CUI loop immediately. The caller can start a new
   frame to ask what to do, then quit explicitly only after the choice. */
static bool handle_window_close(app_state *a) {
    if (a->session.exit_approved || !dirty_tabs(a)) return false;
    /* A rejected/cancelled exit must never authorize a later close. */
    a->session.exit_approved = false;
    a->session.confirm_close = false;
    a->session.pending_close = -1;
    a->session.confirm_exit = true;
    return true;
}

static bool save_all(app_state *a) {
    int previously_active = a->session.active;
    for (int i = 0; i < a->session.count; i++) {
        if (!a->session.tabs[i]->doc.dirty) continue;
        a->session.active = i;
        if (!save_file(a)) {
            a->session.active = previously_active;
            return false;
        }
    }
    a->session.active = previously_active;
    return true;
}

/* 新建项目落地后打开入口文件并提示（切换收尾动作）。wizard_dir 此时已是
   项目根目录，wizard_name 是实际生成的项目名，见 create_from_page。 */
static void open_created_project(app_state *a) {
    const char *ext = a->dlg.wizard_lang == FC_C ? "c" : "cpp";
    char entry[FC_PATH_CAP];
    if (a->dlg.new_kind == 3) {
        /* The editor takes .c/.cpp only (headers stay reachable through the
           workspace tree), so the implementation and the example open instead. */
        snprintf(entry, sizeof entry, "%s%csrc%c%s.%s", a->dlg.wizard_dir, fc_path_sep(), fc_path_sep(), a->dlg.wizard_name, ext);
        open_path(a, entry);
        snprintf(entry, sizeof entry, "%s%cexamples%cusage.%s", a->dlg.wizard_dir, fc_path_sep(), fc_path_sep(), ext);
        open_path(a, entry);
    } else {
        snprintf(entry, sizeof entry, "%s%csrc%cmain.%s", a->dlg.wizard_dir, fc_path_sep(), fc_path_sep(), ext);
        open_path(a, entry);
    }
    a->session.has_result_message = false;
    a->session.last_message_key = UI_PROJECT_CREATED;
    fc_format(a->session.message, sizeof a->session.message, UI_PROJECT_CREATED, a->dlg.wizard_name);
}

/* 切换执行体：清空全部标签（调用前脏标签已保存或已放弃，落盘随 remove_tab
   完成），装载目标工作区，再执行可选的收尾动作。 */
static void do_switch_workspace(app_state *a, const char *path, int post) {
    close_all_tabs(a);
    apply_workspace(a, path);
    if (post == 1) open_created_project(a);
}

/* 工作区切换的唯一入口（8.1）：新建项目、打开文件夹、最近项目、克隆完成
   全部经此。仍有脏标签时先弹窗让用户“全部保存／全部放弃”再继续（8.2），
   杜绝旧项目标签被 ws_persist 抄进新项目的 workspace.json（8.3）。
   重新选择当前文件夹视为无操作。 */
static void request_switch_workspace(app_state *a, const char *path, int post) {
    if (a->session.workspace[0] && !strcmp(a->session.workspace, path)) return;
    if (dirty_tabs(a)) {
        snprintf(a->dlg.ws_switch_target, sizeof a->dlg.ws_switch_target, "%s", path);
        a->dlg.ws_switch_post = post;
        a->dlg.confirm_ws_switch = true;
        return;
    }
    do_switch_workspace(a, path, post);
}

/* 切换确认弹窗里“保存／放弃并切换”的续作（弹窗在 draw_frame 中处理）。 */
static void finish_workspace_switch(app_state *a) {
    char target[FC_PATH_CAP];
    int post = a->dlg.ws_switch_post;
    snprintf(target, sizeof target, "%s", a->dlg.ws_switch_target);
    a->dlg.ws_switch_target[0] = 0;
    a->dlg.ws_switch_post = 0;
    do_switch_workspace(a, target, post);
}

static const char *cmake_tool(const app_state *a) {
    if (a->prefs.preferences.cmake_path[0]) return a->prefs.preferences.cmake_path;
    const char *env = getenv("FC_CMAKE");
    if (env && *env) return env;
    if (a->session.toolchains.cmake[0]) return a->session.toolchains.cmake;
    return "cmake";
}

/* 配置里保存的 Git 路径可能失效（工具链被卸载，或配置文件被外部写坏，
   如 0060 的测试夹具污染）。路径型值不存在就视为不可用，交给后续回退，
   否则侧栏两个 Git 图标会因探测恒失败而永久隐藏；裸命令名仍交给 PATH 解析。 */
static int git_path_usable(const char *path) {
    if (!path || !*path) return 0;
    if (!strchr(path, '/') && !strchr(path, '\\')) return 1;
#ifdef _WIN32
    wchar_t *wide = fc_wide(path);
    if (!wide) return 0;
    DWORD attr = GetFileAttributesW(wide);
    free(wide);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode) && !access(path, X_OK);
#endif
}

static const char *git_tool(const app_state *a) {
    if (a->prefs.preferences.git_path[0] && git_path_usable(a->prefs.preferences.git_path))
        return a->prefs.preferences.git_path;
    const char *env = getenv("FC_GIT");
    if (env && *env) return env;
    if (a->session.toolchains.git[0]) return a->session.toolchains.git;
    return "git";
}

/* ---- 异步构建/运行任务层（0081）-------------------------------------------
   单全局任务：worker 线程先编译（POSIX 经 fc_compile_live 流式写入 bout、可
   协作取消），运行阶段用 fc_proc 驱动子进程——stdout/stderr 汇入 rout，stdin
   从 inq 队列取。UI 线程每帧 job_pump 把缓冲镜像到 tab->execution /
   project_exec，任务收尾时回收结果字段。两个 FC_OUTPUT_CAP 缓冲连同执行结果
   快照放在 static 任务体里，绝不进任何线程栈（Windows 默认栈 1MB）。
   项目模式的构建阶段用 fc_project_build_live，cancel 传 &j->cancel，
   cmake 子进程在当前步骤内即被杀并返回 FC_CANCELLED。 */
#define FC_RUN_TIMEOUT_MS 300000 /* 运行超时上限：等待 stdin 的程序不能被秒级误杀 */
#define FC_JOB_INQ_CAP 8192      /* stdin 待发队列容量 */

enum { JOB_IDLE = 0, JOB_BUILD, JOB_RUNNING, JOB_DONE };

typedef struct {
    int active;                        /* UI 线程持有，pump 回收后清零 */
    volatile int phase;                /* JOB_*；JOB_DONE 表示结果字段可读 */
    volatile int cancel;               /* UI 已请求停止 */
    volatile long long run_started_ms; /* 子进程启动时刻，用于用时显示 */
    int shown_run;                     /* 进入运行阶段后已自动切到运行标签 */
    int project_mode;
    int do_run;
    int debug_build;                   /* 0111 构建档快照：全局设置或调试重建强制位 */
    int then_debug;                    /* 构建成功后由 pump 自动发起调试会话 */
    unsigned tab_id;                   /* 单文件：关联标签 id（0＝项目模式） */
    /* 参数快照：worker 不触碰 app_state */
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP], cmake[FC_PATH_CAP], make_path[FC_PATH_CAP];
    char generator[UI_GENERATOR_MAX];
    char extra_cflags[FC_RUN_FLAGS_CAP], extra_cxxflags[FC_RUN_FLAGS_CAP];
    char link_libs[FC_RUN_FLAGS_CAP], run_args[FC_RUN_FLAGS_CAP];
    char run_cwd[FC_PATH_CAP], run_env[FC_RUN_ENV_CAP];
    char workspace[FC_PATH_CAP], proj_name[FC_PROJECT_NAME_MAX];
    fc_document *doc;                  /* 单文件：UI 建的堆副本，worker 收尾释放 */
    /* 跨线程缓冲（g_job.lock 保护） */
    pthread_mutex_t lock;
    char bout[FC_OUTPUT_CAP]; size_t bout_len;
    char rout[FC_OUTPUT_CAP]; size_t rout_len;
    char inq[FC_JOB_INQ_CAP]; size_t inq_len;
    fc_proc *proc;                     /* 仅 worker 线程读写 */
    /* 任务结果（phase=JOB_DONE 前由 worker 写满） */
    fc_execution exec;                 /* 单文件 */
    fc_project_execution pexec;        /* 项目 */
    fc_result result;
    int timed_out, lib_only;
} run_job;
static run_job g_job = { .lock = PTHREAD_MUTEX_INITIALIZER };

static int job_busy(app_state *a) {
    if (!g_job.active) return 0;
    message_text(a, UI_JOB_BUSY);
    return 1;
}

/* 截尾追加：超出容量丢弃新内容的溢出部分，已展示文本不位移。调用方持锁。 */
static void job_append(char *dst, size_t *len, size_t cap, const char *src, size_t n) {
    if (*len + n >= cap) n = cap > *len + 1 ? cap - 1 - *len : 0;
    if (!n) return;
    memcpy(dst + *len, src, n);
    *len += n;
    dst[*len] = 0;
}

static void job_build_chunk(const char *data, size_t len, void *user) {
    (void)user;
    pthread_mutex_lock(&g_job.lock);
    job_append(g_job.bout, &g_job.bout_len, FC_OUTPUT_CAP, data, len);
    pthread_mutex_unlock(&g_job.lock);
}

static void job_append_run(const char *data, size_t n) {
    pthread_mutex_lock(&g_job.lock);
    job_append(g_job.rout, &g_job.rout_len, FC_OUTPUT_CAP, data, n);
    pthread_mutex_unlock(&g_job.lock);
}

/* 单文件运行的默认工作目录＝源文件所在目录（与旧同步行为一致）。 */
static void job_doc_dir(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/'), *bs = strrchr(path, '\\');
    if (bs && (!slash || bs > slash)) slash = bs;
    if (!slash) { strcpy(out, "."); return; }
    size_t len = (size_t)(slash - path);
    if (!len) len = 1; /* 根目录下的文件 */
    if (len + 1 > cap) { strcpy(out, "."); return; }
    memcpy(out, path, len);
    out[len] = 0;
}

/* 运行阶段主循环：只在 worker 线程调用（Windows 的 fc_proc_write 可能因管道
   满而阻塞，UI 线程绝不能碰）。结束后负责回填 result 与 run_exit。 */
static void job_run_loop(run_job *j, const char *binary, const char *cwd) {
    fc_build_config cfg = {
        .extra_cflags = j->extra_cflags, .extra_cxxflags = j->extra_cxxflags,
        .link_libs = j->link_libs, .run_args = j->run_args,
        .run_cwd = j->run_cwd[0] ? j->run_cwd : NULL,
        .run_env = j->run_env[0] ? j->run_env : NULL,
    };
    fc_proc *p = NULL;
    fc_result r = fc_run_spawn(binary, cwd[0] ? cwd : NULL, &cfg, &p);
    if (r != FC_OK || !p) { j->result = r == FC_OK ? FC_IO : r; return; }
    j->proc = p;
    j->run_started_ms = app_now_ms();
    j->phase = JOB_RUNNING;
    int exit_code = -1;
    char out_buf[4096], err_buf[4096];
    for (;;) {
        size_t n = fc_proc_read(p, 0, out_buf, sizeof out_buf);
        if (n) job_append_run(out_buf, n);
        n = fc_proc_read(p, 1, err_buf, sizeof err_buf);
        if (n) job_append_run(err_buf, n);
        if (fc_proc_poll(p, &exit_code) == 1) break;
        if (j->cancel) { fc_proc_kill(p); fc_proc_poll(p, &exit_code); break; }
        if (app_now_ms() - j->run_started_ms > FC_RUN_TIMEOUT_MS) {
            fc_proc_kill(p); fc_proc_poll(p, &exit_code);
            j->timed_out = 1;
            break;
        }
        /* 冲stdin 队列：部分写就留队下轮续发；-1 表示子进程已退出或管道断 */
        if (!j->cancel) {
            pthread_mutex_lock(&j->lock);
            while (j->inq_len) {
                int w = fc_proc_write(p, j->inq, j->inq_len);
                if (w < 0) { j->inq_len = 0; j->inq[0] = 0; break; }
                if (w == 0) break;
                memmove(j->inq, j->inq + w, j->inq_len - (size_t)w);
                j->inq_len -= (size_t)w;
                j->inq[j->inq_len] = 0;
            }
            pthread_mutex_unlock(&j->lock);
        }
#ifdef _WIN32
        Sleep(20);
#else
        struct timespec nap = { 0, 20 * 1000000L };
        nanosleep(&nap, NULL);
#endif
    }
    /* 进程收尾后把管道余量读完，避免最后一段输出丢失 */
    for (;;) {
        size_t a = fc_proc_read(p, 0, out_buf, sizeof out_buf);
        if (a) job_append_run(out_buf, a);
        size_t b = fc_proc_read(p, 1, err_buf, sizeof err_buf);
        if (b) job_append_run(err_buf, b);
        if (!a && !b) break;
    }
    fc_proc_free(p);
    j->proc = NULL;
    j->exec.run_exit = j->pexec.run_exit = exit_code;
    if (j->cancel) j->result = FC_CANCELLED;
    else if (j->timed_out) j->result = FC_TIMED_OUT;
    else j->result = exit_code == 0 ? FC_OK : FC_RUN_FAILED;
}

static void *job_thread(void *arg) {
    run_job *j = arg;
    fc_build_config cfg = {
        .extra_cflags = j->extra_cflags, .extra_cxxflags = j->extra_cxxflags,
        .link_libs = j->link_libs, .run_args = j->run_args,
        .run_cwd = j->run_cwd[0] ? j->run_cwd : NULL,
        .run_env = j->run_env[0] ? j->run_env : NULL,
        .debug = j->debug_build,
    };
    char binary[FC_PATH_CAP] = "", cwd[FC_PATH_CAP] = "";
    fc_result r;
    j->result = FC_OK;
    j->phase = JOB_BUILD;
    if (!j->project_mode) {
        r = fc_compile_live(j->doc, j->cc[0] ? j->cc : "cc", j->cxx[0] ? j->cxx : "c++",
                            &cfg, &j->exec, &j->cancel, job_build_chunk, NULL);
        if (r != FC_OK) j->result = r;
        else if (j->cancel) j->result = FC_CANCELLED;
        else if (j->do_run) {
            snprintf(binary, sizeof binary, "%s%c%s", j->exec.build_dir, fc_path_sep(),
#ifdef _WIN32
                     "program.exe"
#else
                     "program"
#endif
            );
            job_doc_dir(j->doc->path, cwd, sizeof cwd);
        }
    } else {
        r = fc_project_build_live(j->workspace, j->cmake[0] ? j->cmake : "cmake",
                                  j->generator[0] ? j->generator : NULL,
                                  j->cc[0] ? j->cc : NULL, j->cxx[0] ? j->cxx : NULL,
                                  j->make_path[0] ? j->make_path : NULL,
                                  &cfg, &j->pexec, 60000, &j->cancel);
        /* cmake 阶段整段返回（非流式），一次性镜像到构建输出缓冲 */
        pthread_mutex_lock(&j->lock);
        job_append(j->bout, &j->bout_len, FC_OUTPUT_CAP, j->pexec.output, strlen(j->pexec.output));
        pthread_mutex_unlock(&j->lock);
        if (r != FC_OK) j->result = r;
        else if (j->cancel) j->result = FC_CANCELLED;
        else if (j->do_run) {
            if (fc_project_binary(j->workspace, j->proj_name, binary, sizeof binary) != FC_OK ||
                !fc_project_binary_exists(j->workspace, j->proj_name)) {
                binary[0] = 0;
                j->lib_only = 1; /* 构建成功但只产出库：跳过运行，沿用决策 0002 */
            } else snprintf(cwd, sizeof cwd, "%s",
                            j->run_cwd[0] ? j->run_cwd : j->workspace);
        }
    }
    if (binary[0] && !j->cancel) job_run_loop(j, binary, cwd);
    /* 把流式缓冲镜像进结果快照，pump 收尾的结构拷贝与旧同步路径一致 */
    pthread_mutex_lock(&j->lock);
    if (j->project_mode) {
        memcpy(j->pexec.run_output, j->rout, j->rout_len + 1);
        j->pexec.result = j->result;
    } else {
        memcpy(j->exec.run_output, j->rout, j->rout_len + 1);
        j->exec.result = j->result;
    }
    pthread_mutex_unlock(&j->lock);
    free(j->doc);
    j->doc = NULL;
    j->phase = JOB_DONE;
    return NULL;
}

static void job_copy(char *dst, size_t cap, const char *src) {
    if (src && *src) snprintf(dst, cap, "%s", src);
    else dst[0] = 0;
}

/* UI 线程调用；保存检查已在各入口做完。成功启动返回 1。 */
static int job_start(app_state *a, editor_tab *tab, int do_run, int project_mode, int debug_force) {
    if (g_job.active) { message_text(a, UI_JOB_BUSY); return 0; }
    if (!project_mode && (!tab || !tab->doc.has_path || tab->doc.dirty)) {
        status(a, FC_INVALID);
        return 0;
    }
    run_job *j = &g_job;
    j->cancel = 0;
    j->project_mode = project_mode;
    /* 0111（0005 §10.4）：调试重建（F9 经确认/直启）强制走调试档、
       构建后不自动运行（由 pump 续启调试会话）；常规构建按全局构建档。 */
    if (debug_force) do_run = 0;
    j->do_run = do_run;
    j->debug_build = a->prefs.preferences.debug_build | (debug_force ? 1 : 0);
    j->then_debug = debug_force ? 1 : 0;
    j->tab_id = project_mode ? 0 : tab->id;
    j->shown_run = 0;
    j->timed_out = j->lib_only = 0;
    j->run_started_ms = 0;
    j->result = FC_OK;
    j->proc = NULL;
    pthread_mutex_lock(&j->lock);
    j->bout_len = j->rout_len = j->inq_len = 0;
    j->bout[0] = j->rout[0] = j->inq[0] = 0;
    pthread_mutex_unlock(&j->lock);
    memset(&j->exec, 0, sizeof j->exec);
    j->exec.compile_exit = j->exec.run_exit = -1;
    memset(&j->pexec, 0, sizeof j->pexec);
    j->pexec.configure_exit = j->pexec.build_exit = j->pexec.run_exit = -1;
    job_copy(j->cc, sizeof j->cc, compiler_cc(a));
    job_copy(j->cxx, sizeof j->cxx, compiler_cxx(a));
    job_copy(j->cmake, sizeof j->cmake, project_mode ? cmake_tool(a) : NULL);
    job_copy(j->generator, sizeof j->generator, a->prefs.preferences.generator);
    { /* 0005 R3：Ninja 生成器时把 kit 的 ninja 送进 CMAKE_MAKE_PROGRAM 槽。 */
        const fc_kit *kit = active_kit(a);
        const char *build_tool = NULL;
        if (project_mode && kit)
            build_tool = (strstr(j->generator, "Ninja") && kit->ninja[0]) ? kit->ninja : kit->make;
        job_copy(j->make_path, sizeof j->make_path, build_tool);
    }
    job_copy(j->extra_cflags, sizeof j->extra_cflags, a->prefs.preferences.extra_cflags);
    job_copy(j->extra_cxxflags, sizeof j->extra_cxxflags, a->prefs.preferences.extra_cxxflags);
    job_copy(j->link_libs, sizeof j->link_libs, a->prefs.preferences.link_libs);
    job_copy(j->run_args, sizeof j->run_args, a->prefs.preferences.run_args);
    job_copy(j->run_cwd, sizeof j->run_cwd, a->prefs.preferences.run_cwd);
    job_copy(j->run_env, sizeof j->run_env, a->prefs.preferences.run_env);
    job_copy(j->workspace, sizeof j->workspace, a->session.workspace);
    if (project_mode) job_copy(j->proj_name, sizeof j->proj_name, base_name(a->session.workspace));
    else j->proj_name[0] = 0;
    j->doc = NULL;
    if (!project_mode) {
        j->doc = malloc(sizeof *j->doc);
        if (!j->doc) { status(a, FC_IO); return 0; }
        *j->doc = tab->doc;
    }
    j->active = 1;
    j->phase = JOB_BUILD;
    pthread_t th;
    if (pthread_create(&th, NULL, job_thread, j) != 0) {
        free(j->doc);
        j->doc = NULL;
        j->active = 0;
        j->phase = JOB_IDLE;
        status(a, FC_IO);
        return 0;
    }
    pthread_detach(th);
    return 1;
}

/* 停止请求：POSIX 的编译流与运行循环轮询 cancel；运行阶段 worker 会杀进程组。 */
static void job_stop(app_state *a) {
    if (!g_job.active) return;
    g_job.cancel = 1;
    (void)a;
}

/* 把输入栏草稿作为一行压入 stdin 待发队列（运行阶段有效）。 */
static void job_send_input(app_state *a) {
    run_job *j = &g_job;
    size_t n = strlen(a->ui.run_input);
    if (!j->active || j->phase != JOB_RUNNING || !n) return;
    pthread_mutex_lock(&j->lock);
    if (n + 1 <= FC_JOB_INQ_CAP - 1 - j->inq_len) {
        memcpy(j->inq + j->inq_len, a->ui.run_input, n);
        j->inq_len += n;
        j->inq[j->inq_len++] = '\n';
        j->inq[j->inq_len] = 0;
        a->ui.run_input[0] = 0;
    } else {
        message_text(a, UI_JOB_INPUT_FULL);
    }
    pthread_mutex_unlock(&j->lock);
}

static editor_tab *job_target_tab(app_state *a) {
    if (!g_job.tab_id) return NULL;
    for (int i = 0; i < a->session.count; i++)
        if (a->session.tabs[i]->id == g_job.tab_id) return a->session.tabs[i];
    return NULL;
}

/* 清空输出面板内容（任务缓冲与当前归属的执行缓冲一起清）。 */
static void job_clear_output(app_state *a) {
    run_job *j = &g_job;
    pthread_mutex_lock(&j->lock);
    j->bout_len = j->rout_len = 0;
    j->bout[0] = j->rout[0] = 0;
    pthread_mutex_unlock(&j->lock);
    if (j->project_mode) {
        a->session.project_exec.output[0] = 0;
        a->session.project_exec.run_output[0] = 0;
    } else {
        editor_tab *tab = job_target_tab(a);
        if (tab) {
            tab->execution.build_output[0] = 0;
            tab->execution.run_output[0] = 0;
        }
    }
}

/* 每帧调用：镜像流式缓冲、按阶段切换标签、收尾回收。 */
static void job_pump(app_state *a) {
    run_job *j = &g_job;
    if (!j->active) return;
    editor_tab *tab = j->project_mode ? NULL : job_target_tab(a);
    char *dst_b = j->project_mode ? a->session.project_exec.output
                                  : (tab ? tab->execution.build_output : NULL);
    char *dst_r = j->project_mode ? a->session.project_exec.run_output
                                  : (tab ? tab->execution.run_output : NULL);
    pthread_mutex_lock(&j->lock);
    if (dst_b) memcpy(dst_b, j->bout, j->bout_len + 1);
    if (dst_r) memcpy(dst_r, j->rout, j->rout_len + 1);
    pthread_mutex_unlock(&j->lock);
    if (j->phase == JOB_RUNNING && !j->shown_run) {
        j->shown_run = 1;
        show_bottom(a, 1);
    }
    if (j->phase != JOB_DONE) return;
    /* worker 可能在 pump 观察到 JOB_RUNNING 之前一路跑完：收尾时仍保证
       构建成功的运行任务展示运行标签（与旧同步路径一致）。 */
    if (j->do_run && !j->lib_only) {
        int build_ok = j->project_mode ? j->pexec.build_exit == 0
                                       : j->exec.compile_exit == 0;
        if (build_ok) show_bottom(a, 1);
    }
    if (j->project_mode) a->session.project_exec = j->pexec;
    else if (tab) tab->execution = j->exec;
    if (j->lib_only) message_text(a, UI_PROJECT_LIB_ONLY);
    else status(a, j->result);
    if (j->then_debug && j->result == FC_OK && !j->lib_only) {
        /* 0111：调试重建续启——血统已随上面两行写入 execution/pexec，
           直接走正式入口复用三态判断（gdb 变化等情况由入口自查）。 */
        debug_start_action(a);
    }
    j->active = 0;
    j->phase = JOB_IDLE;
}

/* ---- 0112（0005 §五约束 3）：payload.sha256 校验后台作业 ----
   同步核对整棵 compilers 树为秒级，禁止阻塞启动/交互；镜像 run_job：
   参数快照进作业体，worker 只写终态，UI 线程每帧 payload_pump 消费。
   无清单（轻量版）start 直接空转，行为与基线一致。 */
typedef struct {
    pthread_mutex_t lock;
    int active;          /* UI 线程置 1；pump 消费完清零 */
    volatile int done;   /* worker 已写 result，待 pump 取走 */
    char install[FC_PATH_CAP];
    fc_edition ed;       /* 清单快照，worker 不触碰 app_state */
    fc_edition_verify_out result;
    int ran;
} payload_job;
static payload_job g_payload = { .lock = PTHREAD_MUTEX_INITIALIZER };

static void *payload_thread(void *arg) {
    payload_job *p = arg;
    fc_edition_verify_out v;
    int ran = fc_edition_verify(p->install, &p->ed, &v);
    pthread_mutex_lock(&p->lock);
    p->result = v;
    p->ran = ran;
    p->done = 1;
    pthread_mutex_unlock(&p->lock);
    return NULL;
}

static void payload_verify_start(void) {
    if (g_payload.active) return;                    /* 进行中不重入 */
    char install[FC_PATH_CAP];
    if (!fc_install_dir(install, sizeof install)) return;
    fc_edition ed;
    if (!fc_edition_probe(install, &ed)) return;     /* 轻量版：无清单无可校验 */
    payload_job *p = &g_payload;
    snprintf(p->install, sizeof p->install, "%s", install);
    p->ed = ed;
    p->ran = 0;
    memset(&p->result, 0, sizeof p->result);
    p->done = 0;
    p->active = 1;
    pthread_t th;
    if (pthread_create(&th, NULL, payload_thread, p) != 0) {
        p->active = 0;
        return;
    }
    pthread_detach(th);
}

static void payload_pump(app_state *a) {
    payload_job *p = &g_payload;
    if (!p->active || !p->done) return;
    pthread_mutex_lock(&p->lock);
    a->dlg.payload = p->result;
    a->dlg.payload_ran = p->ran;
    p->done = 0;
    pthread_mutex_unlock(&p->lock);
    p->active = 0;
    /* 校验失败弹一次性提示（§227）：清单缺失/通过不出弹窗。 */
    if (a->dlg.payload_ran && a->dlg.payload.state == 2 && !a->dlg.payload_shown) {
        a->dlg.payload_shown = true;
        a->dlg.open[FC_DIALOG_PAYLOAD_VERIFY] = true;
    }
}

/* 5.5 自动滚动（0093 完整实现）：CUI 方寸补丁 cui_textarea_scroll 按 id 推滚动，
   不再依赖文本区持有焦点；越界值由下一帧钳制到内容底部。流式期间上滚会被贴回，
   回看历史请关闭「自动滚动」复选框。 */
static void job_autoscroll(cui_ctx *ui, app_state *a, const char *textarea_id) {
    if (!a->session.output_autoscroll || !g_job.active) return;
    if (g_job.phase != JOB_BUILD && g_job.phase != JOB_RUNNING) return;
    cui_textarea_scroll(ui, textarea_id, 1e9f); /* 越大越贴尾，钳制在 CUI 侧 */
}

/* ---- 5.3 诊断行解析与跳转（第一步）---------------------------------------
   识别 clang/gcc 风格 `path:line[:col]: error|fatal error|warning|note: …`。
   点击后打开目标文件，跳转坐标延后到编辑器 id 作用域内消费。 */
static int parse_diag(const char *line, char *path, size_t pcap,
                      int *pline, int *pcol, int *psev) {
    for (const char *p = line; *p; p++) {
        if (*p != ':') continue;
        const char *q = p + 1;
        if (*q < '0' || *q > '9') continue; /* 盘符 "C:\" 之类不接数字，自然跳过 */
        int ln = 0;
        while (*q >= '0' && *q <= '9') { ln = ln * 10 + (*q - '0'); q++; if (ln > 1000000) break; }
        if (*q != ':') continue;
        const char *t = q + 1;
        int col = 0;
        while (*t >= '0' && *t <= '9') { col = col * 10 + (*t - '0'); t++; if (col > 1000000) break; }
        if (col > 0) { if (*t != ':') continue; t++; } /* 三段式才有列号段 */
        if (*t != ' ') continue;
        t++;
        int sev = !strncmp(t, "error", 5) || !strncmp(t, "fatal", 5) ? 1 :
                  !strncmp(t, "warning", 7) ? 2 :
                  !strncmp(t, "note", 4) ? 0 : -1;
        if (sev < 0) continue;
        size_t plen = (size_t)(p - line);
        while (plen && line[plen - 1] == ' ') plen--;
        if (!plen || plen >= pcap) continue;
        /* 路径段内部不得再含冒号（Windows 盘符 "X:\" 除外），否则 ":5:9: error:" 这类残缺行会误配 */
        int bad = 0;
        for (const char *c = line; c < line + plen; c++)
            if (*c == ':' && !(c == line + 1 &&
                               ((line[0] >= 'A' && line[0] <= 'Z') || (line[0] >= 'a' && line[0] <= 'z')) &&
                               (c[1] == '\\' || c[1] == '/'))) { bad = 1; break; }
        if (bad) continue;
        memcpy(path, line, plen);
        path[plen] = 0;
        *pline = ln;
        *pcol = col > 0 ? col : 1;
        *psev = sev;
        return 1;
    }
    return 0;
}

static void diag_jump(app_state *a, const char *path, int ln, int col) {
    struct stat st;
    char abs[FC_PATH_CAP];
    if (path[0] == '/' || (path[0] && path[1] == ':' && (path[2] == '\\' || path[2] == '/')))
        snprintf(abs, sizeof abs, "%s", path);
    else if (a->session.workspace[0]) {
        size_t wlen = strlen(a->session.workspace);
        char sep[2] = { fc_path_sep(), 0 };
        if (wlen && (a->session.workspace[wlen - 1] == '/' || a->session.workspace[wlen - 1] == '\\')) sep[0] = 0;
        snprintf(abs, sizeof abs, "%s%s%s", a->session.workspace, sep, path);
        /* make 输出的相对路径常以 build 目录为基准 */
        if (stat(abs, &st)) snprintf(abs, sizeof abs, "%s%cbuild%c%s", a->session.workspace, fc_path_sep(), fc_path_sep(), path);
    } else snprintf(abs, sizeof abs, "%s", path);
    if (stat(abs, &st) || !S_ISREG(st.st_mode)) { status(a, FC_IO); return; }
    open_path(a, abs); /* 已打开的标签会被直接激活 */
    editor_tab *tab = current(a);
    if (tab) {
        a->ui.jump_tab_id = (int)tab->id;
        a->ui.jump_line = ln;
        a->ui.jump_col = col;
    }
}

/* 5.3 第二步（0092）：收集属于 doc_path 的诊断行作为 gutter 标记。
   相对路径基准与 diag_jump 一致（workspace/、workspace/build/）。
   sev 映射：parse_diag 1=error→0，2=warning→1；note 不标。 */
#define FC_DIAG_MARK_CAP 64
static int collect_diag_marks(const char *build_text, const char *workspace,
                              const char *doc_path, cui_diag_mark *out, int cap) {
    if (!build_text || !*build_text || !doc_path || !*doc_path) return 0;
    char lb[512], dp[FC_PATH_CAP];
    int ln = 0, dc = 1, ds = 0, n = 0;
    const char *lp = build_text;
    while (*lp) {
        const char *nl = strchr(lp, '\n');
        size_t len = nl ? (size_t)(nl - lp) : strlen(lp);
        if (len >= sizeof lb) len = sizeof lb - 1;
        memcpy(lb, lp, len);
        lb[len] = 0;
        if (parse_diag(lb, dp, sizeof dp, &ln, &dc, &ds) && (ds == 1 || ds == 2)) {
            int match = !strcmp(dp, doc_path);
            if (!match && workspace && *workspace &&
                dp[0] != '/' && !(dp[0] && dp[1] == ':' && (dp[2] == '\\' || dp[2] == '/'))) {
                char abs[FC_PATH_CAP];
                if (snprintf(abs, sizeof abs, "%s%c%s", workspace, fc_path_sep(), dp) < (int)sizeof abs &&
                    !strcmp(abs, doc_path)) match = 1;
                else if (snprintf(abs, sizeof abs, "%s%cbuild%c%s", workspace, fc_path_sep(), fc_path_sep(), dp) < (int)sizeof abs &&
                         !strcmp(abs, doc_path)) match = 1;
            }
            if (match && n < cap) {
                out[n].line = ln;
                out[n].severity = ds == 1 ? 0 : 1;
                n++;
            }
        }
        if (!nl) break;
        lp = nl + 1;
    }
    return n;
}

/* Project build stage shared by F9 (compile/build only) and F5. */
static void build_project(app_state *a) {
    if (job_busy(a)) return;
    if (dirty_tabs(a) && !save_all(a)) return;
    reset_project_exec(a);
    if (!job_start(a, NULL, 0, 1, 0)) return;
    show_bottom(a, 0);
}

static void refresh_git(app_state *a) {
    if (!a->session.workspace[0]) return;
    /* fc_git_state 约 2MB，放栈上会击穿 Windows 默认 1MB 栈（0xc00000fd）；
       仅 UI 线程调用且不重入，用 static 快照。 */
    static fc_git_state prev;
    memcpy(&prev, &a->git.git_state, sizeof prev);
    fc_result r = fc_git_refresh(git_tool(a), a->session.workspace, &a->git.git_state);
    if (r != FC_OK) memcpy(&a->git.git_state, &prev, sizeof prev); /* 瞬时失败不清空已知仓库状态，否则侧栏 Git 图标会闪没 */
}

static void git_init_repo(app_state *a) {
    char output[FC_OUTPUT_CAP];
    fc_result result = fc_git_init(git_tool(a), a->session.workspace, output, sizeof output);
    if (result != FC_OK) { status(a, result); return; }
    a->dlg.open[FC_DIALOG_GIT_INIT] = false; /* 成功即关闭确认框，失败保留让用户看到状态栏报错 */
    refresh_git(a);
    message_text(a, UI_RESULT_OK);
}

/* 0113（Git 异步化）：三操作统一入口——作业线程执行（clone 模式），
   UI 每帧 git_op_pump 消费。git 不可用等失败在作业内以 done=2 呈现，
   对话框直接展示 git 原始输出；运行中重入在此兜底拒绝（按钮侧已置灰）。 */
static bool git_op_begin(app_state *a, fc_git_op_kind kind) {
    if (a->dlg.git_op_job) return false;
    fc_git_op_job *j = fc_git_op_start(git_tool(a), a->session.workspace, kind,
                                       kind == FC_GIT_OP_COMMIT ? a->dlg.git_commit_msg : NULL);
    if (!j) return false;
    a->dlg.git_op_job = j;
    a->dlg.git_op_kind = (int)kind;
    a->dlg.git_op_pct = 0;
    a->dlg.git_op_phase[0] = 0;
    a->dlg.git_op_output[0] = 0;
    a->dlg.git_op_err[0] = 0;
    a->dlg.git_op_cancelling = false;
    a->dlg.open[FC_DIALOG_GIT_OP] = true;
    return true;
}

static void git_stage_all(app_state *a) {
    char output[FC_OUTPUT_CAP];
    fc_result result = fc_git_add_all(git_tool(a), a->session.workspace, output, sizeof output);
    if (result != FC_OK) { status(a, result); return; }
    refresh_git(a);
    message_text(a, UI_RESULT_OK);
}

static void git_do_commit(app_state *a) {
    if (!a->dlg.git_commit_msg[0]) { message_text(a, UI_GIT_MSG_REQUIRED); return; }
    if (!git_op_begin(a, FC_GIT_OP_COMMIT)) return;
    /* 成功在 pump 里清草稿并关提交对话框；失败/取消保留草稿以便重试。 */
}

static void git_load_diff(app_state *a) {
    if (!a->dlg.git_diff_path[0]) return;
    fc_result result = a->dlg.git_diff_staged
        ? fc_git_diff_staged(git_tool(a), a->session.workspace, a->dlg.git_diff_path,
                             a->dlg.git_diff_text, sizeof a->dlg.git_diff_text)
        : fc_git_diff(git_tool(a), a->session.workspace, a->dlg.git_diff_path,
                      a->dlg.git_diff_text, sizeof a->dlg.git_diff_text);
    a->dlg.git_diff_loaded = (result == FC_OK);
}

/* Per-file staging actions; the path comes from git's own output, never user text. */
static void git_stage_path(app_state *a, const char *path) {
    char output[FC_OUTPUT_CAP];
    fc_result result = fc_git_add_path(git_tool(a), a->session.workspace, path,
                                       output, sizeof output);
    if (result != FC_OK) { status(a, result); return; }
    refresh_git(a);
}

static void git_unstage_path(app_state *a, const char *path) {
    char output[FC_OUTPUT_CAP];
    fc_result result = fc_git_unstage_path(git_tool(a), a->session.workspace, path,
                                           output, sizeof output);
    if (result != FC_OK) { status(a, result); return; }
    refresh_git(a);
}

static void git_unstage_all(app_state *a) {
    char output[FC_OUTPUT_CAP];
    fc_result result = fc_git_unstage_all(git_tool(a), a->session.workspace,
                                          output, sizeof output);
    if (result != FC_OK) { status(a, result); return; }
    refresh_git(a);
}

static void git_push(app_state *a) {
    git_op_begin(a, FC_GIT_OP_PUSH);
}

static void git_pull(app_state *a) {
    git_op_begin(a, FC_GIT_OP_PULL);
}

/* 0113（Git 异步化）：每帧消费作业终态。成功/取消自动关作业窗；
   失败保留窗口展示 git 原始输出（同步层此前会丢弃输出，只报一行错误码）。 */
static void git_op_pump(app_state *a) {
    if (!a->dlg.git_op_job) return;
    int pct = 0, code = 0;
    char phase[128] = "", out[FC_OUTPUT_CAP] = "", err[512] = "";
    int st = fc_git_op_poll(a->dlg.git_op_job, &pct, phase, sizeof phase, &code,
                            out, sizeof out, err, sizeof err);
    a->dlg.git_op_pct = pct;
    snprintf(a->dlg.git_op_phase, sizeof a->dlg.git_op_phase, "%s", phase);
    if (st == 0) return;
    snprintf(a->dlg.git_op_output, sizeof a->dlg.git_op_output, "%s", out);
    snprintf(a->dlg.git_op_err, sizeof a->dlg.git_op_err, "%s", err);
    fc_git_op_free(a->dlg.git_op_job);
    a->dlg.git_op_job = NULL;
    a->dlg.git_op_cancelling = false;
    if (st == 2) return;           /* 失败：对话框保留，用户看完输出后手动关闭 */
    a->dlg.open[FC_DIALOG_GIT_OP] = false;
    if (st == 1) {
        if (a->dlg.git_op_kind == FC_GIT_OP_COMMIT) {
            a->dlg.git_commit_msg[0] = 0;
            a->dlg.open[FC_DIALOG_GIT_COMMIT] = false;
        }
        refresh_git(a);            /* 既有语义：操作成功后同步刷新（详见任务档"明确不做"） */
        if (a->dlg.git_diff_path[0]) git_load_diff(a);
        message_text(a, UI_RESULT_OK);
    } else if (st == 3) {
        message_text(a, UI_GIT_OP_CANCELLED);
    }
}

/* F5 semantics (decision 0002): a project workspace always runs the project
   flow; a plain folder or no workspace keeps the single-file behaviour.
   0116（批次 C3）：返回 1＝任务已受理；0＝未启动并把英文原因写进 err，
   ide_build_run 据此对模型回真话，UI 入口忽略返回值只看 session.message。 */
static int build_run_dispatch(app_state *a, char *err, size_t cap) {
    if (a->session.project_mode) {
        if (job_busy(a)) {
            snprintf(err, cap, "error: a build/run job is already active");
            return 0;
        }
        const char *name = base_name(a->session.workspace);
        if (fc_project_name_valid(name) != FC_OK) {
            message_text(a, UI_PROJECT_NOT_TARGET);
            snprintf(err, cap, "error: the workspace is not a runnable project target");
            return 0;
        }
        if (dirty_tabs(a) && !save_all(a)) {
            snprintf(err, cap, "error: saving dirty tabs failed");
            return 0;
        }
        reset_project_exec(a);
        if (!job_start(a, NULL, 1, 1, 0)) {
            snprintf(err, cap, "error: could not start the job");
            return 0;
        }
    } else {
        editor_tab *tab = current(a);
        if (!tab) {
            snprintf(err, cap, "error: no C/C++ file tab is active to run");
            return 0;
        }
        if (job_busy(a)) {
            snprintf(err, cap, "error: a build/run job is already active");
            return 0;
        }
        if ((tab->doc.dirty || !tab->doc.has_path) && !save_file(a)) {
            snprintf(err, cap, "error: saving the current file failed");
            return 0;
        }
        reset_execution(tab);
        if (!job_start(a, tab, 1, 0, 0)) {
            snprintf(err, cap, "error: could not start the job");
            return 0;
        }
    }
    show_bottom(a, 0);
    snprintf(err, cap, "ok");
    return 1;
}

static void build_run_action(app_state *a) {
    char err[256];
    (void)build_run_dispatch(a, err, sizeof err);
}

static void compile_action(app_state *a) {
    if (a->session.project_mode) build_project(a);
    else compile_file(a);
}

static void open_new_page(app_state *a, int kind) {
    a->dlg.open[FC_DIALOG_NEW_PAGE] = true;
    a->dlg.new_kind = kind;
    a->dlg.wizard_name[0] = 0;
    snprintf(a->dlg.wizard_dir, sizeof a->dlg.wizard_dir, "%s", a->session.workspace);
    a->dlg.wizard_lang = FC_C;
    a->dlg.wizard_shared = 0;
}

/* Joins dir/name the way project.c's join_path does, for display paths. */
static void project_root(char *out, size_t cap, const char *dir, const char *name) {
    size_t length = strlen(dir);
    char sep[2] = { fc_path_sep(), 0 };
    if (length && (dir[length - 1] == '/' || dir[length - 1] == '\\')) sep[0] = 0;
    snprintf(out, cap, "%s%s%s", dir, sep, name);
}

/* Create from the merged 新建 page. File kinds open an untitled tab; project
   kinds follow decision 0002: switch the workspace and open entry files. */
static void create_from_page(app_state *a) {
    if (a->dlg.new_kind < 2 || a->dlg.new_kind == 4) {
        a->dlg.open[FC_DIALOG_NEW_PAGE] = false;
        new_file(a, a->dlg.new_kind == 0 ? FC_C : a->dlg.new_kind == 1 ? FC_CPP : FC_MD);
        a->session.message[0] = 0;
        a->session.has_result_message = false;
        a->session.last_message_key = UI_TEXT_COUNT;
        return;
    }
    fc_project_desc desc;
    memset(&desc, 0, sizeof desc);
    snprintf(desc.dir, sizeof desc.dir, "%s", a->dlg.wizard_dir);
    snprintf(desc.name, sizeof desc.name, "%s", a->dlg.wizard_name);
    desc.type = a->dlg.new_kind == 3 ? FC_PROJECT_LIB : FC_PROJECT_APP;
    desc.language = (fc_language)a->dlg.wizard_lang;
    desc.shared_lib = a->dlg.wizard_shared;
    char report[8192];
    fc_result result = fc_project_create(&desc, report, sizeof report);
    if (result != FC_OK) { status(a, result); return; }
    char root[FC_PATH_CAP];
    project_root(root, sizeof root, a->dlg.wizard_dir, desc.name);
    /* 切换可能因脏标签延后到确认弹窗之后，收尾动作只依赖这些持久化的向导状态。 */
    snprintf(a->dlg.wizard_dir, sizeof a->dlg.wizard_dir, "%s", root);
    snprintf(a->dlg.wizard_name, sizeof a->dlg.wizard_name, "%s", desc.name);
    a->dlg.wizard_lang = desc.language;
    a->dlg.open[FC_DIALOG_NEW_PAGE] = false;
    request_switch_workspace(a, root, 1);
}

static bool *folder_open(app_state *a, const char *path) {
    for (int i = 0; i < a->session.folder_count; i++)
        if (!strcmp(a->session.folders[i].path, path)) return &a->session.folders[i].open;
    if (a->session.folder_count == MAX_FOLDERS) return NULL;
    folder_state *folder = &a->session.folders[a->session.folder_count++];
    snprintf(folder->path, sizeof folder->path, "%s", path);
    folder->open = false;
    return &folder->open;
}

static bool folder_state_valid(const app_state *a, const char *path);
static void refresh_workspace(app_state *a);
static void ws_menu_items(cui_ctx *ui, app_state *a, const char *path, bool is_dir);
static void ws_tree_handle_drop(app_state *a, const cui_tree_table_events *ev);
static void workspace_root_menu(cui_ctx *ui, app_state *a);

/* Enumerate only expanded directories. Limit depth and rows so a large folder
   cannot freeze the immediate-mode UI. Noise entries (Git internals, build
   output, object files, OS metadata) are filtered by name to keep the tree
   focused on source. */
static bool ws_is_noise(const char *name, bool is_dir) {
    if (!name || !name[0]) return true;
    if (!strcmp(name, ".git") || !strcmp(name, ".fangcun") ||
        (is_dir && !strcmp(name, "build")))
        return true;
    if (!is_dir) {
        size_t len = strlen(name);
        if ((len > 2 && !strcmp(name + len - 2, ".o")) ||
            (len > 4 && !strcmp(name + len - 4, ".obj")) ||
            !strcmp(name, ".DS_Store"))
            return true;
    }
    return false;
}

/* Tree sort: directories first (a→z), then non-dot files (a→z), then dotfiles
   (a→z by name after stripping leading dots). */
static int ws_tree_cmp(const void *pa, const void *pb) {
    const cui_file_entry *ea = pa, *eb = pb;
    bool da = ea->dir, db = eb->dir;
    if (da != db) return da ? -1 : 1;
    const char *na = ea->name, *nb = eb->name;
    bool dot_a = na[0] == '.', dot_b = nb[0] == '.';
    if (dot_a != dot_b) return dot_a ? 1 : -1;
    if (dot_a) { na++; nb++; }   /* strip leading dot for dotfile sort key */
    int c = strcmp(na, nb);
    return c ? c : (na[0] ? 0 : (nb[0] ? -1 : 0));
}

/* File-type icon by extension: C/C++ source gets CODE, text gets FILE_TEXT,
   images get IMAGE, everything else gets the generic FILE icon. */
static const char *ws_file_icon(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot || !dot[1]) return CUI_ICON_FILE;
    const char *ext = dot + 1;
    if (!strcmp(ext, "c") || !strcmp(ext, "h") || !strcmp(ext, "cpp") ||
        !strcmp(ext, "cc") || !strcmp(ext, "hpp") || !strcmp(ext, "cxx"))
        return CUI_ICON_CODE;
    if (!strcmp(ext, "txt") || !strcmp(ext, "md") || !strcmp(ext, "log"))
        return CUI_ICON_FILE_TEXT;
    if (!strcmp(ext, "png") || !strcmp(ext, "jpg") || !strcmp(ext, "jpeg") ||
        !strcmp(ext, "gif") || !strcmp(ext, "webp") || !strcmp(ext, "svg") ||
        !strcmp(ext, "bmp"))
        return CUI_ICON_IMAGE;
    return CUI_ICON_FILE;
}

/* ---- 工作区树表（cui_tree_table + 拖拽移动）----
   轻量树无拖拽能力，迁移到树表：节点数组由应用持有，目录内容惰性加载；
   展开状态以 a->session.folders[] 为唯一来源，内容变化时失效重建（保留光标与选中），
   刷新或换工作区通过交替表 id 重置网格内部滚动，代替旧的 cui_scroll_to。 */
static const char *ws_tree_id(app_state *a) {
    return a->ws.ws_tree_gen ? "workspace-tree-b" : "workspace-tree";
}

static bool folder_is_open(app_state *a, const char *path) {
    for (int i = 0; i < a->session.folder_count; i++)
        if (!strcmp(a->session.folders[i].path, path)) return a->session.folders[i].open;
    return false;
}

/* 按父链把节点拼成工作区内的完整路径（'/' 分隔，与标签页路径同源）。 */
static bool ws_node_path(app_state *a, int node, char *out, size_t cap) {
    if (node < 0 || node >= a->ws.ws_node_count) return false;
    const char *seg[MAX_DEPTH + 2];
    int depth = 0;
    for (int n = node; n >= 0; n = a->ws.ws_nodes[n].parent) {
        if (depth >= (int)(sizeof seg / sizeof seg[0])) return false;
        seg[depth++] = a->ws.ws_meta[n].name;
    }
    size_t used = strlen(a->ws.ws_tree_ws);
    if (used >= cap) return false;
    memcpy(out, a->ws.ws_tree_ws, used + 1);
    for (int i = depth - 1; i >= 0; i--) {
        int n = snprintf(out + used, cap - used, "%c%s", fc_path_sep(), seg[i]);
        if (n < 0 || (size_t)n >= cap - used) return false;
        used += (size_t)n;
    }
    return true;
}

static int ws_node_depth(app_state *a, int node) {
    int depth = 0;
    for (int n = a->ws.ws_nodes[node].parent; n >= 0; n = a->ws.ws_nodes[n].parent) depth++;
    return depth;   /* 顶层为 0 */
}

/* 与旧 draw_folder 相同的符号链接逃逸拦截：子项 realpath 必须仍在工作区内。 */
static bool ws_child_contained(app_state *a, const char *child) {
#ifdef _WIN32
    (void)a; (void)child;
    return true;
#else
    char root[FC_PATH_CAP], physical[FC_PATH_CAP];
    if (!realpath(a->ws.ws_tree_ws, root) || !realpath(child, physical)) return false;
    size_t root_len = strlen(root);
    return !strncmp(physical, root, root_len) &&
           (!physical[root_len] || physical[root_len] == '/');
#endif
}

/* 枚举 parent 目录的一层子项追加进节点数组。返回 false 表示提前中止
   （深度上限或目录不可读），调用方据此保留箭头并登记越限提示。 */
static bool ws_tree_load(app_state *a, int parent, int depth) {
    char dir[FC_PATH_CAP];
    if (parent < 0) snprintf(dir, sizeof dir, "%s", a->ws.ws_tree_ws);
    else if (!ws_node_path(a, parent, dir, sizeof dir)) return false;
    if (depth >= MAX_DEPTH) {
        if (a->ws.ws_tree_note == UI_TEXT_COUNT) a->ws.ws_tree_note = UI_DEPTH_LIMIT;
        return false;
    }
    cui_file_entry entries[MAX_ENTRIES];
    char names[32768];
    int count = cui_fs_list(NULL, dir, entries, MAX_ENTRIES, names, sizeof names, true);
    if (count < 0) {
        if (a->ws.ws_tree_note == UI_TEXT_COUNT) a->ws.ws_tree_note = UI_CANNOT_READ_FOLDER;
        return false;
    }
    qsort(entries, (size_t)count, sizeof entries[0], ws_tree_cmp);
    int prev = -1;   /* 本批已链接的最后一个兄弟 */
    for (int i = 0; i < count; i++) {
        const char *name = entries[i].name;
        if (!name || !strcmp(name, ".") || !strcmp(name, "..")) continue;
        if (ws_is_noise(name, entries[i].dir)) continue;
        char child[FC_PATH_CAP];
        int n = snprintf(child, sizeof child, "%s%s%s", dir,
                         dir[strlen(dir) - 1] == '/' || dir[strlen(dir) - 1] == '\\' ? "" : "/", name);
        if (n < 0 || n >= (int)sizeof child) continue;
        if (!ws_child_contained(a, child)) continue;
        if (a->ws.ws_node_count >= MAX_TREE_NODES) {
            if (a->ws.ws_tree_note == UI_TEXT_COUNT) a->ws.ws_tree_note = UI_ENTRY_LIMIT;
            return true;
        }
        int idx = a->ws.ws_node_count++;
        cui_tree_node *nd = &a->ws.ws_nodes[idx];
        nd->parent = parent;
        nd->first_child = -1;
        nd->next_sibling = -1;
        nd->flags = entries[i].dir ? (uint32_t)CUI_TREE_HAS_CHILDREN : 0;
        snprintf(a->ws.ws_meta[idx].name, sizeof a->ws.ws_meta[idx].name, "%s", name);
        a->ws.ws_meta[idx].is_dir = entries[i].dir;
        if (parent >= 0) {
            if (a->ws.ws_nodes[parent].first_child < 0) a->ws.ws_nodes[parent].first_child = idx;
            if (prev >= 0) a->ws.ws_nodes[prev].next_sibling = idx;
        } else {
            if (a->ws.ws_tree_root < 0) a->ws.ws_tree_root = idx;
            if (prev >= 0) a->ws.ws_nodes[prev].next_sibling = idx;
        }
        prev = idx;
        if (entries[i].dir && folder_is_open(a, child)) {
            nd->flags |= CUI_TREE_OPEN;
            if (!ws_tree_load(a, idx, depth + 1)) break;   /* 触底/不可读：整批停止 */
            /* 空目录（或子项全被过滤）展开后不再显示箭头 */
            if (nd->first_child < 0) nd->flags &= ~(uint32_t)CUI_TREE_HAS_CHILDREN;
        }
    }
    if (count == MAX_ENTRIES && a->ws.ws_tree_note == UI_TEXT_COUNT)
        a->ws.ws_tree_note = UI_ENTRY_LIMIT;
    return true;
}

/* 全量重建节点数组。keep_view 时按旧光标与选中路径在新数组中还原位置。 */
static void ws_tree_rebuild(app_state *a, bool keep_view) {
    char cursor_path[FC_PATH_CAP] = "", sel_path[FC_PATH_CAP] = "";
    if (keep_view) {
        if (a->ws.ws_cursor >= 0 && a->ws.ws_cursor < a->ws.ws_node_count)
            ws_node_path(a, a->ws.ws_cursor, cursor_path, sizeof cursor_path);
        for (int i = 0; i < a->ws.ws_node_count; i++) {
            if (!(a->ws.ws_nodes[i].flags & CUI_TREE_SELECTED)) continue;
            if (ws_node_path(a, i, sel_path, sizeof sel_path)) break;
            sel_path[0] = 0;
        }
    }
    a->ws.ws_node_count = 0;
    a->ws.ws_tree_root = -1;
    a->ws.ws_tree_note = UI_TEXT_COUNT;
    snprintf(a->ws.ws_tree_ws, sizeof a->ws.ws_tree_ws, "%s", a->session.workspace);
    ws_tree_load(a, -1, 0);
    a->ws.ws_cursor = -1;
    bool want_cursor = cursor_path[0] != 0;
    bool want_sel = sel_path[0] != 0;
    for (int i = 0; i < a->ws.ws_node_count && (want_cursor || want_sel); i++) {
        char p[FC_PATH_CAP];
        if (!ws_node_path(a, i, p, sizeof p)) continue;
        if (want_cursor && !strcmp(p, cursor_path)) { a->ws.ws_cursor = i; want_cursor = false; }
        if (want_sel && !strcmp(p, sel_path)) {
            a->ws.ws_nodes[i].flags |= CUI_TREE_SELECTED;
            want_sel = false;
        }
    }
    a->ws.ws_tree_ready = true;
    a->ws.ws_tree_stale = false;
    a->ws.ws_tree_full_reset = false;
}

static void ws_tree_invalidate(app_state *a) { a->ws.ws_tree_stale = true; }

static void ws_tree_reload(app_state *a) {
    a->ws.ws_tree_stale = true;
    a->ws.ws_tree_full_reset = true;
}

static const char *ws_tree_label(void *user, int node) {
    const app_state *a = user;
    return node >= 0 && node < a->ws.ws_node_count ? a->ws.ws_meta[node].name : "";
}

/* 磁盘语义只支持“移入目录”：文件落点与条目前后缘一律拒绝。 */
static bool ws_tree_can_drop(void *user, int target, int where) {
    const app_state *a = user;
    return where == CUI_TREE_DROP_INSIDE && target >= 0 && target < a->ws.ws_node_count &&
           a->ws.ws_meta[target].is_dir;
}

static void draw_workspace_tree(cui_ctx *ui, app_state *a) {
    if (!a->session.workspace[0]) return;
    bool same_ws = a->ws.ws_tree_ready && !strcmp(a->ws.ws_tree_ws, a->session.workspace);
    if (!same_ws || a->ws.ws_tree_stale) {
        bool keep = same_ws && !a->ws.ws_tree_full_reset;
        if (!keep) {
            a->ws.ws_tree_gen ^= 1;
            a->ws.ws_tree_tab_path[0] = 0;
        }
        ws_tree_rebuild(a, keep);
    } else {
        a->ws.ws_tree_full_reset = false;
    }

    /* 活动标签变化时树选中跟随（仅路径变化时跳转一次）。 */
    editor_tab *tab = current(a);
    const char *doc_path = tab && tab->doc.has_path ? tab->doc.path : NULL;
    if (doc_path && strcmp(doc_path, a->ws.ws_tree_tab_path) != 0) {
        snprintf(a->ws.ws_tree_tab_path, sizeof a->ws.ws_tree_tab_path, "%s", doc_path);
        for (int i = 0; i < a->ws.ws_node_count; i++) {
            char p[FC_PATH_CAP];
            if (!ws_node_path(a, i, p, sizeof p) || strcmp(p, doc_path)) continue;
            for (int k = 0; k < a->ws.ws_node_count; k++)
                a->ws.ws_nodes[k].flags &= ~(uint32_t)CUI_TREE_SELECTED;
            a->ws.ws_nodes[i].flags |= CUI_TREE_SELECTED;
            a->ws.ws_cursor = i;
            break;
        }
    }

    cui_grid_column cols[] = { { .title = "", .fixed = true } };
    cui_tree_table_begin_ex(ui, ws_tree_id(a), cols, 1, a->ws.ws_nodes, a->ws.ws_node_count,
        &(cui_tree_table_opts){
            .cursor = &a->ws.ws_cursor,
            .label = ws_tree_label,
            .user = a,
            .draggable = true,
            .can_drop = ws_tree_can_drop,
            .row_height = 26,
            .bare = true,
        });
    int n;
    while ((n = cui_tree_table_row(ui)) >= 0) {
        bool dir = a->ws.ws_meta[n].is_dir;
        cui_tree_table_name(ui, a->ws.ws_meta[n].name,
            dir ? ((a->ws.ws_nodes[n].flags & CUI_TREE_OPEN) ? CUI_ICON_FOLDER_OPEN : CUI_ICON_FOLDER)
                : ws_file_icon(a->ws.ws_meta[n].name));
    }
    cui_tree_table_events ev = cui_tree_table_end(ui);

    if (ev.expanded >= 0 && ev.expanded < a->ws.ws_node_count) {
        char p[FC_PATH_CAP];
        if (ws_node_path(a, ev.expanded, p, sizeof p)) {
            bool *o = folder_open(a, p);
            if (o) *o = true;
            ws_persist(a);
        }
    }
    if (ev.collapsed >= 0 && ev.collapsed < a->ws.ws_node_count) {
        char p[FC_PATH_CAP];
        if (ws_node_path(a, ev.collapsed, p, sizeof p)) {
            bool *o = folder_open(a, p);
            if (o) *o = false;
            ws_persist(a);
        }
    }
    for (int k = 0; k < ev.load_count; k++) {
        int node = ev.load[k];
        if (node < 0 || node >= a->ws.ws_node_count) continue;
        bool listed = ws_tree_load(a, node, ws_node_depth(a, node) + 1);
        a->ws.ws_nodes[node].flags &= ~(uint32_t)CUI_TREE_LOADING;
        if (listed && a->ws.ws_nodes[node].first_child < 0)
            a->ws.ws_nodes[node].flags &= ~(uint32_t)CUI_TREE_HAS_CHILDREN;
    }
    if (ev.activated >= 0 && ev.activated < a->ws.ws_node_count) {
        int node = ev.activated;
        char p[FC_PATH_CAP];
        if (ws_node_path(a, node, p, sizeof p)) {
            if (a->ws.ws_meta[node].is_dir) {
                /* 双击目录切换展开/折叠（箭头与键盘路径由树表自理并发事件）。 */
                cui_tree_node *nd = &a->ws.ws_nodes[node];
                if (nd->flags & CUI_TREE_OPEN) {
                    nd->flags &= ~(uint32_t)CUI_TREE_OPEN;
                } else {
                    nd->flags |= CUI_TREE_OPEN;
                    bool listed = ws_tree_load(a, node, ws_node_depth(a, node) + 1);
                    if (listed && nd->first_child < 0) nd->flags &= ~(uint32_t)CUI_TREE_HAS_CHILDREN;
                }
                bool *o = folder_open(a, p);
                if (o) *o = (nd->flags & CUI_TREE_OPEN) != 0;
                ws_persist(a);
            } else {
                open_path(a, p);
            }
        }
    }
    if (ev.drop_count > 0) ws_tree_handle_drop(a, &ev);

    /* 树表右键菜单：end 之后每帧构建；右键本身不打开标签、不改展开状态。 */
    int menu_node = -1;
    if (cui_tree_table_menu_begin(ui, ws_tree_id(a), &menu_node)) {
        char path[FC_PATH_CAP] = "";
        bool dir = false;
        if (menu_node >= 0 && menu_node < a->ws.ws_node_count) {
            dir = a->ws.ws_meta[menu_node].is_dir;
            if (!ws_node_path(a, menu_node, path, sizeof path)) path[0] = 0;
        }
        if (path[0]) ws_menu_items(ui, a, path, dir);
        cui_tree_table_menu_end(ui);
    }
    if (a->ws.ws_tree_note != UI_TEXT_COUNT) cui_muted(ui, T(a, a->ws.ws_tree_note));
}

/* 刷新时的目录状态校验：路径必须仍是工作区内的可读目录。
   非 Windows 用 realpath 校验归属，与 draw_folder 的越界符号链接拦截一致。 */
static bool folder_state_valid(const app_state *a, const char *path) {
    if (!path[0] || !a->session.workspace[0]) return false;
#ifdef _WIN32
    wchar_t *w = fc_wide(path);
    DWORD attrs = w ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    free(w);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    if (stat(path, &st) || !S_ISDIR(st.st_mode)) return false;
    char root[FC_PATH_CAP], physical[FC_PATH_CAP];
    if (!realpath(a->session.workspace, root) || !realpath(path, physical)) return false;
    size_t root_len = strlen(root);
    return !strncmp(physical, root, root_len) &&
           (!physical[root_len] || physical[root_len] == '/');
#endif
}

/* 清理失效的目录展开状态（目录已删、不再是目录或越出工作区），
   保留其余条目的原顺序与展开状态，回收 MAX_FOLDERS 槽位。 */
static void prune_workspace_folders(app_state *a) {
    int kept = 0;
    for (int i = 0; i < a->session.folder_count; i++) {
        if (!folder_state_valid(a, a->session.folders[i].path)) continue;
        if (kept != i) a->session.folders[kept] = a->session.folders[i];
        kept++;
    }
    a->session.folder_count = kept;
}

static bool ws_path_prefix_match(const char *path, const char *prefix) {
    if (!path || !prefix || !prefix[0]) return false;
    size_t len = strlen(prefix);
    while (len > 1 && (prefix[len - 1] == '/' || prefix[len - 1] == '\\')) len--;
    if (strncmp(path, prefix, len) != 0) return false;
    return path[len] == 0 || path[len] == '/' || path[len] == '\\';
}

static bool ws_rewrite_prefix(const char *value, const char *old_prefix, const char *new_prefix,
                              char *out, size_t cap) {
    if (!ws_path_prefix_match(value, old_prefix)) return false;
    size_t len = strlen(old_prefix);
    while (len > 1 && (old_prefix[len - 1] == '/' || old_prefix[len - 1] == '\\')) len--;
    int n = snprintf(out, cap, "%s%s", new_prefix, value + len);
    return n > 0 && (size_t)n < cap;
}

static bool ws_relative_to(const char *root, const char *path, char *rel, size_t cap) {
    if (!root || !root[0] || !path) return false;
    size_t len = strlen(root);
    while (len > 1 && (root[len - 1] == '/' || root[len - 1] == '\\')) len--;
    if (strncmp(path, root, len) != 0) return false;
    const char *p = path + len;
    if (*p && *p != '/' && *p != '\\') return false;
    if (*p == '/' || *p == '\\') p++;
    if (!*p) return false;
    size_t plen = strlen(p);
    if (plen >= cap) return false;
    for (size_t i = 0; i < plen; i++) rel[i] = p[i] == '\\' ? '/' : p[i];
    rel[plen] = 0;
    return true;
}

static ui_text_key ws_error_key(fc_result result) {
    if (result == FC_CONFLICT) return UI_WS_ERR_EXISTS;
    if (result == FC_INVALID) return UI_WS_ERR_OUTSIDE;
    return UI_WS_ERR_IO;
}

static ui_text_key ws_name_status_key(fc_ws_name_status status) {
    switch (status) {
    case FC_WS_NAME_DOT: return UI_WS_ERR_NAME_DOT;
    case FC_WS_NAME_INVALID_CHARS: return UI_WS_ERR_NAME_CHARS;
    case FC_WS_NAME_TRAILING: return UI_WS_ERR_NAME_TRAILING;
    case FC_WS_NAME_RESERVED: return UI_WS_ERR_NAME_RESERVED;
    case FC_WS_NAME_TOO_LONG: return UI_WS_ERR_NAME_LONG;
    case FC_WS_NAME_EMPTY: return UI_WS_ERR_NAME_EMPTY;
    case FC_WS_NAME_OK: default: return UI_TEXT_COUNT;
    }
}

static void ws_expand_dir(app_state *a, const char *dir) {
    a->ws.ws_root_collapsed = false;
    if (!dir || !dir[0] || !strcmp(dir, a->session.workspace)) return;
    bool *expanded = folder_open(a, dir);
    if (expanded) *expanded = true;
}

static void ws_tab_counts_under(const app_state *a, const char *path, int *total, int *dirty) {
    int t = 0, d = 0;
    for (int i = 0; i < a->session.count; i++) {
        if (!a->session.tabs[i]->doc.has_path || !ws_path_prefix_match(a->session.tabs[i]->doc.path, path))
            continue;
        t++;
        if (a->session.tabs[i]->doc.dirty) d++;
    }
    if (total) *total = t;
    if (dirty) *dirty = d;
}

static void ws_close_tabs_under(app_state *a, const char *path) {
    for (int i = a->session.count - 1; i >= 0; i--)
        if (a->session.tabs[i]->doc.has_path && ws_path_prefix_match(a->session.tabs[i]->doc.path, path))
            remove_tab(a, i);
}

static bool ws_clear_git_selection_under(app_state *a, const char *path) {
    if (!a->dlg.git_diff_path[0]) return false;
    char rel[FC_PATH_CAP];
    if (!ws_relative_to(a->session.workspace, path, rel, sizeof rel)) return false;
    if (!ws_path_prefix_match(a->dlg.git_diff_path, rel)) return false;
    a->dlg.git_diff_path[0] = 0;
    a->dlg.git_diff_text[0] = 0;
    a->dlg.git_diff_loaded = false;
    return true;
}

/* 重命名后同步标签页、展开目录与 Git 差异选择；返回差异选择是否被改写。
   0115 切③：改写 doc.path 的同时按新路径重算 doc.language——否则
   main.cpp 改名 main.c 后保存仍按旧语言走 fc_save_impl 一致性检查报
   FC_INVALID，须重开文件才恢复可保存。 */
static bool ws_sync_rename_state(app_state *a, const char *old_path, const char *new_path) {
    for (int i = 0; i < a->session.count; i++) {
        editor_tab *tab = a->session.tabs[i];
        if (!tab->doc.has_path) continue;
        char updated[FC_PATH_CAP];
        if (ws_rewrite_prefix(tab->doc.path, old_path, new_path, updated, sizeof updated)) {
            snprintf(tab->doc.path, sizeof tab->doc.path, "%s", updated);
            tab->doc.language = fc_lang_of(updated);
        }
    }
    for (int i = 0; i < a->session.folder_count; i++) {
        char updated[FC_PATH_CAP];
        if (ws_rewrite_prefix(a->session.folders[i].path, old_path, new_path, updated, sizeof updated))
            snprintf(a->session.folders[i].path, sizeof a->session.folders[i].path, "%s", updated);
    }
    if (!a->dlg.git_diff_path[0]) return false;
    char old_rel[FC_PATH_CAP], new_rel[FC_PATH_CAP];
    if (!ws_relative_to(a->session.workspace, old_path, old_rel, sizeof old_rel) ||
        !ws_relative_to(a->session.workspace, new_path, new_rel, sizeof new_rel)) return false;
    char updated[FC_PATH_CAP];
    if (!ws_rewrite_prefix(a->dlg.git_diff_path, old_rel, new_rel, updated, sizeof updated))
        return false;
    snprintf(a->dlg.git_diff_path, sizeof a->dlg.git_diff_path, "%s", updated);
    a->dlg.git_diff_loaded = false;
    a->dlg.git_diff_text[0] = 0;
    return true;
}

/* 拖拽落点处理：把被拖节点逐个 fc_ws_move 进目标目录，成功后同步标签页路径、
   展开状态、Git 差异选择与 workspace.json。目录移入自身子目录给出专用提示；
   移动中途失败即停止，未移动任何一项时报告失败原因。 */
static void ws_tree_handle_drop(app_state *a, const cui_tree_table_events *ev) {
    if (ev->drop_target < 0 || ev->drop_target >= a->ws.ws_node_count || ev->drop_count <= 0)
        return;
    char dest[FC_PATH_CAP];
    if (!ws_node_path(a, ev->drop_target, dest, sizeof dest)) return;
    for (int k = 0; k < ev->drop_count; k++) {
        int node = ev->dropped[k];
        if (node < 0 || node >= a->ws.ws_node_count || !a->ws.ws_meta[node].is_dir) continue;
        char src[FC_PATH_CAP];
        if (ws_node_path(a, node, src, sizeof src) && ws_path_prefix_match(dest, src)) {
            message_text(a, UI_WS_ERR_INTO_SELF);
            return;
        }
    }
    int moved = 0;
    bool diff_changed = false;
    fc_result fail = FC_OK;
    for (int k = 0; k < ev->drop_count; k++) {
        int node = ev->dropped[k];
        char src[FC_PATH_CAP], out[FC_PATH_CAP];
        if (node < 0 || node >= a->ws.ws_node_count ||
            !ws_node_path(a, node, src, sizeof src)) continue;
        fc_result r = fc_ws_move(a->session.workspace, src, dest, out, sizeof out);
        if (r != FC_OK) { fail = r; break; }
        if (strcmp(src, out) != 0) {
            diff_changed = ws_sync_rename_state(a, src, out) || diff_changed;
            moved++;
        }
    }
    if (!moved) {
        if (fail != FC_OK) message_text(a, ws_error_key(fail));
        return;
    }
    ws_expand_dir(a, dest);
    ws_tree_invalidate(a);
    prune_workspace_folders(a);
    refresh_git(a);
    if (diff_changed) git_load_diff(a);
    ws_persist(a);
    a->session.has_result_message = false;
    a->session.last_message_key = UI_WS_MOVE_DONE;
    fc_format(a->session.message, sizeof a->session.message, UI_WS_MOVE_DONE, moved);
}

static void ws_begin_create(app_state *a, const char *parent, bool folder) {
    snprintf(a->dlg.ws_name_parent, sizeof a->dlg.ws_name_parent, "%s", parent);
    a->dlg.ws_name_input[0] = 0;
    a->dlg.ws_name_error = UI_TEXT_COUNT;
    a->dlg.ws_name_epoch++;
    if (folder) a->dlg.open[FC_DIALOG_WS_NAME_FOLDER] = true;
    else a->dlg.open[FC_DIALOG_WS_NAME_FILE] = true;
}

static void ws_begin_rename(app_state *a, const char *path) {
    snprintf(a->dlg.ws_name_target, sizeof a->dlg.ws_name_target, "%s", path);
    snprintf(a->dlg.ws_name_input, sizeof a->dlg.ws_name_input, "%s", base_name(path));
    a->dlg.ws_name_error = UI_TEXT_COUNT;
    a->dlg.ws_name_epoch++;
    a->dlg.open[FC_DIALOG_WS_RENAME] = true;
}

static void ws_begin_delete(app_state *a, const char *path) {
    snprintf(a->dlg.ws_delete_path, sizeof a->dlg.ws_delete_path, "%s", path);
    a->dlg.ws_delete_error = UI_TEXT_COUNT;
    a->dlg.open[FC_DIALOG_WS_DELETE] = true;
}

static void ws_do_create(app_state *a, bool folder) {
    char created[FC_PATH_CAP];
    fc_result r = folder
        ? fc_ws_create_folder(a->session.workspace, a->dlg.ws_name_parent, a->dlg.ws_name_input,
                              created, sizeof created)
        : fc_ws_create_file(a->session.workspace, a->dlg.ws_name_parent, a->dlg.ws_name_input,
                            created, sizeof created);
    if (r != FC_OK) { a->dlg.ws_name_error = ws_error_key(r); return; }
    if (folder) a->dlg.open[FC_DIALOG_WS_NAME_FOLDER] = false;
    else a->dlg.open[FC_DIALOG_WS_NAME_FILE] = false;
    a->dlg.ws_name_error = UI_TEXT_COUNT;
    prune_workspace_folders(a);
    ws_expand_dir(a, a->dlg.ws_name_parent);
    ws_tree_invalidate(a);
    ws_persist(a);
    clear_message(a);
    if (!folder) open_path(a, created);
}

static void ws_do_rename(app_state *a) {
    char old_path[FC_PATH_CAP], new_path[FC_PATH_CAP];
    snprintf(old_path, sizeof old_path, "%s", a->dlg.ws_name_target);
    fc_result r = fc_ws_rename(a->session.workspace, old_path, a->dlg.ws_name_input,
                               new_path, sizeof new_path);
    if (r != FC_OK) { a->dlg.ws_name_error = ws_error_key(r); return; }
    a->dlg.open[FC_DIALOG_WS_RENAME] = false;
    a->dlg.ws_name_error = UI_TEXT_COUNT;
    if (strcmp(old_path, new_path) != 0) {
        bool diff_changed = ws_sync_rename_state(a, old_path, new_path);
        prune_workspace_folders(a);
        ws_tree_invalidate(a);
        refresh_git(a);
        if (diff_changed) git_load_diff(a);
        ws_persist(a);
    }
    clear_message(a);
}

static void ws_do_delete(app_state *a) {
    char target[FC_PATH_CAP];
    snprintf(target, sizeof target, "%s", a->dlg.ws_delete_path);
    fc_result r = fc_ws_delete(a->session.workspace, target);
    if (r != FC_OK) { a->dlg.ws_delete_error = ws_error_key(r); return; }
    a->dlg.open[FC_DIALOG_WS_DELETE] = false;
    a->dlg.ws_delete_error = UI_TEXT_COUNT;
    ws_close_tabs_under(a, target);
    ws_clear_git_selection_under(a, target);
    prune_workspace_folders(a);
    ws_tree_invalidate(a);
    refresh_git(a);
    ws_persist(a);
    clear_message(a);
}

/* 工作区面板的刷新按钮：清理失效目录状态并整树重载；树表 id 交替使内部滚动
   与光标复位（等价旧版的 cui_scroll_to 回顶），磁盘内容由下一帧重新枚举。 */
static void refresh_workspace(app_state *a) {
    if (!a->session.workspace[0]) return;
    prune_workspace_folders(a);
    ws_tree_reload(a);
}

/* 以 root（当前项目主目录）为根计算 full 的相对路径；full 不在 root
   之下时回退为完整路径，保证剪贴板内容始终可用。 */
static const char *ws_relative_path(const char *root, const char *full,
                                    char *out, size_t cap) {
    size_t rl = strlen(root);
    if (rl && root[rl - 1] == '/') rl--;
    if (rl && !strncmp(full, root, rl) &&
        (full[rl] == 0 || full[rl] == '/')) {
        const char *rel = full + rl;
        if (*rel == '/') rel++;
        if (!*rel) { if (cap > 1) { out[0] = '.'; out[1] = 0; } return out; }
        snprintf(out, cap, "%s", rel);
        return out;
    }
    snprintf(out, cap, "%s", full);
    return out;
}

/* 树表节点的右键菜单条目，在 cui_tree_table_menu_begin 作用域内调用；
   条目按完整路径动作，右键本身不会触发打开或展开。 */
static void ws_menu_items(cui_ctx *ui, app_state *a, const char *path, bool is_dir) {
    if (!is_dir) {
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_OPEN),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_FILE }))
            open_path(a, path);
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_RENAME),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_PENCIL }))
            ws_begin_rename(a, path);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_DELETE),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_TRASH_2, .danger = true }))
            ws_begin_delete(a, path);
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_COPY_PATH),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_COPY })) {
            cui_set_clipboard_text(ui, path);
            message_text(a, UI_WS_PATH_COPIED);
        }
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_COPY_PATH_REL),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_COPY })) {
            char rel[FC_PATH_CAP];
            ws_relative_path(a->session.workspace, path, rel, sizeof rel);
            cui_set_clipboard_text(ui, rel);
            message_text(a, UI_WS_PATH_COPIED);
        }
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_REVEAL),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_EXTERNAL_LINK })) {
            if (fc_ws_reveal(path, false) != FC_OK) message_text(a, UI_WS_ERR_REVEAL);
            else clear_message(a);
        }
    } else {
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_NEW_FILE),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_FILE }))
            ws_begin_create(a, path, false);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_NEW_FOLDER),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_FOLDER }))
            ws_begin_create(a, path, true);
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_RENAME),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_PENCIL }))
            ws_begin_rename(a, path);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_DELETE),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_TRASH_2, .danger = true }))
            ws_begin_delete(a, path);
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_COPY_PATH),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_COPY })) {
            cui_set_clipboard_text(ui, path);
            message_text(a, UI_WS_PATH_COPIED);
        }
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_COPY_PATH_REL),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_COPY })) {
            char rel[FC_PATH_CAP];
            ws_relative_path(a->session.workspace, path, rel, sizeof rel);
            cui_set_clipboard_text(ui, rel);
            message_text(a, UI_WS_PATH_COPIED);
        }
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_REVEAL),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_EXTERNAL_LINK })) {
            if (fc_ws_reveal(path, false) != FC_OK) message_text(a, UI_WS_ERR_REVEAL);
            else clear_message(a);
        }
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_REFRESH),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_REFRESH_CW }))
            refresh_workspace(a);
    }
}

/* 工作区根行右键菜单；根路径先快照，菜单项“关闭文件夹”可能清空 workspace。 */
static void workspace_root_menu(cui_ctx *ui, app_state *a) {
    char root[FC_PATH_CAP];
    snprintf(root, sizeof root, "%s", a->session.workspace);
    if (!root[0] || !cui_context_menu_begin(ui, "workspace-root-menu")) return;
    if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_NEW_FILE),
                         &(cui_menu_item_opts){ .icon = CUI_ICON_FILE }))
        ws_begin_create(a, root, false);
    if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_NEW_FOLDER),
                         &(cui_menu_item_opts){ .icon = CUI_ICON_FOLDER }))
        ws_begin_create(a, root, true);
    cui_menu_separator(ui);
    if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_REFRESH),
                         &(cui_menu_item_opts){ .icon = CUI_ICON_REFRESH_CW }))
        refresh_workspace(a);
    if (cui_menu_item_ex(ui, T(a, UI_WS_CTX_REVEAL_OPEN),
                         &(cui_menu_item_opts){ .icon = CUI_ICON_EXTERNAL_LINK })) {
        if (fc_ws_reveal(root, true) != FC_OK) message_text(a, UI_WS_ERR_REVEAL);
        else clear_message(a);
    }
    cui_menu_separator(ui);
    if (cui_menu_item_ex(ui, T(a, UI_CLOSE_FOLDER), NULL)) request_close_folder(a);
    cui_context_menu_end(ui);
}

enum { WS_OP_NEW_FILE, WS_OP_NEW_FOLDER, WS_OP_RENAME };

/* 新建/重命名共用名称对话框：固定标题与输入 id，名称非法时禁用主按钮并
   行内提示；创建/重命名失败的原因保存在 ws_name_error，直到名称被修改。 */
static void ws_draw_name_dialog(cui_ctx *ui, app_state *a, bool *open, int op) {
    ui_text_key title_key = op == WS_OP_NEW_FILE ? UI_WS_NEW_FILE_TITLE
                          : op == WS_OP_NEW_FOLDER ? UI_WS_NEW_FOLDER_TITLE
                                                   : UI_WS_RENAME_TITLE;
    const char *input_base = op == WS_OP_NEW_FILE ? "ws-new-file-name"
                           : op == WS_OP_NEW_FOLDER ? "ws-new-folder-name"
                                                    : "ws-rename-name";
    char input_id[64];
    snprintf(input_id, sizeof input_id, "%s:%u", input_base, a->dlg.ws_name_epoch);
    const char *action = op == WS_OP_RENAME ? T(a, UI_WS_RENAME_ACTION) : T(a, UI_CREATE);
    char hint[FC_PATH_CAP + 32];
    if (op == WS_OP_RENAME)
        fc_format(hint, sizeof hint, UI_WS_RENAME_HINT, base_name(a->dlg.ws_name_target));
    else
        fc_format(hint, sizeof hint, UI_WS_CREATE_HINT, a->dlg.ws_name_parent);
    fc_ws_name_status check = fc_ws_check_name(a->dlg.ws_name_input);
    ui_text_key err_key = UI_TEXT_COUNT;
    if (check != FC_WS_NAME_OK) {
        if (a->dlg.ws_name_input[0] || a->dlg.ws_name_error != UI_TEXT_COUNT)
            err_key = ws_name_status_key(check);
    } else if (a->dlg.ws_name_error != UI_TEXT_COUNT) {
        err_key = a->dlg.ws_name_error;
    }
    const char *err = err_key != UI_TEXT_COUNT ? T(a, err_key) : NULL;
    cui_dialog(ui, T(a, title_key), open, .width = 460) {
        int r = cui_input(ui, input_id, a->dlg.ws_name_input, sizeof a->dlg.ws_name_input,
                          .label = T(a, UI_WS_NAME_LABEL),
                          .placeholder = T(a, UI_WS_NAME_PLACEHOLDER),
                          .hint = err ? NULL : hint,
                          .error = err,
                          .autofocus = true, .width = CUI_FILL);
        if (r & CUI_CHANGED) a->dlg.ws_name_error = UI_TEXT_COUNT;
        fc_ws_name_status after = fc_ws_check_name(a->dlg.ws_name_input);
        bool submitted = (r & CUI_SUBMITTED) != 0;
        if (submitted && after != FC_WS_NAME_OK && after != FC_WS_NAME_EMPTY)
            a->dlg.ws_name_error = UI_TEXT_COUNT;
        else if (submitted && after == FC_WS_NAME_EMPTY)
            a->dlg.ws_name_error = UI_WS_ERR_NAME_EMPTY;
        bool valid = after == FC_WS_NAME_OK;
        cui_dialog_footer(ui) {
            if (cui_button(ui, T(a, UI_CANCEL))) *open = false;
            bool clicked = cui_button(ui, action, .variant = CUI_BUTTON_PRIMARY,
                                      .disabled = !valid);
            if ((clicked || submitted) && valid) {
                if (op == WS_OP_RENAME) ws_do_rename(a);
                else ws_do_create(a, op == WS_OP_NEW_FOLDER);
            }
        }
    }
}

/* 删除确认：写明目标名称、将关闭的标签页数与其中未保存修改数；取消无副作用。 */
static void ws_draw_delete_dialog(cui_ctx *ui, app_state *a) {
    const char *target = a->dlg.ws_delete_path;
    bool is_dir = target[0] && fc_ws_is_dir(target);
    char desc[FC_PATH_CAP + 160];
    fc_format(desc, sizeof desc,
              is_dir ? UI_WS_DELETE_DIR_DESC : UI_WS_DELETE_FILE_DESC,
              base_name(target));
    cui_dialog(ui, T(a, UI_WS_DELETE_TITLE), &a->dlg.open[FC_DIALOG_WS_DELETE],
               .description = desc, .width = 480) {
        int total = 0, dirty = 0;
        ws_tab_counts_under(a, target, &total, &dirty);
        if (total > 0) {
            char line[192];
            fc_format(line, sizeof line, UI_WS_DELETE_TABS, total);
            cui_text_ex(ui, line, &(cui_text_opts){ .size = 13.0f, .width = CUI_FILL });
        }
        if (dirty > 0) {
            char line[192];
            fc_format(line, sizeof line, UI_WS_DELETE_TABS_DIRTY, dirty);
            cui_text_ex(ui, line, &(cui_text_opts){
                .size = 13.0f, .color = CUI_COLOR_DANGER, .width = CUI_FILL });
        }
        if (a->dlg.ws_delete_error != UI_TEXT_COUNT) {
            cui_text_ex(ui, T(a, a->dlg.ws_delete_error), &(cui_text_opts){
                .size = 13.0f, .color = CUI_COLOR_DANGER, .width = CUI_FILL });
        }
        cui_dialog_footer(ui) {
            if (cui_button(ui, T(a, UI_CANCEL))) a->dlg.open[FC_DIALOG_WS_DELETE] = false;
            if (cui_button(ui, T(a, UI_WS_CTX_DELETE), .variant = CUI_BUTTON_DANGER))
                ws_do_delete(a);
        }
    }
}

static void ws_draw_dialogs(cui_ctx *ui, app_state *a) {
    about_dialog(ui, a);
    ws_draw_name_dialog(ui, a, &a->dlg.open[FC_DIALOG_WS_NAME_FILE], WS_OP_NEW_FILE);
    ws_draw_name_dialog(ui, a, &a->dlg.open[FC_DIALOG_WS_NAME_FOLDER], WS_OP_NEW_FOLDER);
    ws_draw_name_dialog(ui, a, &a->dlg.open[FC_DIALOG_WS_RENAME], WS_OP_RENAME);
    ws_draw_delete_dialog(ui, a);
}

static void switch_tab(app_state *a, int step) {
    if (!a->session.count) { message_text(a, UI_NO_FILE); return; }
    a->session.active = (a->session.active + step + a->session.count) % a->session.count;
    a->session.message[0] = 0;
    a->session.has_result_message = false;
    a->session.last_message_key = UI_TEXT_COUNT;
}

/* Dropdown indices inside 选项: the CMake choice is 0 = 自动, 1 = 探测到的
   CMake (when found), last = 手动输入. 判定读草稿（0083 S1），对话框外
   草稿未刷新时该索引无消费方，无副作用。 */
static void sync_dialog_choices(app_state *a) {
    if (a->dlg.draft.cmake_path[0]) {
        if (a->session.toolchains.cmake[0] &&
            !strcmp(a->dlg.draft.cmake_path, a->session.toolchains.cmake))
            a->dlg.dialog_cmake_choice = 1;
        else a->dlg.dialog_cmake_choice = a->session.toolchains.cmake[0] ? 2 : 1;
    } else a->dlg.dialog_cmake_choice = 0;
}

/* Detection roots, highest priority first: the user-pinned compiler folder,
   the bundled compilers/ convention, then legacy search dirs (settings v5,
   no longer editable here but still honoured). 只刷新运行时探测表。 */
static void toolchain_scan_with(app_state *a, const char *pinned) {
    char bundled[FC_PATH_CAP];
    fc_scan_root roots[FC_TOOLCHAIN_DIRS_MAX + 2];
    int count = 0;
    if (pinned && pinned[0])
        roots[count++] = (fc_scan_root){ (char *)pinned, FC_KIT_PINNED };
    if (fc_toolchain_bundled_root(bundled, sizeof bundled))
        roots[count++] = (fc_scan_root){ bundled, FC_KIT_BUNDLED };
    for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX && a->prefs.preferences.toolchain_dirs[i][0]; i++)
        roots[count++] = (fc_scan_root){ a->prefs.preferences.toolchain_dirs[i], FC_KIT_PINNED };
    fc_toolchain_scan(&a->session.toolchains, roots, count);
}

/* v14→v15 无损迁移：散字段 cc（及非空 cxx）同时命中某 kit 才转写为
   选中该 kit；否则保持手动伪 kit 语义，行为与迁移前一致。 */
static void kit_migrate(ui_settings *s, const fc_toolchains *t) {
    if (!s->kit_id[0] && s->cc_path[0]) {
        const fc_kit *m = fc_kit_find_by_cc(t->kits, t->count, s->cc_path);
        if (m && (!s->cxx_path[0] || (m->cxx[0] && !strcmp(m->cxx, s->cxx_path))))
            snprintf(s->kit_id, sizeof s->kit_id, "%s", m->id);
    }
}

static void rescan_toolchains(app_state *a) {
    toolchain_scan_with(a, a->prefs.preferences.compiler_root);
    kit_migrate(&a->prefs.preferences, &a->session.toolchains);
    sync_dialog_choices(a);
}

/* 0083 S5：读安装目录 edition.json 并核对捆绑 kit 的 gdb 零 Python 哨兵。
   轻量版无清单＝清零缓存，工具链页渲染与基线逐路径一致。只读，不落盘。
   edition_matched＝清单中命中的 kit 条目下标（-1＝探测表里没有对应 kit）。 */
static void options_probe_edition(app_state *a) {
    char install[FC_PATH_CAP];
    memset(&a->dlg.edition, 0, sizeof a->dlg.edition);
    a->dlg.edition_matched = -1;
    a->dlg.edition_gdb_py = -1;
    if (!fc_install_dir(install, sizeof install)) return;
    if (!fc_edition_probe(install, &a->dlg.edition)) return;
    for (int i = 0; i < a->session.toolchains.count; i++) {
        const fc_kit *s = &a->session.toolchains.kits[i];
        if (s->origin != FC_KIT_BUNDLED) continue;
        const fc_edition_kit *m = fc_edition_match(&a->dlg.edition, s->root);
        if (!m) continue;
        a->dlg.edition_matched = (int)(m - a->dlg.edition.kits);
        if (s->gdb[0]) a->dlg.edition_gdb_py = fc_pe_libpython_imports(s->gdb);
        break;
    }
}

static void options_goto(app_state *a, int page);   /* 定义在选项对话框块前，菜单入口先用 */
static void open_options(app_state *a) {
    /* First open on a machine where the startup scan never ran still needs
       page contents; a 重新检测 is one click away. */
    if (!a->session.toolchains.count && !a->session.toolchains.cmake[0]) rescan_toolchains(a);
    options_probe_edition(a);
    /* 0083 S1：整表快照进草稿。recent/dev 字段对话框不可编辑且模态期间无并发
       写点，随整表拷贝回写亦无损。 */
    a->dlg.draft = a->prefs.preferences;
    /* 0105 S1：导航复位到外观，历史与编辑器分组展开态重建。 */
    a->dlg.options_page = 0;
    a->dlg.opt_hist[0] = 0;
    a->dlg.opt_hist_n = 1;
    a->dlg.opt_hist_pos = 0;
    a->dlg.opt_search[0] = 0;      /* 0105 S3：搜索态不跨会话保留 */
    a->dlg.draft_preview_rescan = false;
    a->dlg.options_pending_close = false;
    a->dlg.agent_switch_pending = 0;
    a->dlg.dialog_advanced = false;
    a->dlg.dialog_edit_index = -1;
    a->dlg.dialog_model_err[0] = 0;
    a->dlg.model_check_failed = false;
    sync_dialog_choices(a);
    a->dlg.open[FC_DIALOG_OPTIONS] = true;
}

static app_state state;
static cui_app *app;

static void toggle_project_panel(app_state *a);
static void toggle_git_panel(app_state *a);
static void toggle_git_log(app_state *a);
static void toggle_agent_panel(app_state *a);

/* 0103 第三批 → 0111 重构：解析当前可执行产物与工作目录后交给 debug_ui
   worker 并切到调试面板；产物缺失时给出可操作的提示。gdb/会话检查由
   调用方完成。返回 1＝会话已启动。 */
static int debug_launch_product(app_state *a) {
    const fc_kit *kit = active_kit(a);
    char exe[FC_PATH_CAP] = "", cwd[FC_PATH_CAP] = "";
    if (a->session.project_mode) {
        const char *name = base_name(a->session.workspace);
        if (fc_project_binary(a->session.workspace, name, exe, sizeof exe) != FC_OK ||
            !fc_project_binary_exists(a->session.workspace, name)) {
            message_text(a, UI_DEBUG_NEED_BUILD);
            return 0;
        }
        snprintf(cwd, sizeof cwd, "%s", a->session.workspace);
    } else {
        editor_tab *tab = current(a);
        if (!tab || !tab->doc.has_path || !tab->execution.build_dir[0]) {
            message_text(a, UI_DEBUG_NEED_BUILD);
            return 0;
        }
        snprintf(exe, sizeof exe, "%s%c%s", tab->execution.build_dir, fc_path_sep(),
#ifdef _WIN32
                 "program.exe"
#else
                 "program"
#endif
        );
        job_doc_dir(tab->doc.path, cwd, sizeof cwd);
    }
    fc_result r = fc_dbgui_start(kit->gdb, exe, cwd, a->session.workspace);
    if (r == FC_OK) show_bottom(a, 2);
    else message_text(a, r == FC_CONFLICT ? UI_DEBUG_BUSY : UI_DEBUG_STATE_FAILED);
    return r == FC_OK;
}

/* 0111（0005 §10.4）三态联动：① 调试档血统的产物在场 → 直接起会话；
   ② 单文件尚无产物 → 产物落 IDE 私有临时目录，直接以调试档重建并续启，
   不打扰；③ 有产物但不是调试档、或项目模式缺产物（重建会改写用户可见
   的 build/CMakeCache.txt）→ 先经确认弹窗（§十二 P2 预留）。 */
static void debug_start_action(app_state *a) {
    if (fc_dbgui_alive()) { message_text(a, UI_DEBUG_BUSY); return; }
    const fc_kit *kit = active_kit(a);
    if (!kit || !kit->gdb[0]) { message_text(a, UI_DEBUG_NO_GDB); return; }
    if (a->session.project_mode) {
        const char *name = base_name(a->session.workspace);
        if (fc_project_binary_exists(a->session.workspace, name) &&
            a->session.project_exec.debug) {
            debug_launch_product(a);
            return;
        }
        a->dlg.debug_rebuild_project = 1;
        a->dlg.open[FC_DIALOG_DEBUG_REBUILD] = true;
        return;
    }
    editor_tab *tab = current(a);
    if (!tab || !tab->doc.has_path) { message_text(a, UI_DEBUG_NEED_BUILD); return; }
    char exe[FC_PATH_CAP];
    int have = 0;
    if (tab->execution.build_dir[0]) {
        snprintf(exe, sizeof exe, "%s%c%s", tab->execution.build_dir, fc_path_sep(),
#ifdef _WIN32
                 "program.exe"
#else
                 "program"
#endif
        );
        FILE *probe = fopen(exe, "rb");   /* 临时目录可能已被系统清理 */
        if (probe) { fclose(probe); have = 1; }
    }
    if (have && tab->execution.debug) {
        debug_launch_product(a);
        return;
    }
    if (!have) {
        if (job_busy(a)) return;
        if (!job_start(a, tab, 0, 0, 1)) return;
        show_bottom(a, 0); /* 构建过程可见；会话就绪后切到调试标签 */
        return;
    }
    a->dlg.debug_rebuild_project = 0;
    a->dlg.open[FC_DIALOG_DEBUG_REBUILD] = true;
}

/* 0123：内嵌终端标签开关。开时若无会话则起一个（项目模式取工作区目录，
   单文件模式取当前文件目录，都没有则继承 IDE 当前目录）；关时收掉会话，
   不留游离 shell。worker 线程与网格快照细节全部封装在 terminal.c。 */
static void toggle_terminal(app_state *a) {
    if (a->ui.bottom_visible && a->ui.bottom_tab == 3) {
        a->ui.bottom_visible = false;
        fc_term_stop();
        return;
    }
    if (!fc_term_alive()) {
        char cwd[FC_PATH_CAP];
        cwd[0] = 0;
        if (a->session.workspace[0])
            snprintf(cwd, sizeof cwd, "%s", a->session.workspace);
        else {
            editor_tab *t = current(a);
            if (t && t->doc.path[0]) {
                snprintf(cwd, sizeof cwd, "%s", t->doc.path);
                char *sep = strrchr(cwd, '/');
#ifdef _WIN32
                char *sep2 = strrchr(cwd, '\\');
                if (sep2 && (!sep || sep2 > sep)) sep = sep2;
#endif
                if (sep && sep != cwd) *sep = 0; else cwd[0] = 0;
            }
        }
        if (fc_term_start(cwd[0] ? cwd : NULL, 80, 12) != FC_OK) {
            message_text(a, UI_TERM_START_FAIL);
            return;
        }
    }
    show_bottom(a, 3);
}

static void perform_action(app_state *a, cui_ctx *ui, fc_action action) {    switch (action) {
    case FC_ACTION_NEW_C: open_new_page(a, 0); break;
    case FC_ACTION_NEW_CPP: open_new_page(a, 1); break;
    case FC_ACTION_OPEN_FILE: open_file(a); break;
    case FC_ACTION_OPEN_FOLDER: open_folder(a); break;
    case FC_ACTION_SAVE:
        if (current(a)) save_file(a);
        else message_text(a, UI_NO_FILE);
        break;
    case FC_ACTION_SAVE_ALL:
        if (save_all(a)) message_text(a, UI_ALL_SAVED);
        break;
    case FC_ACTION_RELOAD: request_reload(a); break;
    case FC_ACTION_CLOSE_TAB: request_close(a, a->session.active); break;
    case FC_ACTION_CLOSE_ALL: request_close_all(a); break;
    case FC_ACTION_CLOSE_FOLDER: request_close_folder(a); break;
    case FC_ACTION_COMPILE: compile_action(a); break;
    case FC_ACTION_BUILD_RUN: build_run_action(a); break;
    case FC_ACTION_TOGGLE_OUTPUT: a->ui.bottom_visible = !a->ui.bottom_visible; break;
    case FC_ACTION_ZOOM_IN: set_text_zoom(a, ui, a->ui.text_zoom_step + 1); break;
    case FC_ACTION_ZOOM_OUT: set_text_zoom(a, ui, a->ui.text_zoom_step - 1); break;
    case FC_ACTION_ZOOM_RESET: set_text_zoom(a, ui, 0); break;
    case FC_ACTION_TAB_NEXT: switch_tab(a, 1); break;
    case FC_ACTION_TAB_PREV: switch_tab(a, -1); break;
    case FC_ACTION_TOGGLE_PROJECT_PANEL: toggle_project_panel(a); break;
    case FC_ACTION_TOGGLE_SOFT_WRAP: a->ui.wrap_view = wrap_active(a) ? 0 : 1; break;
    case FC_ACTION_TOGGLE_MD_PREVIEW: {
        editor_tab *tab = current(a);
        if (tab && tab->doc.language == FC_MD) set_md_preview(a, tab, !tab->md_preview);
    } break;
    case FC_ACTION_OPTIONS: open_options(a); break;
    case FC_ACTION_ABOUT:
        a->dlg.open[FC_DIALOG_ABOUT] = true;
        a->dlg.about_clicks = 0;
        break;
    case FC_ACTION_EXIT:
        if (dirty_tabs(a)) a->session.confirm_exit = true;
        else cui_app_quit(app);
        break;
    case FC_ACTION_GIT_PANEL: toggle_git_panel(a); break;
    case FC_ACTION_GIT_LOG: toggle_git_log(a); break;
    case FC_ACTION_GIT_INIT: a->dlg.open[FC_DIALOG_GIT_INIT] = true; break;
    case FC_ACTION_GIT_STAGE_ALL: git_stage_all(a); break;
    case FC_ACTION_GIT_PUSH: git_push(a); break;
    case FC_ACTION_GIT_PULL: git_pull(a); break;
    case FC_ACTION_DEBUG_START: debug_start_action(a); break;
    case FC_ACTION_DEBUG_CONTINUE:
        if (fc_dbgui_continue() == FC_INVALID) message_text(a, UI_DEBUG_NOT_STARTED);
        break;
    case FC_ACTION_DEBUG_STEP_OVER:
        if (fc_dbgui_step_over() == FC_INVALID) message_text(a, UI_DEBUG_NOT_STARTED);
        break;
    case FC_ACTION_DEBUG_STEP_INTO:
        if (fc_dbgui_step_into() == FC_INVALID) message_text(a, UI_DEBUG_NOT_STARTED);
        break;
    case FC_ACTION_DEBUG_STOP: fc_dbgui_stop(); break;
    /* 0083 S3：编辑菜单命令只挂起，由 draw_editor 在编辑器作用域内回投，
       与右键菜单共用同一执行路径；无标签页时不动作。 */
    case FC_ACTION_EDIT_UNDO: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_UNDO; break;
    case FC_ACTION_EDIT_REDO: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_REDO; break;
    case FC_ACTION_EDIT_CUT: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_CUT; break;
    case FC_ACTION_EDIT_COPY: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_COPY; break;
    case FC_ACTION_EDIT_PASTE: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_PASTE; break;
    case FC_ACTION_EDIT_PASTE_PLAIN: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_PASTE_PLAIN; break;
    case FC_ACTION_EDIT_SELECT_ALL: if (current(a)) a->ui.edit_cmd = CUI_EDITOR_SELECT_ALL; break;
    case FC_ACTION_EDIT_FIND: if (current(a)) a->ui.edit_find = true; break;
    case FC_ACTION_TOGGLE_AGENT: toggle_agent_panel(a); break;
    case FC_ACTION_TERM: toggle_terminal(a); break;
    /* 0125：rail 下半区按页签切换底部工具窗。 */
    case FC_ACTION_BOTTOM_BUILD: toggle_bottom_tab(a, 0); break;
    case FC_ACTION_BOTTOM_RUN: toggle_bottom_tab(a, 1); break;
    case FC_ACTION_BOTTOM_DEBUG: toggle_bottom_tab(a, 2); break;
    /* 0127：帮助菜单 dev 段自 draw_menubar 内联实现平移，行为不变。 */
    case FC_ACTION_LOG_ERROR: case FC_ACTION_LOG_WARN:
    case FC_ACTION_LOG_INFO: case FC_ACTION_LOG_DEBUG:
        a->prefs.preferences.log_level = action - FC_ACTION_LOG_ERROR;
        persist_preferences(a);
        log_apply(a);
        break;
    case FC_ACTION_OPEN_LOG: fc_log_open_folder(); break;
    case FC_ACTION_DEV_DISABLE:
        a->prefs.preferences.dev_mode = 0;
        persist_preferences(a);
        log_apply(a);
        message_text(a, UI_DEV_OFF);
        native_menubar_rebuild();   /* 0129：dev 段条目即时从系统菜单栏撤下 */
        break;
    case FC_ACTION_NONE: break;
    }
}

static void draw_empty_editor(cui_ctx *ui, const app_state *a) {
    (void)a;
    cui_column(ui, .id = "empty-editor", .width = CUI_FILL, .height = CUI_FILL,
               .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
        cui_secondary(ui, T(a, UI_EMPTY_EDITOR));
    }
}

/* 0077：编辑区右键菜单。CUI 补丁在右键命中正文时把 last_id 锚到行节点并
   已把光标挪到点击处；cui_context_menu_begin 只在锚点吻合的那一帧开弹窗，
   之后每帧都要照常调用维持绘制。弹窗会再压一层自身 id 作用域，编辑器状态
   却在当前作用域，故 can_undo/can_redo 先读、命令延到菜单关闭后回投，
   下一帧走与键盘快捷键完全相同的路径。须与 cui_code_editor 同处一个作用域。 */
static void editor_context_menu(cui_ctx *ui, app_state *a,
                                const cui_code_editor_result *edit) {
    bool can_undo = cui_code_editor_can_undo(ui, "source");
    bool can_redo = cui_code_editor_can_redo(ui, "source");
    cui_editor_cmd cmd = 0;
    bool find_req = false, wrap_toggle = false, bkpt_req = false;
    editor_tab *bkpt_tab = current(a);
    const char *prim = CUI_MOD_PRIMARY == CUI_MOD_SUPER ? "Cmd" : "Ctrl";
    char hint[16];
    if (cui_context_menu_begin(ui, "editor-ctx")) {
        snprintf(hint, sizeof hint, "%s Z", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_UNDO), &(cui_menu_item_opts){
                .icon = CUI_ICON_UNDO_2, .shortcut = hint, .disabled = !can_undo }))
            cmd = CUI_EDITOR_UNDO;
        snprintf(hint, sizeof hint, "%s ⇧Z", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_REDO), &(cui_menu_item_opts){
                .icon = CUI_ICON_REDO_2, .shortcut = hint, .disabled = !can_redo }))
            cmd = CUI_EDITOR_REDO;
        cui_menu_separator(ui);
        snprintf(hint, sizeof hint, "%s X", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_CUT), &(cui_menu_item_opts){
                .icon = CUI_ICON_SCISSORS, .shortcut = hint }))
            cmd = CUI_EDITOR_CUT;
        snprintf(hint, sizeof hint, "%s C", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_COPY), &(cui_menu_item_opts){
                .icon = CUI_ICON_COPY, .shortcut = hint }))
            cmd = CUI_EDITOR_COPY;
        snprintf(hint, sizeof hint, "%s V", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_PASTE), &(cui_menu_item_opts){
                .icon = CUI_ICON_CLIPBOARD, .shortcut = hint }))
            cmd = CUI_EDITOR_PASTE;
        snprintf(hint, sizeof hint, "%s Shift V", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_PASTE_PLAIN), &(cui_menu_item_opts){
                .icon = CUI_ICON_CLIPBOARD, .shortcut = hint }))
            cmd = CUI_EDITOR_PASTE_PLAIN;
        snprintf(hint, sizeof hint, "%s A", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_SELECT_ALL), &(cui_menu_item_opts){
                .icon = CUI_ICON_CHECK, .shortcut = hint, .disabled = edit->length == 0 }))
            cmd = CUI_EDITOR_SELECT_ALL;
        cui_menu_separator(ui);
        snprintf(hint, sizeof hint, "%s F", prim);
        if (cui_menu_item_ex(ui, T(a, UI_CTX_FIND), &(cui_menu_item_opts){
                .icon = CUI_ICON_SEARCH, .shortcut = hint }))
            find_req = true;
        if (cui_menu_item_ex(ui, T(a, UI_SOFT_WRAP_LABEL),
                             &(cui_menu_item_opts){ .checked = wrap_active(a) != 0 }))
            wrap_toggle = true;
        cui_menu_separator(ui);
        if (cui_menu_item_ex(ui, T(a, UI_DEBUG_BREAKPOINT),
                             &(cui_menu_item_opts){ .icon = CUI_ICON_BUG,
                                     .disabled = !bkpt_tab || !bkpt_tab->doc.has_path }))
            bkpt_req = true;
        cui_context_menu_end(ui);
    }
    if (cmd) cui_code_editor_exec(ui, "source", cmd);
    if (find_req) cui_code_editor_find(ui, "source", "");
    if (wrap_toggle) a->ui.wrap_view = wrap_active(a) ? 0 : 1;
    if (bkpt_req && bkpt_tab && bkpt_tab->doc.has_path)
        fc_dbgui_toggle_breakpoint(a->session.workspace, bkpt_tab->doc.path, edit->line);
}

/* The editor pane shared by the plain editor and the Markdown split. */
static void draw_editor(cui_ctx *ui, app_state *a, editor_tab *tab) {
    cui_push_id_int(ui, (int)tab->id);
    /* 0092：当前文档的诊断行作为行号槽标记喂给编辑器。 */
    cui_diag_mark diags[FC_DIAG_MARK_CAP];
    int ndiag = collect_diag_marks(a->session.project_mode ? a->session.project_exec.output
                                                   : tab->execution.build_output,
                                   a->session.workspace, tab->doc.path, diags, FC_DIAG_MARK_CAP);
    /* 0103 第三批：线号槽断点标记（预置表与会话表合并，见 debug_ui）。 */
    int bkl[FC_DBG_MAX_BKPTS];
    int nbk = tab->doc.has_path
        ? fc_dbgui_bkpt_lines(a->session.workspace, tab->doc.path, bkl, FC_DBG_MAX_BKPTS) : 0;
    cui_code_editor_result edit = cui_code_editor(ui, "source",
        tab->doc.text, sizeof tab->doc.text,
        .lang = fc_editor_lang(tab->doc.language), .height = -1,
        .size = (float)a->prefs.preferences.font_size,
        .tab_size = a->prefs.preferences.tab_size,
        .use_tabs = a->prefs.preferences.use_tabs != 0,
        .wrap = wrap_active(a) != 0,
        .auto_close = a->prefs.preferences.auto_close_brackets != 0,
        .diags = ndiag ? diags : NULL, .diag_count = ndiag,
        .bkpts = nbk ? bkl : NULL, .bkpt_count = nbk,
        .square_corners = true, .join_tabs = true);
    /* 线号槽点击＝切换该断点（红点增删即刻反映在下帧标记里）。0115 切②：
       登记携带当前工作区归属。 */
    if (edit.gutter_click && tab->doc.has_path)
        fc_dbgui_toggle_breakpoint(a->session.workspace, tab->doc.path, edit.gutter_line);
    /* 5.3：诊断行点击后的待跳转在本编辑器 id 作用域内消费一次。 */
    if (a->ui.jump_tab_id && a->ui.jump_tab_id == (int)tab->id) {
        cui_code_editor_goto(ui, "source", a->ui.jump_line, a->ui.jump_col);
        a->ui.jump_tab_id = 0;
    }
    editor_context_menu(ui, a, &edit);
    /* 0083 S3：编辑菜单的可用性快照与延后命令回投（与右键菜单同作用域）。 */
    a->ui.editor_can_undo = cui_code_editor_can_undo(ui, "source");
    a->ui.editor_can_redo = cui_code_editor_can_redo(ui, "source");
    if (a->ui.edit_cmd) { cui_code_editor_exec(ui, "source", a->ui.edit_cmd); a->ui.edit_cmd = 0; }
    if (a->ui.edit_find) { cui_code_editor_find(ui, "source", ""); a->ui.edit_find = false; }
    if (edit.changed) tab->doc.dirty = 1;
    if (edit.refused) message_text(a, UI_EDITOR_LIMIT);
    a->ui.editor_line = edit.line;
    a->ui.editor_column = edit.column;
    cui_pop_id(ui);
}

/* Preview links: hand http(s)/mailto/file URLs to the OS handler through an
   argv call (no shell string building); other schemes only reach the bar. */
static bool url_openable(const char *url) {
    return !strncmp(url, "http://", 7) || !strncmp(url, "https://", 8) ||
           !strncmp(url, "mailto:", 7) || !strncmp(url, "file://", 7);
}

static void open_url(app_state *a, const char *url) {
    if (!url_openable(url)) {
        a->session.last_message_key = UI_TEXT_COUNT;
        a->session.has_result_message = false;
        fc_format(a->session.message, sizeof a->session.message, UI_OPEN_URL_REJECT, url);
        return;
    }
    char out[512];
    int exit_code = 0, missing = 0;
#ifdef _WIN32
    char *args[] = { "cmd", "/c", "start", "", (char *)url, NULL };
    fc_result r = fc_process_run("cmd", args, NULL, NULL, out, sizeof out, 5000,
                                &exit_code, &missing);
#else
    const char *prog =
#ifdef __APPLE__
        "open";
#else
        "xdg-open";
#endif
    char *args[] = { (char *)prog, (char *)url, NULL };
    fc_result r = fc_process_run(prog, args, NULL, NULL, out, sizeof out, 5000,
                                 &exit_code, &missing);
#endif
    if (r != FC_OK || missing) message_text(a, UI_RESULT_IO);
}

/* Markdown preview pane: re-parses the live buffer every frame (CUI frame
   arena), reports link activations and task-box toggles back into the doc. */
static void draw_md_preview(cui_ctx *ui, app_state *a, editor_tab *tab) {
    cui_column(ui, .pad = 8, .gap = 6, .width = CUI_FILL, .height = CUI_FILL) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
            cui_text(ui, T(a, UI_MD_PREVIEW), .size = 13);
            cui_spacer(ui);
            if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(a, UI_MD_PREVIEW)))
                tab->md_preview = false;
        }
        cui_scroll(ui, .id = "md-preview-scroll", .width = CUI_FILL, .height = CUI_FILL) {
            cui_markdown_result r = cui_markdown(ui, "md-preview", tab->doc.text,
                .size = (float)a->prefs.preferences.font_size);
            if (r.link) open_url(a, r.link);
            if (r.task_offset >= 0 && cui_markdown_apply_task(tab->doc.text, &r))
                tab->doc.dirty = 1;
        }
    }
}

static void toggle_project_panel(app_state *a) {
    a->ui.project_panel_visible = !a->ui.project_panel_visible;
    if (a->ui.project_panel_visible) a->ui.git_panel_visible = false;
}

static void toggle_agent_panel(app_state *a) {
    a->ui.agent_panel_visible = !a->ui.agent_panel_visible;
    if (a->ui.agent_panel_visible) a->agent.agent_sess_scanned = 0;
}

/* Enabling the preview seeds the split ratio once; afterwards the user's
   drag position is kept for the session. */
static void set_md_preview(app_state *a, editor_tab *tab, bool on) {
    tab->md_preview = on;
    if (on && (a->ui.md_ratio < 0.05f || a->ui.md_ratio > 0.95f)) a->ui.md_ratio = 0.5f;
}

/* IDEA-style left tool window slot: the Git commit panel replaces the project
   panel while open, and restores it when closed. The commit log lives in the
   shared bottom tool window instead. */
static void toggle_git_panel(app_state *a) {
    if (!a->git.git_state.is_repo) return;
    if (a->ui.git_panel_visible) {
        a->ui.git_panel_visible = false;
        a->ui.project_panel_visible = true;
    } else {
        a->ui.git_panel_visible = true;
        a->ui.project_panel_visible = false;
    }
}

/* 底部工具窗口的提交记录标签开关：已在该标签时收起整个窗口。 */
static void toggle_git_log(app_state *a) {
    if (!a->git.git_state.is_repo) return;
    if (a->ui.bottom_visible && a->ui.bottom_tab == 4) a->ui.bottom_visible = false;
    else show_bottom(a, 4);
}

/* 0125（布局第 1 条）：rail 按钮表化＋上下分区语义收编。
   上半区＝切换紧挨窄条的左侧工具窗（项目面板、提交变更面板），
   下半区＝切换状态栏上方的底部工具窗（构建/运行/调试/终端/提交记录），
   Agent 钮属右侧工具窗，固定 rail 最末。图标钮 id 由 icon+tooltip 派生
   （cui_icon_button_ex），同帧提示键须两两不同，故全部复用既有文案键。 */
typedef struct {
    int group;             /* 0=上半区（左侧面板）1=下半区（底部面板） */
    const char *icon;
    fc_action action;
    ui_text_key tip;       /* 未选中提示 */
    ui_text_key tip_on;    /* 选中提示；UI_TEXT_COUNT 表示静态文案 */
    bool sep_before;       /* 该钮前加分隔线 */
    bool need_repo;        /* 仅仓库工作区可见 */
} fc_rail_button;

static const fc_rail_button rail_buttons[] = {
    { 0, CUI_ICON_FOLDER_OPEN, FC_ACTION_TOGGLE_PROJECT_PANEL,
      UI_SHOW_PROJECT_PANEL, UI_HIDE_PROJECT_PANEL, false, false },
    { 0, CUI_ICON_GIT_BRANCH, FC_ACTION_GIT_PANEL,
      UI_GIT_PANEL, UI_TEXT_COUNT, true, true },
    { 1, CUI_ICON_PACKAGE, FC_ACTION_BOTTOM_BUILD,
      UI_BUILD_TAB, UI_TEXT_COUNT, false, false },
    { 1, CUI_ICON_PLAY, FC_ACTION_BOTTOM_RUN,
      UI_RUN_TAB, UI_TEXT_COUNT, false, false },
    { 1, CUI_ICON_BUG, FC_ACTION_BOTTOM_DEBUG,
      UI_DEBUG_TAB, UI_TEXT_COUNT, false, false },
    { 1, CUI_ICON_TERMINAL, FC_ACTION_TERM,
      UI_TERM_TAB, UI_TEXT_COUNT, false, false },
    { 1, CUI_ICON_HISTORY, FC_ACTION_GIT_LOG,
      UI_GIT_LOG_PANEL, UI_TEXT_COUNT, false, true },
    { 1, CUI_ICON_SPARKLES, FC_ACTION_TOGGLE_AGENT,
      UI_AGENT_PANEL, UI_AGENT_CLOSE, false, false }
};

/* 下半区钮的选中态＝底部窗口可见且正停在该页签；返回 -1 表示非底部钮。 */
static int rail_bottom_tab(fc_action action) {
    switch (action) {
    case FC_ACTION_BOTTOM_BUILD: return 0;
    case FC_ACTION_BOTTOM_RUN: return 1;
    case FC_ACTION_BOTTOM_DEBUG: return 2;
    case FC_ACTION_TERM: return 3;
    case FC_ACTION_GIT_LOG: return 4;
    default: return -1;
    }
}

static bool rail_selected(const app_state *a, const fc_rail_button *b) {
    switch (b->action) {
    case FC_ACTION_TOGGLE_PROJECT_PANEL: return a->ui.project_panel_visible;
    case FC_ACTION_GIT_PANEL: return a->ui.git_panel_visible;
    case FC_ACTION_TOGGLE_AGENT: return a->ui.agent_panel_visible;
    default: {
        int tab = rail_bottom_tab(b->action);
        return tab >= 0 && a->ui.bottom_visible && a->ui.bottom_tab == tab;
    }
    }
}

/* The narrow tool stripe: top group toggles left tool windows, bottom group
   toggles the bottom tool window tabs, Agent pinned last. */
static void draw_project_entry(cui_ctx *ui, app_state *a) {
    cui_column(ui, .id = "project-entry", .width = CUI_PX(48), .height = CUI_FILL,
               .pad_x = 5, .pad_y = 8, .bg = CUI_COLOR_SURFACE_MUTED) {
        /* 0083 S3：rail 钮全部收编进 perform_action 单路径。 */
        for (int group = 0; group < 2; group++) {
            if (group == 1) cui_spacer(ui); /* 下半区整体沉底 */
            for (size_t i = 0; i < sizeof rail_buttons / sizeof rail_buttons[0]; i++) {
                const fc_rail_button *b = &rail_buttons[i];
                if (b->group != group) continue;
                if (b->need_repo && !a->git.git_state.is_repo) continue;
                if (b->sep_before) cui_separator(ui);
                bool sel = rail_selected(a, b);
                ui_text_key tip = sel && b->tip_on != UI_TEXT_COUNT ? b->tip_on : b->tip;
                if (cui_icon_button(ui, b->icon, .tooltip = T(a, tip), .selected = sel))
                    perform_action(a, ui, b->action);
            }
        }
    }
}

static void remove_recent_folder(app_state *a, int index);

/* Context handed to the model each turn: who we are, the workspace, the
   active file and the last build/run outcome. */
static void agent_system_prompt(app_state *a, char *out, size_t cap) {
    const char *file = "";
    editor_tab *tab = current(a);
    if (tab && tab->doc.has_path) file = tab->doc.path;
    snprintf(out, cap,
             "You are Fangcun, an AI pair programmer inside a local C/C++ IDE on Windows. "
             "The workspace folder is: %s\n"
             "The user's active editor file is: %s\n"
             "Last build/run result: %s\n"
             "Prefer small, reviewable changes. Use tools to inspect files, build, or patch.",
             a->session.workspace[0] ? a->session.workspace : "(none)", file,
             a->session.has_result_message ? a->session.message : "(none yet)");
}

/* Agent 补丁写盘后同步该路径已打开的标签（6.1）：干净标签直接重载，
   脏标签保留用户改动并提示——保存时会走“重新载入／保留我的版本”裁决。 */
static void agent_sync_tab(app_state *a, const char *path) {
    for (int i = 0; i < a->session.count; i++) {
        editor_tab *t = a->session.tabs[i];
        if (!t->doc.has_path || strcmp(t->doc.path, path)) continue;
        if (!t->doc.dirty) reload_tab(a, t);
        else {
            a->session.has_result_message = false;
            a->session.last_message_key = UI_AGENT_PATCHED_DIRTY;
            fc_format(a->session.message, sizeof a->session.message, UI_AGENT_PATCHED_DIRTY, path);
        }
        return;
    }
}

/* 0116（批次 C2）：整文件先写 <path>.fctmp 再替换目标；写或替换失败时
   原文件字节不动。POSIX rename 原子替换已有文件；Windows 的 C rename
   不覆盖已存在目标，走 MoveFileExW(REPLACE_EXISTING)。 */
static int agent_write_atomic(const char *path, const char *data, size_t len) {
    char tmp[FC_PATH_CAP + 16];
    if (snprintf(tmp, sizeof tmp, "%s.fctmp", path) >= (int)sizeof tmp) return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { remove(tmp); return 0; }
#ifdef _WIN32
    wchar_t *wfrom = fc_wide(tmp), *wto = fc_wide(path);
    if (!wfrom || !wto) { free(wfrom); free(wto); remove(tmp); return 0; }
    int moved = MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    free(wfrom); free(wto);
    if (!moved) { remove(tmp); return 0; }
    return 1;
#else
    if (rename(tmp, path) != 0) { remove(tmp); return 0; }
    return 1;
#endif
}

/* Execute an approved tool call. Result text goes back to the model. */
static void agent_execute_tool(app_state *a, const char *name,
                               const char *args_json, char *out, size_t cap) {
    cJSON *args = cJSON_Parse(args_json);
    if (!args) {
        snprintf(out, cap, "error: tool arguments are not valid JSON");
        return;
    }
    if (!strcmp(name, "ide_read_file")) {
        const cJSON *path = cJSON_GetObjectItem(args, "path");
        char full[FC_PATH_CAP];
        if (!path || !cJSON_IsString(path) || !path->valuestring[0]) {
            snprintf(out, cap, "error: missing path");
        } else if (!join_workspace_path(full, sizeof full, a->session.workspace, path->valuestring)) {
            snprintf(out, cap, "error: path outside the workspace");
        } else {
            FILE *f = fopen(full, "rb");
            if (!f) snprintf(out, cap, "error: cannot open %s", full);
            else {
                size_t n = fread(out, 1, cap - 1, f);
                out[n] = 0;
                fclose(f);
                if (strlen(out) == cap - 1) snprintf(out, cap, "error: file too large");
            }
        }
    } else if (!strcmp(name, "ide_build_run")) {
        char err[256];
        if (build_run_dispatch(a, err, sizeof err))
            snprintf(out, cap, "build and run started; see the Build/Run output panel");
        else
            snprintf(out, cap, "%s", err);
    } else if (!strcmp(name, "ide_apply_patch")) {
        const cJSON *jp = cJSON_GetObjectItem(args, "path");
        const cJSON *jold = cJSON_GetObjectItem(args, "old");
        const cJSON *jnew = cJSON_GetObjectItem(args, "new");
        char full[FC_PATH_CAP];
        if (!jp || !cJSON_IsString(jp) || !jp->valuestring[0] ||
            !jold || !cJSON_IsString(jold) || !jnew || !cJSON_IsString(jnew)) {
            snprintf(out, cap, "error: patch needs path, old and new");
        } else if (!join_workspace_path(full, sizeof full, a->session.workspace, jp->valuestring)) {
            snprintf(out, cap, "error: path outside the workspace");
        } else {
            FILE *f = fopen(full, "rb");
            if (!f) {
                /* 文件不存在：old 为空即新建（0116 C2：同样走临时文件原子落盘） */
                if (jold->valuestring[0])
                    snprintf(out, cap, "error: %s does not exist; pass empty old to create it", full);
                else if (!agent_write_atomic(full, jnew->valuestring, strlen(jnew->valuestring)))
                    snprintf(out, cap, "error: cannot create %s", full);
                else {
                    agent_sync_tab(a, full);
                    snprintf(out, cap, "created %s", full);
                }
            } else if (!jold->valuestring[0]) {
                fclose(f);
                snprintf(out, cap, "error: file exists, old must not be empty");
            } else {
                fseek(f, 0, SEEK_END);
                long size = ftell(f);
                fseek(f, 0, SEEK_SET);
                char *buf = malloc(size + 1);
                if (!buf || fread(buf, 1, size, f) != (size_t)size) {
                    snprintf(out, cap, "error: cannot read %s", full);
                } else {
                    buf[size] = 0;
                    /* 0116（批次 C2）：全量替换＋原子落盘＋命中数回报。
                       两遍法：先数命中数，扩容后倒序替换（正序会使后面的
                       偏移失效）；扩容沿用旧防堆破坏修复的语义。 */
                    const char *olds = jold->valuestring, *news = jnew->valuestring;
                    size_t oldlen = strlen(olds), newlen = strlen(news);
                    size_t hits = 0;
                    for (const char *q = buf; (q = strstr(q, olds)) != NULL; q += oldlen)
                        hits++;
                    if (!hits) {
                        snprintf(out, cap, "error: old text not found in %s", full);
                    } else {
                        size_t grow = newlen > oldlen ? hits * (newlen - oldlen) : 0;
                        size_t need = size + grow + 1;
                        char *grown = need > (size_t)size + 1 ? realloc(buf, need) : buf;
                        if (!grown) {
                            snprintf(out, cap, "error: out of memory");
                        } else {
                            buf = grown;
                            size_t *off = malloc(hits * sizeof *off);
                            if (!off) {
                                snprintf(out, cap, "error: out of memory");
                            } else {
                                size_t k = 0;
                                for (const char *q = buf; (q = strstr(q, olds)) != NULL; q += oldlen)
                                    off[k++] = (size_t)(q - buf);
                                size_t newsize = size;
                                for (k = hits; k-- > 0; ) {
                                    size_t h = off[k];
                                    size_t tail = newsize - (h + oldlen);
                                    memmove(buf + h + newlen, buf + h + oldlen, tail + 1);
                                    memcpy(buf + h, news, newlen);
                                    newsize += newlen - oldlen;
                                }
                                free(off);
                                if (!agent_write_atomic(full, buf, newsize))
                                    snprintf(out, cap, "error: cannot write %s", full);
                                else {
                                    agent_sync_tab(a, full);
                                    snprintf(out, cap, "patched %s (%lu occurrence%s replaced)",
                                             full, (unsigned long)hits, hits == 1 ? "" : "s");
                                }
                            }
                        }
                    }
                    free(buf);
                }
                fclose(f);
            }
        }
    } else {
        snprintf(out, cap, "error: unknown tool %s", name);
    }
    cJSON_Delete(args);
}

/* 模型可用性后台校验通过后，把表单内容写回草稿列表。 */
static void model_form_commit(app_state *a, bool unverified) {
    int ctx_tokens = 200000;
    sscanf(a->dlg.dialog_model_ctx, "%d", &ctx_tokens);
    if (ctx_tokens < 0 || ctx_tokens > 100000000) ctx_tokens = 200000;
    int idx = a->dlg.dialog_edit_index == FC_MODEL_MAX ? a->dlg.draft.model_count
                                                   : a->dlg.dialog_edit_index;
    if (idx >= FC_MODEL_MAX) return;
    fc_model *nm = &a->dlg.draft.models[idx];
    memset(nm, 0, sizeof *nm);
    snprintf(nm->name, sizeof nm->name, "%s",
             a->dlg.dialog_model_name[0] ? a->dlg.dialog_model_name : a->dlg.dialog_model_id);
    nm->provider = (fc_agent_provider)a->dlg.dialog_model_provider;
    snprintf(nm->base_url, sizeof nm->base_url, "%s", a->dlg.dialog_model_url);
    snprintf(nm->api_key, sizeof nm->api_key, "%s", a->dlg.dialog_model_key);
    snprintf(nm->model, sizeof nm->model, "%s", a->dlg.dialog_model_id);
    nm->context_window = ctx_tokens;
    nm->unverified = unverified;
    if (idx == a->dlg.draft.model_count) a->dlg.draft.model_count++;
    if (a->dlg.draft.default_model < 0) a->dlg.draft.default_model = 0;
    a->dlg.dialog_edit_index = -1;
    a->dlg.dialog_model_err[0] = 0;
    a->dlg.model_check_failed = false;
}

/* The model the panel talks to: the picker selection, falling back to the
   configured default. NULL when no model exists. */
static const fc_model *active_model(app_state *a) {
    if (a->prefs.preferences.model_count <= 0) return NULL;
    int i = a->agent.agent_model_sel;
    if (i < 0 || i >= a->prefs.preferences.model_count) i = a->prefs.preferences.default_model;
    if (i < 0 || i >= a->prefs.preferences.model_count) return NULL;
    return &a->prefs.preferences.models[i];
}

/* Start the session on first use; returns NULL when no usable model. */
static fc_agent_session *agent_session(app_state *a) {
    if (a->agent.agent) return a->agent.agent;
    const fc_model *m = active_model(a);
    if (!m || !m->api_key[0]) return NULL;
    bool anthropic = m->provider == FC_AGENT_ANTHROPIC;
    const char *base = m->base_url;
    if (!base[0]) base = anthropic ? "https://api.anthropic.com" : "https://api.openai.com/v1";
    char system[4096];
    agent_system_prompt(a, system, sizeof system);
    a->agent.agent = fc_agent_start(anthropic ? "anthropic" : "openai", base,
                              m->api_key, m->model, system, m->context_window);
    if (a->agent.agent) fc_agent_set_mode(a->agent.agent, a->agent.agent_mode == 1);
    return a->agent.agent;
}

static void agent_clear_attachments(app_state *a);

static void agent_send_message(app_state *a) {
    if (a->agent.agent_busy) return;
    if (a->agent.agent_block_count >= FC_AGENT_BLOCK_MAX) return;
    fc_agent_session *s = agent_session(a);
    if (!s || (!a->agent.agent_input[0] && !a->agent.agent_attach_count)) return;
    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
    memset(b, 0, sizeof *b);
    b->kind = 0;
    snprintf(b->text, sizeof b->text, "%s", a->agent.agent_input);
    a->agent.agent_input[0] = 0;
    const char *paths[FC_AGENT_ATTACH_MAX];
    b->img_count = a->agent.agent_attach_count;
    for (int i = 0; i < b->img_count; i++) {
        snprintf(b->imgs[i], sizeof b->imgs[i], "%s", a->agent.agent_attach[i]);
        paths[i] = b->imgs[i];
    }
    agent_clear_attachments(a);
    a->agent.agent_busy = true;
    fc_agent_send_attach(s, b->text, paths, b->img_count);
}

/* ---------- 会话持久化（决策 0002 一期，仅 Adam 后端；自研后端为 stub） ----------
   当前对话与存储的关联靠 agent_sid：空＝尚未保存过，保存一次后原地更新。
   历史列表缓存在 agent_sess_ids/names（最近 16 条），保存/删除/新建后刷新。 */

#define FC_AGENT_SESS_CACHE 16

static int agent_sessions_refresh(app_state *a) {
    a->agent.agent_sess_scanned = 1;
    if (!a->agent.agent_store) a->agent.agent_store = fc_agent_store_open();
    a->agent.agent_sess_count = 0;
    if (!a->agent.agent_store) return 0;
    char **ids = NULL, **titles = NULL;
    int n = fc_agent_store_list(a->agent.agent_store, &ids, &titles);
    if (n < 0) return 0;
    int keep = n > FC_AGENT_SESS_CACHE ? FC_AGENT_SESS_CACHE : n;
    for (int i = 0; i < keep; i++) {
        snprintf(a->agent.agent_sess_ids[i], sizeof a->agent.agent_sess_ids[i], "%s", ids[i]);
        snprintf(a->agent.agent_sess_names[i], sizeof a->agent.agent_sess_names[i], "%s", titles[i]);
    }
    a->agent.agent_sess_count = keep;
    fc_agent_store_list_free(ids, titles, n);
    return 1;
}

/* 保存当前对话。sid 为空时由存储生成并记回，之后同一对话反复保存是更新。 */
static void agent_save_session(app_state *a) {
    if (!a->agent.agent_store) a->agent.agent_store = fc_agent_store_open();
    if (!a->agent.agent_store) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_UNSUPPORTED));
        return;
    }
    if (!a->agent.agent) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_FAIL));
        return;
    }
    if (fc_agent_store_save(a->agent.agent_store, a->agent.agent, a->agent.agent_sid,
                            sizeof a->agent.agent_sid, NULL)) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_SAVED));
        agent_sessions_refresh(a);
    } else {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_FAIL));
    }
}

/* 新会话：先尽力保存当前对话，再销毁会话并清空面板，不让内容静默丢失。 */
static void agent_new_session(app_state *a) {
    if (a->agent.agent && a->agent.agent_block_count > 0) agent_save_session(a);
    if (a->agent.agent) { fc_agent_destroy(a->agent.agent); a->agent.agent = NULL; }
    a->agent.agent_busy = false;
    a->agent.agent_block_count = 0;
    a->agent.agent_sid[0] = 0;
    agent_clear_attachments(a);
    a->agent.agent_input[0] = 0;
}

/* 0083 S4（7.2）：面板模型切换的落地动作。会话绑定单一模型，切换即重建；
   消息块与 sid 同步清空（原路径漏清 block_count，旧对话残留）。 */
static void agent_switch_apply(app_state *a, int sel) {
    if (a->agent.agent) { fc_agent_destroy(a->agent.agent); a->agent.agent = NULL; }
    a->agent.agent_busy = false;
    a->agent.agent_model_sel = sel;
    a->agent.agent_block_count = 0;
    a->agent.agent_sid[0] = 0; /* 会话与新模型无关，保存另起一条 */
}

/* 历史浮层里删除任意一条：命中的正是当前会话时同时断开 sid 关联。 */
static void agent_delete_saved(app_state *a, int idx) {
    if (idx < 0 || idx >= a->agent.agent_sess_count) return;
    if (!a->agent.agent_store) a->agent.agent_store = fc_agent_store_open();
    if (!a->agent.agent_store ||
        !fc_agent_store_remove(a->agent.agent_store, a->agent.agent_sess_ids[idx])) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_FAIL));
        return;
    }
    if (!strcmp(a->agent.agent_sid, a->agent.agent_sess_ids[idx])) a->agent.agent_sid[0] = 0;
    snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
             T(a, UI_AGENT_SESSION_DELETED));
    agent_sessions_refresh(a);
}

/* 恢复历史会话：载入存储替换当前会话历史，再用 JSON 快照重建消息块。
   图片附件不入库，恢复的消息块不含缩略图。 */
static void agent_restore_saved(app_state *a, int idx) {
    if (idx < 0 || idx >= a->agent.agent_sess_count || a->agent.agent_busy) return;
    if (!a->agent.agent_store) a->agent.agent_store = fc_agent_store_open();
    fc_agent_session *s = agent_session(a);
    if (!s) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 a->agent.agent_store ? T(a, UI_AGENT_NOT_READY)
                                : T(a, UI_AGENT_SESSION_UNSUPPORTED));
        return;
    }
    if (!fc_agent_store_load(a->agent.agent_store, s, a->agent.agent_sess_ids[idx])) {
        snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
                 T(a, UI_AGENT_SESSION_FAIL));
        return;
    }
    snprintf(a->agent.agent_sid, sizeof a->agent.agent_sid, "%s", a->agent.agent_sess_ids[idx]);
    a->agent.agent_block_count = 0;
    char *json = fc_agent_history_json(s);
    if (json) {
        cJSON *arr = cJSON_Parse(json);
        free(json);
        if (cJSON_IsArray(arr)) {
            int n = cJSON_GetArraySize(arr);
            for (int i = 0; i < n && a->agent.agent_block_count < FC_AGENT_BLOCK_MAX; i++) {
                const cJSON *item = cJSON_GetArrayItem(arr, i);
                const cJSON *role = cJSON_GetObjectItemCaseSensitive(item, "role");
                const cJSON *text = cJSON_GetObjectItemCaseSensitive(item, "text");
                const cJSON *tool = cJSON_GetObjectItemCaseSensitive(item, "tool");
                const cJSON *args = cJSON_GetObjectItemCaseSensitive(item, "args");
                if (!cJSON_IsString(role)) continue;
                int has_text = cJSON_IsString(text) && text->valuestring[0];
                int has_tool = cJSON_IsString(tool) && tool->valuestring[0];
                if (!strcmp(role->valuestring, "user") && has_text) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 0;
                    snprintf(b->text, sizeof b->text, "%s", text->valuestring);
                } else if (!strcmp(role->valuestring, "assistant")) {
                    if (has_tool && a->agent.agent_block_count < FC_AGENT_BLOCK_MAX) {
                        agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                        memset(b, 0, sizeof *b);
                        b->kind = 2;
                        snprintf(b->tool, sizeof b->tool, "%s", tool->valuestring);
                        if (cJSON_IsString(args))
                            snprintf(b->args, sizeof b->args, "%s", args->valuestring);
                    }
                    if (has_text && a->agent.agent_block_count < FC_AGENT_BLOCK_MAX) {
                        agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                        memset(b, 0, sizeof *b);
                        b->kind = 1;
                        snprintf(b->text, sizeof b->text, "%s", text->valuestring);
                    }
                }
            }
        }
        cJSON_Delete(arr);
    }
    snprintf(a->agent.agent_sess_msg, sizeof a->agent.agent_sess_msg, "%s",
             T(a, UI_AGENT_SESSION_RESTORED));
}

/* 附件缩略图纹理缓存：按路径查找；窗口重建后旧 cui_ctx 的纹理 ID 已失效，
   不尝试销毁，直接重载。tex 为 0 也算命中（缓存失败），坏文件不会逐帧重解。 */
#define FC_TEX_CACHE 48
typedef struct {
    char path[FC_PATH_CAP];
    cui_ctx *ui;
    cui_texture tex;
    int w, h;
} fc_tex_slot;
static fc_tex_slot fc_tex_cache[FC_TEX_CACHE];
static int fc_tex_next;

static cui_texture fc_tex_get(cui_ctx *ui, const char *path, int *w, int *h) {
    for (int i = 0; i < FC_TEX_CACHE; i++) {
        fc_tex_slot *e = &fc_tex_cache[i];
        if (e->ui == ui && e->path[0] && !strcmp(e->path, path)) {
            if (w) *w = e->w;
            if (h) *h = e->h;
            return e->tex;
        }
    }
    fc_tex_slot *e = &fc_tex_cache[fc_tex_next];
    fc_tex_next = (fc_tex_next + 1) % FC_TEX_CACHE;
    if (e->ui == ui && e->tex) cui_image_destroy(ui, e->tex);
    int iw = 0, ih = 0;
    cui_texture t = cui_image_load(ui, path, &iw, &ih);
    snprintf(e->path, sizeof e->path, "%s", path);
    e->ui = ui; e->tex = t; e->w = iw; e->h = ih;
    if (w) *w = iw;
    if (h) *h = ih;
    return t;
}

/* 小写化取出扩展名；空或异常长度返回 0。 */
static int agent_image_ext_of(const char *path, char *ext, size_t cap) {
    const char *dot = strrchr(path, '.');
    if (!dot) return 0;
    size_t n = strlen(dot + 1);
    if (!n || n >= cap) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = dot[1 + i];
        ext[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    ext[n] = 0;
    return 1;
}

/* 可发送的图片，与 agent 核心的魔数嗅探一致（服务商接受的四类）。 */
static int agent_image_ext(const char *path) {
    char e[8];
    if (!agent_image_ext_of(path, e, sizeof e)) return 0;
    return !strcmp(e, "png") || !strcmp(e, "jpg") || !strcmp(e, "jpeg") ||
           !strcmp(e, "gif") || !strcmp(e, "webp");
}

/* CUI 的 stb 只编入了 PNG/JPEG：这两类解码失败即拒收（所见即所发）；
   gif/webp 允许以图标卡片发送，发送时由 agent 核心魔数复核。 */
static int agent_image_thumbable(const char *path) {
    char e[8];
    if (!agent_image_ext_of(path, e, sizeof e)) return 0;
    return !strcmp(e, "png") || !strcmp(e, "jpg") || !strcmp(e, "jpeg");
}

static void agent_attach_reject(app_state *a, ui_text_key key) {
    snprintf(a->agent.agent_attach_msg, sizeof a->agent.agent_attach_msg, "%s", T(a, key));
}

/* 拖放与文件对话框共用的入口：大小、去重、解码三重校验后进暂存区。
   解码失败即拒收，保证卡片可见的图一定发得出去。 */
static void agent_add_attachment(cui_ctx *ui, app_state *a, const char *path) {
    if (!path || !path[0] || strlen(path) >= FC_PATH_CAP) return;
    for (int i = 0; i < a->agent.agent_attach_count; i++)
        if (!strcmp(a->agent.agent_attach[i], path)) {
            agent_attach_reject(a, UI_AGENT_IMG_DUP);
            return;
        }
    if (a->agent.agent_attach_count >= FC_AGENT_ATTACH_MAX) {
        agent_attach_reject(a, UI_AGENT_IMG_LIMIT);
        return;
    }
    if (!agent_image_ext(path)) {
        agent_attach_reject(a, UI_AGENT_IMG_BAD);
        return;
    }
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size > FC_AGENT_IMG_MAX_BYTES) {
        agent_attach_reject(a, UI_AGENT_IMG_TOOLARGE);
        return;
    }
    /* stat 在 Windows 上可能因窄字符 API 失败；发送时 agent 核心还会复核大小。 */
    if (agent_image_thumbable(path) && !fc_tex_get(ui, path, NULL, NULL)) {
        agent_attach_reject(a, UI_AGENT_IMG_BAD);
        return;
    }
    snprintf(a->agent.agent_attach[a->agent.agent_attach_count++], FC_PATH_CAP, "%s", path);
    a->agent.agent_attach_msg[0] = 0;
}

static void agent_remove_attachment(app_state *a, int index) {
    if (index < 0 || index >= a->agent.agent_attach_count) return;
    for (int i = index; i + 1 < a->agent.agent_attach_count; i++)
        snprintf(a->agent.agent_attach[i], FC_PATH_CAP, "%s", a->agent.agent_attach[i + 1]);
    a->agent.agent_attach_count--;
    a->agent.agent_attach_msg[0] = 0;
}

static void agent_clear_attachments(app_state *a) {
    a->agent.agent_attach_count = 0;
    a->agent.agent_attach_msg[0] = 0;
}

/* CUI 每帧清空未消费的拖放；只在面板可见时接住图片文件。 */
static void agent_consume_drops(cui_ctx *ui, app_state *a) {
    int n = cui_dropped_file_count(ui);
    for (int i = 0; i < n; i++)
        agent_add_attachment(ui, a, cui_dropped_file(ui, i));
}

typedef struct { cui_texture tex; int w, h; } thumb_paint;

static void thumb_paint_cb(cui_ctx *ui, cui_rect r, void *user) {
    const thumb_paint *p = user;
    if (!p->tex || p->w <= 0 || p->h <= 0) {
        /* gif/webp 等无法解码预览的类型：图标占位，仍可发送与查看由核心兜底 */
        cui_draw_icon(ui, CUI_ICON_IMAGE, r, 18, CUI_COLOR_TEXT_MUTED);
        return;
    }
    float scale = r.w / (float)p->w < r.h / (float)p->h ? r.w / (float)p->w
                                                        : r.h / (float)p->h;
    float dw = p->w * scale, dh = p->h * scale;
    cui_rect dst = { r.x + (r.w - dw) / 2.0f, r.y + (r.h - dh) / 2.0f, dw, dh };
    cui_rect uv = { 0, 0, 1, 1 };
    cui_color white = { 255, 255, 255, 255 };
    cui_draw_image(ui, p->tex, dst, uv, CUI_CORNERS(4), white);
}

/* 卡片标签只显示文件名，过长时掐头保尾。 */
static const char *agent_short_name(const char *path, char *buf, size_t cap) {
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\') base = p + 1;
    size_t n = strlen(base);
    if (n < cap) return strcpy(buf, base), buf;
    size_t keep = cap - 2;
    buf[0] = '.';
    memcpy(buf + 1, base + n - keep, keep);
    buf[1 + keep] = 0;
    return buf;
}

/* 聊天气泡头像：圆形描边小图标。 */
static void chat_avatar(cui_ctx *ui, const char *icon) {
    cui_column(ui, .width = CUI_PX(26), .height = CUI_PX(26), .border = 1,
               .radius = 13, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
        cui_text(ui, icon, .size = 13);
    }
}

/* Right-docked Agent chat panel: streams the model reply, renders tool
   proposals with approve/reject, and sends the user's draft line. Input and
   send stay disabled until at least one model is configured. */
static void draw_agent_panel(cui_ctx *ui, app_state *a) {
    bool can_chat = active_model(a) != NULL;
    agent_consume_drops(ui, a);
    int got = 0; /* events drained this frame; drives auto-scroll */
    if (a->agent.agent) {
        fc_agent_event evs[32];
        int n = fc_agent_pump(a->agent.agent, evs, 32);
        got = n;
        for (int i = 0; i < n; i++) {
            switch (evs[i].type) {
            case FC_AGENT_EV_TEXT: {
                if (a->agent.agent_block_count > 0 &&
                    a->agent.agent_blocks[a->agent.agent_block_count - 1].kind == 1) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count - 1];
                    snprintf(b->text + strlen(b->text), sizeof b->text - strlen(b->text),
                             "%s", evs[i].text);
                } else if (a->agent.agent_block_count < FC_AGENT_BLOCK_MAX) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 1;
                    snprintf(b->text, sizeof b->text, "%s", evs[i].text);
                }
                break;
            }
            case FC_AGENT_EV_TOOL:
                if (a->agent.agent_block_count < FC_AGENT_BLOCK_MAX) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 2;
                    b->pending = true;
                    snprintf(b->tool, sizeof b->tool, "%s", evs[i].tool);
                    snprintf(b->args, sizeof b->args, "%s", evs[i].args);
                }
                break;
            case FC_AGENT_EV_DONE:
                a->agent.agent_busy = false;
                break;
            case FC_AGENT_EV_ERROR:
                if (a->agent.agent_block_count < FC_AGENT_BLOCK_MAX) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 3;
                    snprintf(b->text, sizeof b->text, "%s", evs[i].text);
                }
                a->agent.agent_busy = false;
                break;
            case FC_AGENT_EV_NOTE: {
                int omitted = 0, skipped = 0;
                if (a->agent.agent_block_count < FC_AGENT_BLOCK_MAX &&
                    sscanf(evs[i].text, "trim:%d", &omitted) == 1 && omitted > 0) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 3;
                    fc_format(b->text, sizeof b->text, UI_AGENT_TRIMMED, omitted);
                } else if (a->agent.agent_block_count < FC_AGENT_BLOCK_MAX &&
                           sscanf(evs[i].text, "imgskip:%d", &skipped) == 1 && skipped > 0) {
                    agent_block *b = &a->agent.agent_blocks[a->agent.agent_block_count++];
                    memset(b, 0, sizeof *b);
                    b->kind = 3;
                    fc_format(b->text, sizeof b->text, UI_AGENT_IMG_SKIPPED, skipped);
                }
                break;
            }
            }
        }
    }
    cui_column(ui, .id = "agent-panel", .pad = 8, .gap = 6,
               .width = CUI_FILL, .height = CUI_FILL) {
        /* 顶栏（TRAE 风格）：左侧标题，右侧依次为新建任务、历史任务、
           搜索任务、保存会话、关闭面板；历史与搜索用锚定浮层展开列表。 */
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 2) {
            cui_icon(ui, CUI_ICON_SPARKLES, 16.0f, CUI_COLOR_ACCENT);
            cui_text(ui, T(a, UI_AGENT_TITLE), .size = 14);
            cui_spacer(ui);
            if (cui_icon_button(ui, CUI_ICON_PLUS,
                                .tooltip = T(a, UI_AGENT_TASK_NEW),
                                .disabled = a->agent.agent_busy))
                agent_new_session(a);
            if (cui_icon_button(ui, CUI_ICON_HISTORY,
                                .tooltip = T(a, UI_AGENT_TASK_HISTORY),
                                .disabled = a->agent.agent_busy))
                cui_popover_toggle(ui, "agent-hist-pop");
            cui_popover(ui, "agent-hist-pop", .width = 300,
                        .placement = CUI_PLACE_BOTTOM_END) {
                if (!a->agent.agent_sess_scanned) agent_sessions_refresh(a);
                if (a->agent.agent_sess_count <= 0) {
                    cui_muted(ui, T(a, UI_AGENT_SESSION_EMPTY));
                }
                for (int i = 0; i < a->agent.agent_sess_count; i++) {
                    cui_row(ui, .width = CUI_FILL, .gap = 4, .align = CUI_ALIGN_CENTER) {
                        if (cui_button(ui, a->agent.agent_sess_names[i], .size = CUI_SIZE_SM,
                                       .variant = CUI_BUTTON_GHOST, .width = CUI_FILL,
                                       .selected = !strcmp(a->agent.agent_sid,
                                                           a->agent.agent_sess_ids[i]))) {
                            agent_restore_saved(a, i);
                            cui_popover_close(ui, "agent-hist-pop");
                        }
                        if (cui_icon_button(ui, CUI_ICON_TRASH_2,
                                            .tooltip = T(a, UI_AGENT_SESSION_DEL)))
                            agent_delete_saved(a, i);
                    }
                }
            }
            if (cui_icon_button(ui, CUI_ICON_SEARCH,
                                .tooltip = T(a, UI_AGENT_TASK_SEARCH),
                                .disabled = a->agent.agent_busy))
                cui_popover_toggle(ui, "agent-search-pop");
            cui_popover(ui, "agent-search-pop", .width = 300,
                        .placement = CUI_PLACE_BOTTOM_END) {
                cui_input(ui, "agent-sess-query", a->agent.agent_sess_query,
                          sizeof a->agent.agent_sess_query,
                          .placeholder = T(a, UI_AGENT_SEARCH_PLACE));
                if (!a->agent.agent_sess_scanned) agent_sessions_refresh(a);
                int shown = 0;
                for (int i = 0; i < a->agent.agent_sess_count; i++) {
                    if (a->agent.agent_sess_query[0] &&
                        !strstr(a->agent.agent_sess_names[i], a->agent.agent_sess_query))
                        continue;
                    shown++;
                    if (cui_button(ui, a->agent.agent_sess_names[i], .size = CUI_SIZE_SM,
                                   .variant = CUI_BUTTON_GHOST, .width = CUI_FILL,
                                   .selected = !strcmp(a->agent.agent_sid,
                                                       a->agent.agent_sess_ids[i]))) {
                        agent_restore_saved(a, i);
                        cui_popover_close(ui, "agent-search-pop");
                    }
                }
                if (!shown) cui_muted(ui, T(a, UI_AGENT_NO_MATCH_SESS));
            }
            if (cui_icon_button(ui, CUI_ICON_SAVE,
                                .tooltip = T(a, UI_AGENT_SESSION_SAVE),
                                .disabled = a->agent.agent_busy || !a->agent.agent ||
                                            !a->agent.agent_block_count))
                agent_save_session(a);
            if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(a, UI_AGENT_CLOSE)))
                a->ui.agent_panel_visible = false;
        }
        /* 消息区：滚动容器限高，长回复不会把输入卡片挤出面板；用户消息右侧
           气泡、模型回复左侧 Markdown、工具与提示靠左。 */
        cui_scroll(ui, .id = "agent-scroll", .width = CUI_FILL, .height = CUI_FILL,
                   .gap = 8, .fade_edges = true) {
            if (a->agent.agent_block_count == 0) {
                cui_muted(ui, can_chat ? T(a, UI_AGENT_INPUT) : T(a, UI_AGENT_NOT_READY));
            }
            for (int i = 0; i < a->agent.agent_block_count; i++) {
                agent_block *b = &a->agent.agent_blocks[i];
                if (b->kind == 0) {
                    cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_END,
                            .align = CUI_ALIGN_END, .gap = 6) {
                        cui_column(ui, .border = 1, .radius = fc_r_panel(ui, 4), .pad = 8, .gap = 4) {
                            if (b->img_count) {
                                cui_row(ui, .gap = 4) {
                                    for (int j = 0; j < b->img_count; j++) {
                                        int iw = 0, ih = 0;
                                        thumb_paint p = { fc_tex_get(ui, b->imgs[j], &iw, &ih),
                                                          iw, ih };
                                        char cid[48];
                                        snprintf(cid, sizeof cid, "agent-thumb-%d-%d", i, j);
                                        cui_canvas_result cr = cui_canvas(
                                            ui, cid, CUI_PX(96), CUI_PX(64),
                                            thumb_paint_cb, &p, sizeof p);
                                        if (cr.clicked && p.tex) {
                                            a->agent.image_view_open = true;
                                            a->agent.image_view = (cui_image_view){ 0 };
                                            snprintf(a->agent.image_view_path,
                                                     sizeof a->agent.image_view_path,
                                                     "%s", b->imgs[j]);
                                        }
                                    }
                                }
                            }
                            if (b->text[0]) cui_text(ui, b->text, .size = 13);
                        }
                        chat_avatar(ui, CUI_ICON_USER);
                    }
                } else if (b->kind == 1) {
                    char mdid[32];
                    snprintf(mdid, sizeof mdid, "agent-md-%d", i);
                    cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_START, .gap = 6) {
                        chat_avatar(ui, CUI_ICON_SPARKLES);
                        cui_markdown(ui, mdid, b->text, .compact = true,
                                     .fit_content = true,
                                     .streaming = a->agent.agent_busy &&
                                                  i == a->agent.agent_block_count - 1);
                    }
                } else if (b->kind == 2) {
                    cui_column(ui, .width = CUI_FILL, .border = 1, .radius = fc_r_panel(ui, 4),
                               .pad = 6, .gap = 4) {
                        cui_text(ui, b->tool, .size = 13);
                        cui_muted(ui, b->args);
                        if (b->pending) {
                            cui_row(ui, .gap = 6) {
                                if (cui_button(ui, T(a, UI_AGENT_APPROVE), .size = CUI_SIZE_SM)) {
                                    char result[FC_AGENT_ARGS_MAX];
                                    agent_execute_tool(a, b->tool, b->args, result, sizeof result);
                                    fc_agent_submit_tool_result(a->agent.agent, true, result);
                                    snprintf(b->text, sizeof b->text, "%s", result);
                                    b->pending = false;
                                }
                                if (cui_button(ui, T(a, UI_AGENT_REJECT), .size = CUI_SIZE_SM)) {
                                    fc_agent_submit_tool_result(a->agent.agent, false, "");
                                    snprintf(b->text, sizeof b->text, "%s", "rejected by user");
                                    b->pending = false;
                                }
                            }
                        } else if (b->text[0]) {
                            /* 执行结果回显：error 前缀红色，其余灰色 */
                            if (!strncmp(b->text, "error:", 6))
                                cui_text_ex(ui, b->text,
                                    &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                        .size = 12.0f, .width = CUI_FILL });
                            else
                                cui_text_ex(ui, b->text,
                                    &(cui_text_opts){ .color = CUI_COLOR_SUCCESS,
                                        .size = 12.0f, .width = CUI_FILL });
                        }
                    }
                } else {
                    cui_muted(ui, b->text);
                }
            }
        }
        if (got > 0) cui_scroll_to(ui, "agent-scroll", 1e9f);
        /* 输入卡片：上沿多行输入，下沿模式/模型/附图/发送，向通用 Agent 对话布局靠拢。
           暂存的图片以缩略图卡片呈现，可直接删除；拖放与“+ 图片”共用同一校验入口。 */
        cui_column(ui, .id = "agent-input-card", .width = CUI_FILL, .gap = 6,
                   .pad = 8, .border = 1, .radius = fc_r_panel(ui, 6)) {
            if (a->agent.agent_attach_count) {
                cui_row(ui, .width = CUI_FILL, .gap = 6) {
                    for (int i = 0; i < a->agent.agent_attach_count; i++) {
                        char namebuf[24];
                        cui_column(ui, .border = 1, .radius = fc_r_panel(ui, 8), .pad = 4, .gap = 2,
                                   .width = CUI_PX(110)) {
                            cui_texture t = fc_tex_get(ui, a->agent.agent_attach[i], NULL, NULL);
                            if (t) {
                                cui_image(ui, t, .width = CUI_PX(102), .height = CUI_PX(58),
                                          .radius = 4);
                            } else {
                                cui_column(ui, .width = CUI_PX(102), .height = CUI_PX(58),
                                           .align = CUI_ALIGN_CENTER,
                                           .justify = CUI_JUSTIFY_CENTER) {
                                    cui_text(ui, CUI_ICON_IMAGE, .size = 20);
                                }
                            }
                            cui_row(ui, .width = CUI_FILL, .gap = 2,
                                    .align = CUI_ALIGN_CENTER) {
                                cui_text(ui, agent_short_name(a->agent.agent_attach[i], namebuf,
                                                              sizeof namebuf),
                                         .size = 10);
                                if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(a, UI_CANCEL)))
                                    agent_remove_attachment(a, i);
                            }
                        }
                    }
                }
            }
            if (a->agent.agent_attach_msg[0])
                cui_text_ex(ui, a->agent.agent_attach_msg, &(cui_text_opts){
                    .size = 12.0f, .color = CUI_COLOR_DANGER, .width = CUI_FILL });
            cui_input(ui, "agent-input", a->agent.agent_input, sizeof a->agent.agent_input,
                      .placeholder = T(a, UI_AGENT_INPUT), .height = 30,
                      .disabled = !can_chat);
            cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
                const char *modes[2] = { T(a, UI_AGENT_MODE_CHAT), T(a, UI_AGENT_MODE_AGENT) };
                int m = a->agent.agent_mode;
                if (cui_select(ui, "agent-mode-pick", modes, 2, &m,
                               .disabled = a->prefs.preferences.model_count <= 0)) {
                    a->agent.agent_mode = m;
                    fc_agent_set_mode(a->agent.agent, m == 1);
                }
                if (a->prefs.preferences.model_count <= 0) {
                    /* no model configured: gray placeholder, picker disabled */
                    int none = -1;
                    cui_select(ui, "agent-model-pick", NULL, 0, &none,
                               .placeholder = T(a, UI_AGENT_MODEL_NONE), .disabled = true);
                } else {
                    const char *names[FC_MODEL_MAX];
                    for (int i = 0; i < a->prefs.preferences.model_count; i++)
                        names[i] = a->prefs.preferences.models[i].name;
                    int sel = a->agent.agent_model_sel;
                    if (sel < 0 || sel >= a->prefs.preferences.model_count) sel = a->prefs.preferences.default_model;
                    if (sel < 0) sel = 0;
                    if (cui_select(ui, "agent-model-pick", names, a->prefs.preferences.model_count, &sel)) {
                        if (sel != a->agent.agent_model_sel) {
                            /* 0083 S4（7.2）：有活会话先弹重建确认，确认后才切换；
                               无会话直接落地。 */
                            if (a->agent.agent) {
                                a->dlg.agent_switch_pending = sel + 1;
                                a->dlg.open[FC_DIALOG_AGENT_REBUILD] = true;
                            } else {
                                agent_switch_apply(a, sel);
                            }
                        }
                    }
                }
                if (cui_button(ui, T(a, UI_AGENT_IMG_ADD), .size = CUI_SIZE_SM,
                               .icon = CUI_ICON_IMAGE, .tooltip = T(a, UI_AGENT_IMG_HINT),
                               .disabled = !can_chat || a->agent.agent_busy ||
                                           a->agent.agent_attach_count >= FC_AGENT_ATTACH_MAX)) {
                    char path[FC_PATH_CAP] = "";
                    if (fc_file_dialog(&(cui_file_dialog_opts){
                            .kind = CUI_FILE_OPEN, .title = T(a, UI_AGENT_IMG_VIEW),
                            .filter_name = "Images", .filter = "png;jpg;jpeg;gif;webp" },
                            path, sizeof path))
                        agent_add_attachment(ui, a, path);
                }
                cui_spacer(ui);
                if (cui_button(ui, T(a, UI_AGENT_SEND), .size = CUI_SIZE_SM,
                               .disabled = !can_chat || a->agent.agent_busy))
                    agent_send_message(a);
            }
            /* 会话状态提示（保存/恢复/删除结果）显示一次。 */
            if (a->agent.agent_sess_msg[0]) {
                cui_muted(ui, a->agent.agent_sess_msg);
                a->agent.agent_sess_msg[0] = 0;
            }
        }
    }
}

/* Branch labels for the welcome list are read from .git/HEAD once per list
   change, never per frame. */
static void welcome_refresh_branches(app_state *a) {
    for (int i = 0; i < a->prefs.preferences.recent_count; i++)
        fc_git_branch_of(a->prefs.preferences.recent_folders[i],
                         a->ui.welcome_branches[i], sizeof a->ui.welcome_branches[i]);
}

static void remove_recent_folder(app_state *a, int index) {
    if (index < 0 || index >= a->prefs.preferences.recent_count) return;
    for (int i = index; i < a->prefs.preferences.recent_count - 1; i++)
        snprintf(a->prefs.preferences.recent_folders[i], FC_PATH_CAP, "%s",
                 a->prefs.preferences.recent_folders[i + 1]);
    a->prefs.preferences.recent_count--;
    persist_preferences(a);
    welcome_refresh_branches(a);
}


static bool path_exists(const char *p) {
#ifdef _WIN32
    wchar_t *w = fc_wide(p);
    DWORD attrs = w ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    free(w);
    return attrs != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return !stat(p, &st);
#endif
}

/* 工具链路径的"浏览"按目录选：在所选目录、bin、cmd 下依次找候选程序名，
   命中回填完整路径；未命中回填目录本身，由用户在输入框里补全。
   比逐层点进 bin 找 exe 省事，也天然兼容"只想选安装根目录"的用法。 */
static bool fc_browse_tool_dir(const char *title, const char *const *names, int name_count,
                               char *out, size_t cap) {
    char dir[FC_PATH_CAP];
    if (!fc_file_dialog(&(cui_file_dialog_opts){ .kind = CUI_FILE_FOLDER, .title = title },
                        dir, sizeof dir)) return false;
    size_t length = strlen(dir);
    while (length > 1 && (dir[length - 1] == '/' || dir[length - 1] == '\\') &&
           !(length == 3 && dir[1] == ':')) dir[--length] = 0;
    const char *subs[] = { "", "/bin", "/cmd" };
    char cand[FC_PATH_CAP];
    for (size_t s = 0; s < sizeof subs / sizeof subs[0]; s++) {
        for (int i = 0; i < name_count; i++) {
#ifdef _WIN32
            snprintf(cand, sizeof cand, "%s%s%s.exe", dir, subs[s], names[i]);
#else
            snprintf(cand, sizeof cand, "%s%s%s", dir, subs[s], names[i]);
#endif
            if (path_exists(cand)) { snprintf(out, cap, "%s", cand); return true; }
        }
    }
    snprintf(out, cap, "%s", dir);
    return true;
}

/* Validate the welcome-page clone inputs, then start a background job cloning
   into <clone_dir>/<repo-name>. The folder name comes from the URL tail,
   restricted to safe characters; git runs through argv (no shell). Completion
   is picked up by the per-frame poll in front of the clone dialog. */
static void welcome_start_clone(app_state *a) {
    a->dlg.clone_status[0] = 0;
    if (!a->dlg.clone_url[0]) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_URL));
        return;
    }
    if (!a->dlg.clone_dir[0]) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_DIR));
        return;
    }
    char git[FC_PATH_CAP];
    if (!fc_git_detect(a->prefs.preferences.git_path, git, sizeof git)) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NO_GIT));
        return;
    }
    const char *slash = strrchr(a->dlg.clone_url, '/');
    const char *name = slash ? slash + 1 : a->dlg.clone_url;
    size_t len = strlen(name);
    if (len > 4 && !strcmp(name + len - 4, ".git")) len -= 4;
    char folder[128];
    if (len == 0 || len >= sizeof folder) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_URL));
        return;
    }
    for (size_t i = 0; i < len; i++) {
        char c = name[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        if (!ok) {
            snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_URL));
            return;
        }
        folder[i] = c;
    }
    folder[len] = '\0';
    if (!strcmp(folder, ".") || !strcmp(folder, "..")) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_URL));
        return;
    }
    char target[FC_PATH_CAP];
    if (snprintf(target, sizeof target, "%s%c%s", a->dlg.clone_dir, fc_path_sep(), folder) >= (int)sizeof target) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_NEED_DIR));
        return;
    }
    if (path_exists(target)) {
        snprintf(a->dlg.clone_status, sizeof a->dlg.clone_status, "%s", T(a, UI_CLONE_EXISTS));
        return;
    }
    a->dlg.clone_job = fc_git_clone_start(git, a->dlg.clone_url, target);
    if (!a->dlg.clone_job) {
        fc_format(a->dlg.clone_status, sizeof a->dlg.clone_status, UI_CLONE_START_FAIL,
                  "clone worker could not start");
        return;
    }
    snprintf(a->dlg.clone_target, sizeof a->dlg.clone_target, "%s", target);
    a->dlg.clone_status[0] = 0;
    a->dlg.clone_cancelling = false;
}

/* 0104：欢迎页按 IDEA 2026.1 空态截图 1:1 对齐布局与配色。浅色主题下在
   本帧内覆写少量主题 token（离开函数即还原），深色主题沿用现有 token；
   结构＝左 280px 导航列（品牌＋项目/自定义/插件/学习＋底部齿轮）＋右内容区。 */
#ifndef FC_VERSION_STRING
#define FC_VERSION_STRING "dev"
#endif

static const cui_token FC_WELCOME_TOKENS[5] = { CUI_TOKEN_BACKGROUND, CUI_TOKEN_SURFACE,
                                                CUI_TOKEN_SURFACE_MUTED, CUI_TOKEN_ACTIVE,
                                                CUI_TOKEN_ACCENT };

static void welcome_palette(cui_ctx *ui, cui_color *save, float *size_save, bool *on, float s) {
    *on = cui_get_theme_mode(ui) == CUI_THEME_LIGHT;
    if (!*on) return;
    cui_theme *th = cui_theme_get(ui);
    cui_color cols[5];
    cols[0] = CUI_RGB(0xFFFFFF); /* 右内容区：纯白 */
    cols[1] = CUI_RGB(0xF7F8F9); /* 操作卡片底 */
    cols[2] = CUI_RGB(0xF7F8F9); /* 左导航列底 */
    cols[3] = CUI_RGB(0xD2DFFB); /* 导航选中高亮 */
    cols[4] = CUI_RGB(0x4276E8); /* JetBrains 蓝：图标与选中描边 */
    for (int i = 0; i < 5; i++) { save[i] = th->colors[FC_WELCOME_TOKENS[i]]; th->colors[FC_WELCOME_TOKENS[i]] = cols[i]; }
    size_save[0] = th->text_body; th->text_body = 15.0f;           /* 导航项与卡片标题 */
    size_save[1] = th->nav_h;     th->nav_h = 43.0f * s;           /* 导航行高（Fangcun patch，随字号缩放） */
    size_save[2] = th->nav_pad;   th->nav_pad = 30.0f * s;         /* 导航文字缩进（Fangcun patch，随字号缩放） */
    /* 卡片圆角：默认档（surface 18）仍为 12·s 观感不变，随用户圆角设置缩放，0＝直角 */
    size_save[3] = th->radius_surface; th->radius_surface = state.prefs.preferences.radius_surface * (2.0f / 3.0f) * s;
}

static void welcome_palette_restore(cui_ctx *ui, const cui_color *save, const float *size_save, bool on) {
    if (!on) return;
    cui_theme *th = cui_theme_get(ui);
    for (int i = 0; i < 5; i++) th->colors[FC_WELCOME_TOKENS[i]] = save[i];
    th->text_body = size_save[0]; th->nav_h = size_save[1];
    th->nav_pad = size_save[2]; th->radius_surface = size_save[3];
}

static void cs_heading(cui_ctx *ui, ui_text_key key) {
    cui_text_ex(ui, fc_text(key), &(cui_text_opts){
        .font = CUI_FONT_DISPLAY, .size = 20.0f,
        .color = CUI_COLOR_FOREGROUND, .line_height = 1.2f });
}

static void draw_welcome_customize(cui_ctx *ui, app_state *a) {
    /* 1:1 复刻 IDEA 欢迎页 Customize（对参考截图 2x 像素测量，逻辑像素）：
       本列直接铺满分栏线右侧整区，滚动条贴窗口右缘（第五轮口径），
       内容缩进由列自身承接——内容左缘距分栏线 38（pad_left）、右侧留 34；
       节标题 20pt、标签列宽 78、下拉框 228×33（配色方案 230、IDE 字体 100）、
       标题到首行 24、行距 16、节间距 46、底部蓝色链接间距 14。
       行内标签不设固定高度，交由行 CUI_ALIGN_CENTER 与下拉框垂直居中对齐。
       方寸C 有真实对应项的控件即时生效并持久化；暂无对应项的控件按图
       呈现为禁用/占位（遗留清单已记）。 */
    cui_theme *th = cui_theme_get(ui);
    float s = text_scale(a);   /* 行距、控件与标签列随 IDE 字号同步缩放 */
    float md_save = th->control_md;
    th->control_md = 33.0f * s;
    cui_column(ui, .id = "welcome-customize", .width = CUI_FILL, .height = CUI_FILL,
               .pad = 0, .pad_left = 38 * s, .pad_right = 34 * s, .pad_top = 32 * s, .pad_bottom = 32 * s,
               .scroll_y = true, .scroll_x = true, .clip = true, .gap = 0) {
        cui_gap(ui, 10 * s);
        cs_heading(ui, UI_APPEARANCE);
        cui_gap(ui, 24 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 0) {
            cui_box(ui, .width = CUI_PX(78 * s)) {
                cui_label(ui, T(a, UI_CS_THEME_LBL));
            }
            int theme = a->prefs.preferences.theme;
            const char *themes[] = { T(a, UI_SYSTEM), T(a, UI_LIGHT), T(a, UI_DARK) };
            if (cui_select(ui, "cs-theme", themes, 3, &theme, .width = CUI_PX(228 * s)))
                change_theme(a, app, ui, (ui_theme)theme);
            cui_box(ui, .width = CUI_PX(20 * s), .height = CUI_PX(1)) {}
            bool sync = a->prefs.preferences.theme == UI_THEME_SYSTEM;
            if (cui_checkbox(ui, T(a, UI_CS_SYNC_OS), &sync))
                change_theme(a, app, ui, sync ? UI_THEME_SYSTEM : UI_THEME_LIGHT);
            cui_box(ui, .width = CUI_PX(16 * s), .height = CUI_PX(1)) {}
            if (cui_icon_button(ui, CUI_ICON_SETTINGS, .size = CUI_SIZE_SM,
                                .tooltip = T(a, UI_OPTIONS)))
                open_options(a);   /* 0107：必须走正式入口，否则草稿未快照、应用/确定恒失败 */
        }
        cui_gap(ui, 16 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 16 * s) {
            cui_box(ui, .width = CUI_PX(39 * s), .height = CUI_PX(1)) {}
            cui_label(ui, T(a, UI_CS_EDITOR_SCHEME));
            int scheme = 0;
            const char *schemes[] = { T(a, UI_CS_EDITOR_DEFAULT) };
            cui_select(ui, "cs-editor-scheme", schemes, 1, &scheme,
                       .width = CUI_PX(230 * s), .disabled = true);
            if (cui_icon_button(ui, CUI_ICON_SETTINGS, .size = CUI_SIZE_SM,
                                .tooltip = T(a, UI_OPTIONS)))
                open_options(a);   /* 0107：必须走正式入口，否则草稿未快照、应用/确定恒失败 */
        }
        cui_gap(ui, 46 * s);
        cs_heading(ui, UI_CS_LANG_REGION);
        cui_gap(ui, 24 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 0) {
            cui_box(ui, .width = CUI_PX(78 * s)) {
                cui_label(ui, T(a, UI_CS_LANGUAGE_LBL));
            }
            /* 动态列表与选项对话框一致：跟随系统 + 注册表全部语言。 */
            const fc_bundle *langs[8];
            const char *lang_names[9];
            int lang_n = 0;
            lang_names[lang_n++] = T(a, UI_LANG_AUTO);
            for (int i = 0; i < fc_bundle_count() && lang_n < (int)(sizeof lang_names / sizeof lang_names[0]); i++) {
                const fc_bundle *b = fc_bundle_at(i);
                langs[lang_n - 1] = b;
                lang_names[lang_n] = b->native_name;
                lang_n++;
            }
            int lang = 0;
            const fc_bundle *cur = fc_bundle_find(a->prefs.preferences.lang_code);
            if (cur)
                for (int i = 0; i + 1 < lang_n; i++)
                    if (langs[i] == cur) lang = i + 1;
            if (cui_select(ui, "cs-language", lang_names, lang_n, &lang, .width = CUI_PX(228 * s)))
                change_language(a, lang ? langs[lang - 1] : NULL);
        }
        cui_gap(ui, 16 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 0) {
            cui_box(ui, .width = CUI_PX(78 * s)) {
                cui_label(ui, T(a, UI_CS_REGION_LBL));
            }
            int region = 0;
            const char *regions[] = { T(a, UI_CS_REGION_CN) };
            cui_select(ui, "cs-region", regions, 1, &region,
                       .width = CUI_PX(228 * s), .disabled = true);
            cui_box(ui, .width = CUI_PX(20 * s), .height = CUI_PX(1)) {}
            cui_icon(ui, CUI_ICON_INFO, 16.0f * s, CUI_COLOR_TEXT_MUTED);
        }
        cui_gap(ui, 46 * s);
        cs_heading(ui, UI_CS_ACCESSIBILITY);
        cui_gap(ui, 24 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 0) {
            cui_box(ui, .width = CUI_PX(78 * s)) {
                cui_label(ui, T(a, UI_CS_IDE_FONT));
            }
            /* IDEA 的"IDE 字体"即界面字号：方寸C 以 13pt 基准 ± 1pt 档实现，
               下拉列出 14..24 的整号，选择即生效并持久化。 */
            static char font_items[11][8];
            static const char *font_ptrs[11];
            static bool font_ready = false;
            if (!font_ready) {
                for (int i = 0; i < 11; i++) {
                    snprintf(font_items[i], sizeof font_items[i], "%d", 14 + i);
                    font_ptrs[i] = font_items[i];
                }
                font_ready = true;
            }
            int zoom = a->prefs.preferences.text_zoom - 1;
            if (zoom < 0) zoom = 0;
            if (zoom > 10) zoom = 10;
            if (cui_select(ui, "cs-ide-font", font_ptrs, 11, &zoom, .width = CUI_PX(100 * s))) {
                a->prefs.preferences.text_zoom = zoom + 1;
                set_text_zoom(a, ui, a->prefs.preferences.text_zoom);
                persist_preferences(a);
            }
        }
        cui_gap(ui, 46 * s);
        cs_heading(ui, UI_CS_KEYMAP);
        cui_gap(ui, 24 * s);
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 35 * s) {
            int keymap = 0;
#if defined(_WIN32)
            const char *keymaps[] = { "Windows" };
#elif defined(__APPLE__)
            const char *keymaps[] = { "macOS" };
#else
            const char *keymaps[] = { "Linux" };
#endif
            cui_select(ui, "cs-keymap", keymaps, 1, &keymap,
                       .width = CUI_PX(228 * s), .disabled = true);
            if (cui_link(ui, T(a, UI_CS_CONFIGURE)))
                open_options(a);   /* 0107：必须走正式入口，否则草稿未快照、应用/确定恒失败 */
        }
        cui_gap(ui, 40 * s);
        if (cui_link(ui, T(a, UI_CS_IMPORT))) {
            char path[FC_PATH_CAP];
            if (fc_file_dialog(&(cui_file_dialog_opts){
                    .kind = CUI_FILE_OPEN, .title = T(a, UI_CS_IMPORT) },
                    path, sizeof path)) {
                ui_settings backup = a->prefs.preferences;
                if (ui_load_settings(path, &a->prefs.preferences)) {
                    change_theme(a, app, ui, a->prefs.preferences.theme);
                    change_language(a, fc_bundle_find(a->prefs.preferences.lang_code));
                    set_text_zoom(a, ui, a->prefs.preferences.text_zoom);
                    persist_preferences(a);
                } else {
                    a->prefs.preferences = backup;
                }
            }
        }
        cui_gap(ui, 14 * s);
        if (cui_link(ui, T(a, UI_CS_ALL_SETTINGS)))
            open_options(a);   /* 0107：必须走正式入口，否则草稿未快照、应用/确定恒失败 */
        cui_gap(ui, 24 * s);
    }
    th->control_md = md_save;
}

static void draw_welcome_page(cui_ctx *ui, app_state *a) {
    cui_color palette_save[5];
    float palette_sizes[4];
    bool palette_on;
    float s = text_scale(a);   /* 欢迎页全部固定几何随 IDE 字号缩放（IDEA 口径） */
    welcome_palette(ui, palette_save, palette_sizes, &palette_on, s);
    cui_row(ui, .id = "welcome-root", .width = CUI_FILL, .height = CUI_FILL, .gap = 0) {
        cui_column(ui, .id = "welcome-brand", .width = CUI_PX(276 * s), .height = CUI_FILL,
                   .pad = 12 * s, .gap = 0, .bg = CUI_COLOR_SURFACE_MUTED) {
            cui_gap(ui, 29 * s);
            cui_row(ui, .gap = 14 * s, .align = CUI_ALIGN_CENTER) {
                /* Logo 占位：正式素材到位后仅替换此块为 fc_tex_get + 图片绘制。 */
                cui_box(ui, .width = CUI_PX(36 * s), .height = CUI_PX(36 * s), .dir = CUI_COLUMN,
                        .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER,
                        .bg = CUI_RGB(0xE9EEF7), .radius = 8 * s) {
                    cui_icon(ui, CUI_ICON_CODE, 18.0f * s, CUI_COLOR_ACCENT);
                }
                cui_column(ui, .gap = 2 * s) {
                    cui_text_ex(ui, fc_brand_title(), &(cui_text_opts){
                        .font = CUI_FONT_MEDIUM, .size = 16.0f,
                        .color = CUI_COLOR_FOREGROUND, .line_height = 1.2f });
                    cui_text_ex(ui, FC_VERSION_STRING, &(cui_text_opts){
                        .size = 13.0f, .color = CUI_COLOR_TEXT_MUTED, .line_height = 1.2f });
                }
            }
            cui_gap(ui, 30 * s);
            if (cui_nav_item(ui, T(a, UI_NAV_PROJECTS), .selected = a->ui.welcome_nav == 0,
                             .group = "welcome-nav")) a->ui.welcome_nav = 0;
            if (cui_nav_item(ui, T(a, UI_NAV_CUSTOMIZE), .selected = a->ui.welcome_nav == 3,
                             .group = "welcome-nav")) a->ui.welcome_nav = 3;
            if (cui_nav_item(ui, T(a, UI_NAV_PLUGINS), .selected = a->ui.welcome_nav == 1,
                             .group = "welcome-nav")) a->ui.welcome_nav = 1;
            if (cui_nav_item(ui, T(a, UI_NAV_LEARN), .selected = a->ui.welcome_nav == 2,
                             .group = "welcome-nav")) a->ui.welcome_nav = 2;
            cui_spacer(ui);
            cui_row(ui, .width = CUI_FILL) {
                if (cui_icon_button(ui, CUI_ICON_SETTINGS, .tooltip = T(a, UI_OPTIONS)))
                    open_options(a);   /* 0107：必须走正式入口，否则草稿未快照、应用/确定恒失败 */
            }
        }
        if (a->ui.welcome_nav == 3) {
            /* 自定义：右侧内嵌设置页（IDEA Customize 口径，0104 第三轮）。
               本列不套在 pad=32 的内容列里，直接铺满剩余宽度，
               滚动条贴窗口右缘（第五轮口径）。 */
            draw_welcome_customize(ui, a);
        } else {
        cui_column(ui, .id = "welcome-content", .width = CUI_FILL, .height = CUI_FILL,
                   .pad = 32 * s, .gap = 0) {
            if (a->ui.welcome_nav != 0) {
                /* 插件／学习：占位页（0104 口径）。 */
                cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_CENTER,
                           .gap = 0) {
                    cui_spacer(ui);
                    cui_muted(ui, T(a, UI_COMING_SOON));
                    cui_spacer(ui);
                }
            } else if (a->prefs.preferences.recent_count == 0) {
                /* Landing: IDEA 空态为顶部锚定（距内容顶约 141pt），
                   标题 32pt，说明 15pt，三张 74×74 纯图标卡片、文字在卡片下方。 */
                cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_CENTER,
                           .gap = 0) {
                    cui_gap(ui, 109 * s);
                    cui_text_ex(ui, T(a, UI_WELCOME_TITLE), &(cui_text_opts){
                        .font = CUI_FONT_DISPLAY, .size = 32.0f,
                        .color = CUI_COLOR_FOREGROUND, .line_height = 1.15f });
                    cui_gap(ui, 30 * s);
                    cui_text_ex(ui, T(a, UI_WELCOME_DESC), &(cui_text_opts){
                        .size = 15.0f, .color = CUI_COLOR_TEXT_MUTED, .line_height = 1.3f });
                    cui_gap(ui, 12 * s);
                    cui_text_ex(ui, T(a, UI_WELCOME_DESC2), &(cui_text_opts){
                        .size = 15.0f, .color = CUI_COLOR_TEXT_MUTED, .line_height = 1.3f });
                    cui_gap(ui, 58 * s);
                    cui_row(ui, .gap = 78 * s, .align = CUI_ALIGN_START) {
                        cui_column(ui, .align = CUI_ALIGN_CENTER, .gap = 16 * s) {
                            bool clicked = cui_card_begin(ui, &(cui_card_opts){
                                .id = "welcome-new-project", .hoverable = true, .selected = true,
                                .width = CUI_PX(74 * s), .height = CUI_PX(74 * s),
                                .dir = CUI_COLUMN, .align = CUI_ALIGN_CENTER, .pad_y = 26 * s });
                            cui_icon(ui, CUI_ICON_PLUS, 22.0f * s, CUI_COLOR_ACCENT);
                            cui_card_end(ui);
                            cui_label(ui, T(a, UI_NEW_PROJECT));
                            if (clicked) {
                                open_new_page(a, 2);
                            }
                        }
                        cui_column(ui, .align = CUI_ALIGN_CENTER, .gap = 16 * s) {
                            bool clicked = cui_card_begin(ui, &(cui_card_opts){
                                .id = "welcome-open", .hoverable = true,
                                .width = CUI_PX(74 * s), .height = CUI_PX(74 * s),
                                .dir = CUI_COLUMN, .align = CUI_ALIGN_CENTER, .pad_y = 26 * s });
                            cui_icon(ui, CUI_ICON_FOLDER_OPEN, 22.0f * s, CUI_COLOR_ACCENT);
                            cui_card_end(ui);
                            cui_label(ui, T(a, UI_OPEN));
                            if (clicked) {
                                open_folder(a);
                                /* 取消选择文件夹时留在欢迎页，不再静默退出（1.2）。 */
                            }
                        }
                        cui_column(ui, .align = CUI_ALIGN_CENTER, .gap = 16 * s) {
                            bool clicked = cui_card_begin(ui, &(cui_card_opts){
                                .id = "welcome-clone", .hoverable = true,
                                .width = CUI_PX(74 * s), .height = CUI_PX(74 * s),
                                .dir = CUI_COLUMN, .align = CUI_ALIGN_CENTER, .pad_y = 26 * s });
                            cui_icon(ui, CUI_ICON_GIT_BRANCH, 22.0f * s, CUI_COLOR_ACCENT);
                            cui_card_end(ui);
                            cui_label(ui, T(a, UI_CLONE_REPO));
                            if (clicked) a->dlg.open[FC_DIALOG_CLONE] = true;
                        }
                    }
                }
            } else {
                cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 8 * s) {
                    cui_input(ui, "welcome-search", a->ui.welcome_query, sizeof a->ui.welcome_query,
                              .placeholder = T(a, UI_SEARCH_PROJECTS), .width = CUI_FILL,
                              .clearable = true);
                    if (cui_button(ui, T(a, UI_NEW_PROJECT), .size = CUI_SIZE_SM,
                                  .icon = CUI_ICON_PLUS)) {
                        open_new_page(a, 2);
                    }
                    if (cui_button(ui, T(a, UI_OPEN), .size = CUI_SIZE_SM,
                                  .icon = CUI_ICON_FOLDER_OPEN)) {
                        open_folder(a);
                    }
                    if (cui_button(ui, T(a, UI_CLONE_REPO), .size = CUI_SIZE_SM,
                                  .icon = CUI_ICON_GIT_BRANCH))
                        a->dlg.open[FC_DIALOG_CLONE] = true;
                }
                cui_gap(ui, 10 * s);
                cui_scroll(ui, .id = "welcome-recent", .width = CUI_FILL, .height = CUI_FILL,
                           .gap = 6 * s) {
                    int shown = 0;
                    for (int i = 0; i < a->prefs.preferences.recent_count; i++) {
                        const char *path = a->prefs.preferences.recent_folders[i];
                        if (a->ui.welcome_query[0] &&
                            !strstr(path, a->ui.welcome_query) &&
                            !strstr(base_name(path), a->ui.welcome_query)) continue;
                        shown++;
                        /* CUI keys hover/click state by id, and an icon button's
                           id derives from its tooltip: both must be row-unique or
                           every row shares the first row's click. */
                        char row_id[32], remove_tip[FC_PATH_CAP + 64];
                        snprintf(row_id, sizeof row_id, "welcome-row-%d", i);
                        snprintf(remove_tip, sizeof remove_tip, "%s: %s",
                                 T(a, UI_REMOVE_RECENT), base_name(path));
                        bool opened = cui_card_begin(ui, &(cui_card_opts){
                            .id = row_id, .hoverable = true, .muted = true,
                            .width = CUI_FILL, .pad_x = 12 * s, .pad_y = 10 * s, .gap = 12 * s,
                            .dir = CUI_ROW, .align = CUI_ALIGN_CENTER });
                        cui_avatar(ui, base_name(path), .size = 34 * s, .square = true);
                        cui_column(ui, .gap = 1 * s, .width = CUI_FILL) {
                            cui_label(ui, base_name(path));
                            cui_text_ex(ui, path, &(cui_text_opts){
                                .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED,
                                .nowrap = true, .width = CUI_FILL });
                        }
                        if (a->ui.welcome_branches[i][0]) {
                            cui_icon(ui, CUI_ICON_GIT_BRANCH, 12.0f * s, CUI_COLOR_TEXT_MUTED);
                            cui_text_ex(ui, a->ui.welcome_branches[i], &(cui_text_opts){
                                .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED,
                                .nowrap = true });
                        }
                        bool removed = false;
                        if (cui_icon_button(ui, CUI_ICON_X, .tooltip = remove_tip))
                            removed = true;
                        cui_card_end(ui);
                        if (removed) {
                            remove_recent_folder(a, i);
                            break; /* list shifted; rebuild next frame */
                        }
                        if (opened) {
                            open_workspace(a, path);
                            break;
                        }
                    }
                    if (shown == 0) cui_muted(ui, T(a, UI_NO_MATCH));
                }
            }
        }
        }
    }
    welcome_palette_restore(ui, palette_save, palette_sizes, palette_on);
}

/* VSCode-style sections: 0=staged (index), 1=worktree changes, 2=untracked.
   A file with both index and worktree changes appears in sections 0 and 1. */
static int git_in_section(const fc_git_file *f, int sec) {
    if (f->status[0] == '?') return sec == 2;
    if (sec == 0) return f->status[0] != ' ';
    if (sec == 1) return f->status[1] != ' ';
    return 0;
}

static void draw_git_section_header(cui_ctx *ui, app_state *a, int sec, int count) {
    const char *label = sec == 0 ? T(a, UI_GIT_SECTION_STAGED)
                    : sec == 1 ? T(a, UI_GIT_CHANGES) : T(a, UI_GIT_SECTION_UNTRACKED);
    cui_push_id(ui, sec == 0 ? "sec-staged" : sec == 1 ? "sec-changes" : "sec-untracked");
    cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
        cui_label(ui, label);
        char cnt[16];
        snprintf(cnt, sizeof cnt, "%d", count);
        cui_badge(ui, cnt, .tone = CUI_TONE_NEUTRAL, .size = CUI_SIZE_SM);
        cui_spacer(ui);
        if (sec == 0) {
            if (cui_icon_button(ui, CUI_ICON_MINUS, .tooltip = T(a, UI_GIT_UNSTAGE_ALL)))
                git_unstage_all(a);
        } else if (cui_icon_button(ui, CUI_ICON_PLUS, .tooltip = T(a, UI_GIT_STAGE_ALL)))
            git_stage_all(a);
    }
    cui_pop_id(ui);
}

/* One file row: status badge, clickable name (diff preview), per-file stage
   action. push_id(path) keeps every button id unique inside the section. */
static void draw_git_file_row(cui_ctx *ui, app_state *a, const fc_git_file *f, int sec) {
    cui_tone tone = CUI_TONE_NEUTRAL;
    if (f->status[0] == 'M' || f->status[1] == 'M') tone = CUI_TONE_WARNING;
    else if (f->status[0] == 'A') tone = CUI_TONE_SUCCESS;
    else if (f->status[0] == 'D' || f->status[1] == 'D') tone = CUI_TONE_DANGER;
    bool selected = a->dlg.git_diff_path[0] && !strcmp(a->dlg.git_diff_path, f->path) &&
                    a->dlg.git_diff_staged == (sec == 0);
    cui_push_id(ui, f->path);
    cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .pad_y = 1) {
        cui_badge(ui, f->status, .tone = tone, .size = CUI_SIZE_SM);
        if (cui_button(ui, base_name(f->path), .size = CUI_SIZE_SM,
                       .variant = selected ? CUI_BUTTON_PRIMARY : CUI_BUTTON_GHOST,
                       .width = CUI_FILL, .tooltip = f->path)) {
            snprintf(a->dlg.git_diff_path, sizeof a->dlg.git_diff_path, "%s", f->path);
            a->dlg.git_diff_staged = (sec == 0);
            a->dlg.git_diff_loaded = false;
            git_load_diff(a);
        }
        if (sec == 0) {
            if (cui_icon_button(ui, CUI_ICON_MINUS, .tooltip = T(a, UI_GIT_UNSTAGE)))
                git_unstage_path(a, f->path);
        } else {
            if (cui_icon_button(ui, CUI_ICON_PLUS, .tooltip = T(a, UI_GIT_STAGE)))
                git_stage_path(a, f->path);
        }
    }
    cui_pop_id(ui);
}

/* Draw the Git changes panel: left-slot tool window with staged/changes/
   untracked sections plus the always-visible commit area. */
static void draw_git_changes_panel(cui_ctx *ui, app_state *a) {
    cui_column(ui, .id = "git-panel", .pad = 8, .gap = 4,
               .width = CUI_FILL, .height = CUI_FILL, .bg = CUI_COLOR_SURFACE) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
            cui_icon(ui, CUI_ICON_GIT_BRANCH, 14.0f, CUI_COLOR_ACCENT);
            cui_spacer(ui);
            char branch_buf[FC_GIT_BRANCH_MAX + 8];
            snprintf(branch_buf, sizeof branch_buf, "%s", a->git.git_state.branch);
            cui_label(ui, branch_buf);
            cui_spacer(ui);
            if (a->git.git_state.file_count > 0) {
                char dirty_buf[32];
                snprintf(dirty_buf, sizeof dirty_buf, "%d", a->git.git_state.file_count);
                cui_badge(ui, dirty_buf, .tone = CUI_TONE_WARNING, .size = CUI_SIZE_SM);
            }
            cui_spacer(ui);
            if (cui_icon_button(ui, CUI_ICON_REFRESH_CW, .tooltip = T(a, UI_RESCAN)))
                refresh_git(a);
            if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(a, UI_HIDE_GIT_PANEL)))
                a->ui.git_panel_visible = false;
        }
        cui_separator(ui);
        cui_scroll(ui, .id = "git-changes", .width = CUI_FILL, .height = CUI_FILL) {
            if (a->git.git_state.file_count == 0) {
                cui_muted(ui, T(a, UI_GIT_NO_CHANGES));
            } else {
                for (int sec = 0; sec < 3; sec++) {
                    int n = 0;
                    for (int i = 0; i < a->git.git_state.file_count; i++)
                        if (git_in_section(&a->git.git_state.files[i], sec)) n++;
                    if (!n) continue;
                    draw_git_section_header(ui, a, sec, n);
                    for (int i = 0; i < a->git.git_state.file_count; i++)
                        if (git_in_section(&a->git.git_state.files[i], sec))
                            draw_git_file_row(ui, a, &a->git.git_state.files[i], sec);
                }
            }
        }
        /* Diff preview */
        if (a->dlg.git_diff_path[0] && a->dlg.git_diff_text[0]) {
            cui_card(ui, .id = "git-diff-card", .width = CUI_FILL, .pad = 6, .muted = true) {
                cui_textarea(ui, "git-diff", a->dlg.git_diff_text, FC_OUTPUT_CAP,
                             .read_only = true, .height = 80.0f);
            }
        }
        /* Commit area */
        cui_input(ui, "git-commit-msg", a->dlg.git_commit_msg, sizeof a->dlg.git_commit_msg,
                  .size = 12.0f, .width = CUI_FILL,
                  .placeholder = T(a, UI_GIT_COMMIT_MSG));
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
            if (cui_button(ui, T(a, UI_GIT_COMMIT_BTN), .size = CUI_SIZE_SM,
                           .variant = CUI_BUTTON_PRIMARY,
                           .disabled = a->dlg.git_op_job != NULL,
                           .loading = a->dlg.git_op_job && a->dlg.git_op_kind == FC_GIT_OP_COMMIT))
                git_do_commit(a);
        }
    }
}

/* 提交记录标签的内容：一条提交一行。外层底部窗口负责标题与按钮。 */
static void draw_git_log_body(cui_ctx *ui, app_state *a) {
    /* 注意：块宏靠作用域末尾收尾，块内绝不能 return，否则容器栈错位
       （曾导致状态栏被嵌进主区域行、整体向右上方漂移）。 */
    if (a->git.git_state.commit_count == 0) {
        cui_muted(ui, T(a, UI_GIT_NO_CHANGES));
    } else {
        cui_scroll(ui, .id = "git-log-list", .width = CUI_FILL, .height = CUI_FILL) {
            for (int i = 0; i < a->git.git_state.commit_count; i++) {
                const fc_git_commit_info *c = &a->git.git_state.commits[i];
                cui_row(ui, .id = "git-log-row", .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .pad_y = 3) {
                    cui_badge(ui, c->hash, .tone = CUI_TONE_ACCENT, .size = CUI_SIZE_SM);
                    cui_spacer(ui);
                    cui_text_ex(ui, c->subject, &(cui_text_opts){
                        .size = 13.0f, .width = CUI_PX(400),
                        .color = CUI_COLOR_TEXT_SECONDARY
                    });
                    cui_spacer(ui);
                    cui_text_ex(ui, c->author, &(cui_text_opts){
                        .size = 12.0f, .width = CUI_PX(200),
                        .color = CUI_COLOR_TEXT_MUTED, .align = CUI_TEXT_RIGHT
                    });
                }
            }
        }
    }
}

/* 底部工具窗口：构建输出／运行输出／调试／提交记录四个标签共用同一块通栏空间，
   避免输出面板与提交记录面板各自占用底部、宽度语义还不一致。
   非 Git 仓库时提交记录标签不可选。 */
static void draw_bottom_panel(cui_ctx *ui, app_state *a, editor_tab *tab) {
    bool has_log = a->git.git_state.is_repo;
    if (!has_log && a->ui.bottom_tab == 4) a->ui.bottom_tab = 0;
    /* 0123：终端固定为第 4 槽（索引 3），提交记录让到索引 4，
       与持久化的 bottom_tab 数值同步迁移（旧档 3=提交记录，越界回 0）。 */
    const char *items[5] = { T(a, UI_BUILD_TAB), T(a, UI_RUN_TAB),
                             T(a, UI_DEBUG_TAB), T(a, UI_TERM_TAB), T(a, UI_GIT_LOG_PANEL) };
    cui_column(ui, .id = "bottom-panel", .pad = 8, .gap = 4,
               .width = CUI_FILL, .height = CUI_FILL, .bg = CUI_COLOR_SURFACE) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
            cui_tabs(ui, "bottom-tabs", items, has_log ? 5 : 4, &a->ui.bottom_tab,
                     .variant = CUI_TABS_UNDERLINE);
            cui_spacer(ui);
            if (a->ui.bottom_tab == 4 &&
                cui_icon_button(ui, CUI_ICON_REFRESH_CW, .tooltip = T(a, UI_REFRESH_LOG)))
                refresh_git(a);
            if (cui_icon_button(ui, CUI_ICON_X,
                                .tooltip = T(a, a->ui.bottom_tab == 4 ? UI_HIDE_LOG_PANEL
                                                                      : UI_HIDE_OUTPUT)))
                a->ui.bottom_visible = false;
        }
        cui_separator(ui);
        if (a->ui.bottom_tab == 4) {
            draw_git_log_body(ui, a);
        } else if (a->ui.bottom_tab == 2) {
            fc_dbgui_draw_body(ui);
        } else if (a->ui.bottom_tab == 3) {
            if (fc_term_alive())
                fc_term_draw_body(ui, T(a, UI_TERM_HINT), T(a, UI_TERM_SEND),
                                  T(a, UI_TERM_INTR), T(a, UI_TERM_CLEAR),
                                  T(a, UI_TERM_AUTOSCROLL), T(a, UI_TERM_EXITED),
                                  T(a, UI_TERM_RESTART));
            else cui_muted(ui, T(a, UI_TERM_IDLE));
        } else {
            /* 项目输出归属工作区，单文件输出归属当前标签（决策 0002）。 */
            const char *build_text = NULL, *run_text = NULL;
            if (a->session.project_mode) {
                build_text = a->session.project_exec.output;
                run_text = a->session.project_exec.run_output;
            } else if (tab) {
                build_text = tab->execution.build_output;
                run_text = tab->execution.run_output;
            }
            /* 任务工具行：运行中显示阶段/用时并可停止；清空与自动滚动常显。 */
            cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
                if (g_job.active) {
                    cui_text_ex(ui, T(a, g_job.phase == JOB_RUNNING ? UI_JOB_PHASE_RUN
                                                                    : UI_JOB_PHASE_BUILD),
                                &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
                    if (g_job.phase == JOB_RUNNING) {
                        char elapsed[64];
                        fc_format(elapsed, sizeof elapsed, UI_RUN_ELAPSED,
                                  (int)((app_now_ms() - g_job.run_started_ms) / 1000));
                        cui_text_ex(ui, elapsed,
                                    &(cui_text_opts){ .size = 12.0f, .color = CUI_COLOR_TEXT_MUTED });
                    }
                    if (cui_button(ui, T(a, UI_RUN_STOP), .size = CUI_SIZE_SM,
                                   .variant = CUI_BUTTON_DANGER))
                        job_stop(a);
                }
                cui_spacer(ui);
                cui_checkbox(ui, T(a, UI_OUTPUT_AUTOSCROLL), &a->session.output_autoscroll);
                if (cui_button(ui, T(a, UI_OUTPUT_CLEAR), .size = CUI_SIZE_SM))
                    job_clear_output(a);
            }
            if (a->ui.bottom_tab == 0 && build_text) {
                /* 诊断速览条：file:line:col 行可点击跳转（5.3），最多展示 6 条。 */
                char lb[512], dp[FC_PATH_CAP];
                int dl = 0, dc = 1, ds = 0, found = 0, more = 0;
                const char *lp = build_text;
                while (*lp) {
                    const char *nl = strchr(lp, '\n');
                    size_t len = nl ? (size_t)(nl - lp) : strlen(lp);
                    if (len >= sizeof lb) len = sizeof lb - 1;
                    memcpy(lb, lp, len);
                    lb[len] = 0;
                    if (parse_diag(lb, dp, sizeof dp, &dl, &dc, &ds)) {
                        found++;
                        if (found <= 6) {
                            char label[256];
                            snprintf(label, sizeof label, "%s", lb);
                            if (cui_list_item_ex(ui, label, &(cui_list_item_opts){
                                    .icon = ds == 1 ? CUI_ICON_CIRCLE_ALERT :
                                                ds == 2 ? CUI_ICON_TRIANGLE_ALERT
                                                        : CUI_ICON_INFO }))
                                diag_jump(a, dp, dl, dc);
                        } else more++;
                    }
                    if (!nl) break;
                    lp = nl + 1;
                }
                if (more) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_DIAG_MORE, more);
                    cui_muted(ui, buf);
                }
                cui_textarea(ui, "build-output", (char *)build_text, FC_OUTPUT_CAP,
                             .read_only = true, .height = -1);
                job_autoscroll(ui, a, "build-output");
            } else if (a->ui.bottom_tab == 1 && run_text) {
                cui_textarea(ui, "run-output", (char *)run_text, FC_OUTPUT_CAP,
                             .read_only = true, .height = -1);
                job_autoscroll(ui, a, "run-output");
                /* stdin 输入行：仅运行阶段可用；回车或点发送入队一行。 */
                int can_send = g_job.active && g_job.phase == JOB_RUNNING;
                cui_row(ui, .width = CUI_FILL, .gap = 6) {
                    int in_st = cui_input(ui, "run-stdin", a->ui.run_input, sizeof a->ui.run_input,
                                          .width = CUI_FILL, .disabled = !can_send,
                                          .placeholder = T(a, UI_RUN_INPUT_HINT));
                    if (can_send && ((in_st & CUI_SUBMITTED) ||
                                     cui_button(ui, T(a, UI_RUN_SEND), .size = CUI_SIZE_SM,
                                                .disabled = !a->ui.run_input[0])))
                        job_send_input(a);
                }
            } else cui_muted(ui, T(a, UI_NO_ACTIVE_FILE));
        }
    }
}

static void draw_project_panel(cui_ctx *ui, app_state *a) {
    cui_column(ui, .id = "project-panel", .pad = 8, .gap = 6,
               .width = CUI_FILL, .height = CUI_FILL, .bg = CUI_COLOR_SURFACE) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
            cui_label(ui, T(a, UI_EXPLORER));
            cui_spacer(ui);
            if (a->session.workspace[0] &&
                cui_icon_button(ui, CUI_ICON_REFRESH_CW, .tooltip = T(a, UI_REFRESH_WORKSPACE)))
                refresh_workspace(a);
            if (cui_icon_button(ui, CUI_ICON_X, .tooltip = T(a, UI_HIDE_PROJECT_PANEL)))
                a->ui.project_panel_visible = false;
        }
        cui_separator(ui);
        if (a->session.workspace[0]) {
            if (cui_list_item_ex(ui, base_name(a->session.workspace), &(cui_list_item_opts){
                    .icon = a->ws.ws_root_collapsed ? CUI_ICON_FOLDER : CUI_ICON_FOLDER_OPEN }))
                a->ws.ws_root_collapsed = !a->ws.ws_root_collapsed;
            workspace_root_menu(ui, a);
            /* 菜单里的“关闭文件夹”可能已清空工作区并关闭全部标签。 */
            if (a->session.workspace[0] && !a->ws.ws_root_collapsed)
                draw_workspace_tree(ui, a);
        } else {
            cui_muted(ui, T(a, UI_NO_FOLDER));
            if (cui_button(ui, T(a, UI_OPEN_FOLDER_ACTION), .size = CUI_SIZE_SM)) open_folder(a);
            cui_secondary(ui, T(a, UI_OPEN_FOLDER_HINT));
        }
    }
}

/* === P3：draw_frame 分层外提 ===
   以下各段从 draw_frame 体内原样搬移：绘制调用顺序与 CUI 作用域相对关系
   保持不变（0077 约束），段内仍直接引用全局 state/app。
   菜单与工具条的动作已在统一改造中全部走 perform_action 单路径。 */

typedef struct {
    char hint_new[32], hint_open[32], hint_open_folder[32], hint_save[32],
         hint_close[32], hint_output[32], hint_zoom_in[32], hint_zoom_out[32],
         hint_zoom_reset[32], hint_tab_next[32], hint_tab_prev[32];
} fc_action_hints;

static void build_action_hints(fc_action_hints *h) {
    const char *primary = CUI_MOD_PRIMARY == CUI_MOD_SUPER ? "Cmd" : "Ctrl";
    snprintf(h->hint_new, sizeof h->hint_new, "%s N", primary);
    snprintf(h->hint_open, sizeof h->hint_open, "%s O", primary);
    snprintf(h->hint_open_folder, sizeof h->hint_open_folder, "%s Shift O", primary);
    snprintf(h->hint_save, sizeof h->hint_save, "%s S", primary);
    snprintf(h->hint_close, sizeof h->hint_close, "%s W", primary);
    snprintf(h->hint_output, sizeof h->hint_output, "%s J", primary);
    snprintf(h->hint_zoom_in, sizeof h->hint_zoom_in, "%s =", primary);
    snprintf(h->hint_zoom_out, sizeof h->hint_zoom_out, "%s -", primary);
    snprintf(h->hint_zoom_reset, sizeof h->hint_zoom_reset, "%s 0", primary);
    snprintf(h->hint_tab_next, sizeof h->hint_tab_next, "%s PageDown", primary);
    snprintf(h->hint_tab_prev, sizeof h->hint_tab_prev, "%s PageUp", primary);
}

/* 0106：文件菜单"最近打开"子菜单。CUI 无原生子菜单，改用浮层套浮层：
   子浮层锚定父菜单体内的触发行，故只在父菜单打开时构建。 */
#define FC_RECENT_SUBMENU_ID "file-recent-submenu"
typedef struct { uint64_t left_frame; int hold; bool open; } fc_recent_submenu_state;

/* 子浮层内的条目同样参与"指针是否还在最近打开区"的判定；0114 补键盘通道：
   条目自身处于键高亮也算 inside，键盘导航期间子层因此续命。 */
static bool recent_submenu_item(cui_ctx *ui, const char *label, bool disabled, bool *inside) {
    bool clicked = cui_menu_item(ui, label, .disabled = disabled);
    *inside = *inside || clicked || cui_last_hovered(ui) || cui_kbd_highlighted(ui, label);
    return clicked;
}

static void draw_recent_submenu(cui_ctx *ui, uint64_t frame, fc_recent_submenu_state *sub,
                                bool trigger_inside) {
    bool inside = trigger_inside;
    if (recent_submenu_item(ui, T(&state, UI_CLEAR_RECENT), false, &inside)) {
        state.prefs.preferences.recent_count = 0;
        persist_preferences(&state);
        welcome_refresh_branches(&state);
        cui_popover_close(ui, FC_RECENT_SUBMENU_ID);
        sub->open = false; sub->hold = 0; sub->left_frame = 0;
    }
    if (!state.prefs.preferences.recent_count)
        recent_submenu_item(ui, T(&state, UI_NO_RECENT), true, &inside);
    for (int i = 0; i < state.prefs.preferences.recent_count; i++) {
        const char *recent = state.prefs.preferences.recent_folders[i];
        /* 菜单项无 tooltip，整行显示全路径保证可辨。 */
        if (recent_submenu_item(ui, recent, false, &inside)) {
            cui_popover_close(ui, FC_RECENT_SUBMENU_ID);
            sub->open = false; sub->hold = 0; sub->left_frame = 0;
            open_workspace(&state, recent);
        }
    }
    if (inside) sub->left_frame = 0;
    else if (!sub->left_frame) sub->left_frame = frame;
}

/* 0127（0009 阶段0）：菜单内容声明表。渲染走 fc_chrome_draw_menu_bar 通用循环；
   谓词入参 const void*（宿主转回 app_state*），每帧求值，立即模式语义不变。
   文案仍经 T()/fc_text 活动语言取键表。 */
static bool menu_p_no_tab(const void *a) { return !current((app_state *)a); }
static bool menu_p_reload_off(const void *a) {
    editor_tab *t = current((app_state *)a);
    return !t || !t->doc.has_path;
}
static bool menu_p_no_workspace(const void *a) {
    return !((const app_state *)a)->session.workspace[0];
}
static bool menu_p_no_undo(const void *a) {
    const app_state *s = (const app_state *)a;
    return !current((app_state *)a) || !s->ui.editor_can_undo;
}
static bool menu_p_no_redo(const void *a) {
    const app_state *s = (const app_state *)a;
    return !current((app_state *)a) || !s->ui.editor_can_redo;
}
static bool menu_p_project_mode(const void *a) {
    return ((const app_state *)a)->session.project_mode;
}
static bool menu_p_compile_off(const void *a) {
    const app_state *s = (const app_state *)a;
    return !s->session.project_mode && !current((app_state *)a);
}
static bool menu_p_not_debugging(const void *a) { (void)a; return !fc_dbgui_alive(); }
static bool menu_p_zoom_max(const void *a) { return ((const app_state *)a)->ui.text_zoom_step >= 11; }
static bool menu_p_zoom_min(const void *a) { return ((const app_state *)a)->ui.text_zoom_step <= -3; }
static bool menu_p_wrap_on(const void *a) { return wrap_active((app_state *)a) != 0; }
static bool menu_p_panel_visible(const void *a) {
    return ((const app_state *)a)->ui.project_panel_visible;
}
static bool menu_p_tab_md(const void *a) {
    editor_tab *t = current((app_state *)a);
    return t && t->doc.language == FC_MD;
}
static bool menu_p_md_on(const void *a) {
    editor_tab *t = current((app_state *)a);
    return t && t->md_preview;
}
static bool menu_p_output(const void *a) { return ((const app_state *)a)->ui.bottom_visible; }
static bool menu_p_term_on(const void *a) {
    const app_state *s = (const app_state *)a;
    return s->ui.bottom_visible && s->ui.bottom_tab == 3;
}
static bool menu_p_git_log_on(const void *a) {
    const app_state *s = (const app_state *)a;
    return s->ui.bottom_visible && s->ui.bottom_tab == 4;
}
static bool menu_p_repo(const void *a) { return ((const app_state *)a)->git.git_state.is_repo; }
static bool menu_p_not_repo(const void *a) { return !menu_p_repo(a); }
static bool menu_p_stage_off(const void *a) {
    const app_state *s = (const app_state *)a;
    return !s->git.git_state.is_repo || !s->git.git_state.file_count;
}
static bool menu_p_sync_off(const void *a) {
    const app_state *s = (const app_state *)a;
    return !s->git.git_state.is_repo || s->dlg.git_op_job;
}
static bool menu_p_dev(const void *a) { return ((const app_state *)a)->prefs.preferences.dev_mode; }
static bool menu_p_always(const void *a) { (void)a; return true; }
static bool menu_p_level(const void *a, int want) {
    return ((const app_state *)a)->prefs.preferences.log_level == want;
}
static bool menu_p_level_0(const void *a) { return menu_p_level(a, 0); }
static bool menu_p_level_1(const void *a) { return menu_p_level(a, 1); }
static bool menu_p_level_2(const void *a) { return menu_p_level(a, 2); }
static bool menu_p_level_3(const void *a) { return menu_p_level(a, 3); }

static const fc_menu_item_def menu_items_file[] = {
    { .label_key = UI_NEW, .action = FC_ACTION_NEW_C, .hint_slot = FC_HINT_NEW },
    { .label_key = UI_OPEN_FILE, .action = FC_ACTION_OPEN_FILE, .hint_slot = FC_HINT_OPEN,
      .separator_before = true },
    { .label_key = UI_OPEN_FOLDER, .action = FC_ACTION_OPEN_FOLDER, .hint_slot = FC_HINT_OPEN_FOLDER },
    { .label_key = UI_SAVE, .action = FC_ACTION_SAVE, .hint_slot = FC_HINT_SAVE,
      .separator_before = true },
    { .label_key = UI_SAVE_ALL_MENU, .action = FC_ACTION_SAVE_ALL },
    { .label_key = UI_RELOAD_FROM_DISK, .action = FC_ACTION_RELOAD, .disabled = menu_p_reload_off,
      .separator_before = true },
    { .label_key = UI_CLOSE_TAB, .action = FC_ACTION_CLOSE_TAB, .hint_slot = FC_HINT_CLOSE,
      .separator_before = true },
    { .label_key = UI_CLOSE_ALL_MENU, .action = FC_ACTION_CLOSE_ALL },
    { .label_key = UI_CLOSE_FOLDER, .action = FC_ACTION_CLOSE_FOLDER, .disabled = menu_p_no_workspace },
    /* 0083 S3：最近项目直开工作区（open_workspace 单入口）；0106：悬停展开子菜单，
       避免条目把"退出"挤出菜单可视区。特殊项，渲染见 menu_special_recent。 */
    { .label_key = UI_RECENT_PROJECTS, .kind = FC_MENU_SPECIAL, .separator_before = true },
    { .label_key = UI_EXIT, .action = FC_ACTION_EXIT, .separator_before = true },
};
static const fc_menu_item_def menu_items_edit[] = {
    { .label_key = UI_CTX_UNDO, .action = FC_ACTION_EDIT_UNDO, .mod_hint = "Z", .disabled = menu_p_no_undo },
    { .label_key = UI_CTX_REDO, .action = FC_ACTION_EDIT_REDO, .mod_hint = "\xE2\x87\xA7Z", .disabled = menu_p_no_redo },
    { .label_key = UI_CTX_CUT, .action = FC_ACTION_EDIT_CUT, .mod_hint = "X", .disabled = menu_p_no_tab,
      .separator_before = true },
    { .label_key = UI_CTX_COPY, .action = FC_ACTION_EDIT_COPY, .mod_hint = "C", .disabled = menu_p_no_tab },
    { .label_key = UI_CTX_PASTE, .action = FC_ACTION_EDIT_PASTE, .mod_hint = "V", .disabled = menu_p_no_tab },
    { .label_key = UI_CTX_PASTE_PLAIN, .action = FC_ACTION_EDIT_PASTE_PLAIN, .mod_hint = "Shift V",
      .disabled = menu_p_no_tab },
    { .label_key = UI_CTX_SELECT_ALL, .action = FC_ACTION_EDIT_SELECT_ALL, .mod_hint = "A",
      .disabled = menu_p_no_tab },
    { .label_key = UI_CTX_FIND, .action = FC_ACTION_EDIT_FIND, .mod_hint = "F", .disabled = menu_p_no_tab,
      .separator_before = true },
};
static const fc_menu_item_def menu_items_view[] = {
    { .label_key = UI_SHOW_PROJECT_PANEL, .label_key_alt = UI_HIDE_PROJECT_PANEL,
      .alt_pred = menu_p_panel_visible, .action = FC_ACTION_TOGGLE_PROJECT_PANEL },
    { .label_key = UI_NEXT_TAB, .action = FC_ACTION_TAB_NEXT, .hint_slot = FC_HINT_TAB_NEXT,
      .separator_before = true },
    { .label_key = UI_PREV_TAB, .action = FC_ACTION_TAB_PREV, .hint_slot = FC_HINT_TAB_PREV },
    { .label_key = UI_ZOOM_IN, .action = FC_ACTION_ZOOM_IN, .hint_slot = FC_HINT_ZOOM_IN,
      .disabled = menu_p_zoom_max, .separator_before = true },
    { .label_key = UI_ZOOM_OUT, .action = FC_ACTION_ZOOM_OUT, .hint_slot = FC_HINT_ZOOM_OUT,
      .disabled = menu_p_zoom_min },
    { .label_key = UI_ZOOM_RESET, .action = FC_ACTION_ZOOM_RESET, .hint_slot = FC_HINT_ZOOM_RESET },
    { .label_key = UI_SOFT_WRAP_LABEL, .action = FC_ACTION_TOGGLE_SOFT_WRAP, .checked = menu_p_wrap_on,
      .separator_before = true },
    { .label_key = UI_MD_PREVIEW, .action = FC_ACTION_TOGGLE_MD_PREVIEW, .checked = menu_p_md_on,
      .visible = menu_p_tab_md },
};
static const fc_menu_item_def menu_items_run[] = {
    { .label_key = UI_COMPILE, .action = FC_ACTION_COMPILE, .shortcut = "F9", .disabled = menu_p_compile_off },
    { .label_key = UI_BUILD_RUN, .label_key_alt = UI_BUILD_PROJECT, .alt_pred = menu_p_project_mode,
      .action = FC_ACTION_BUILD_RUN, .shortcut = "F5" },
    { .label_key = UI_DEBUG_START, .action = FC_ACTION_DEBUG_START, .separator_before = true },
    { .label_key = UI_DEBUG_CONTINUE, .action = FC_ACTION_DEBUG_CONTINUE, .shortcut = "F8",
      .disabled = menu_p_not_debugging },
    { .label_key = UI_DEBUG_STEP_OVER, .action = FC_ACTION_DEBUG_STEP_OVER, .shortcut = "F10",
      .disabled = menu_p_not_debugging },
    { .label_key = UI_DEBUG_STEP_INTO, .action = FC_ACTION_DEBUG_STEP_INTO, .shortcut = "F11",
      .disabled = menu_p_not_debugging },
    { .label_key = UI_DEBUG_STOP_SESS, .action = FC_ACTION_DEBUG_STOP, .shortcut = "Shift+F5",
      .disabled = menu_p_not_debugging },
    { .label_key = UI_SHOW_OUTPUT, .label_key_alt = UI_HIDE_OUTPUT, .alt_pred = menu_p_output,
      .checked = menu_p_output, .action = FC_ACTION_TOGGLE_OUTPUT, .hint_slot = FC_HINT_OUTPUT,
      .separator_before = true },
    /* 0123：内嵌终端。勾选态即标签可见态。 */
    { .label_key = UI_TERM_TAB, .action = FC_ACTION_TERM, .shortcut = "Alt+T", .checked = menu_p_term_on,
      .separator_before = true },
};
static const fc_menu_item_def menu_items_git[] = {
    { .label_key = UI_GIT_PANEL, .action = FC_ACTION_GIT_PANEL, .disabled = menu_p_not_repo },
    { .label_key = UI_GIT_LOG_PANEL, .action = FC_ACTION_GIT_LOG, .disabled = menu_p_not_repo,
      .checked = menu_p_git_log_on },
    { .label_key = UI_GIT_INIT_REPO, .action = FC_ACTION_GIT_INIT, .disabled = menu_p_repo,
      .separator_before = true },
    { .label_key = UI_GIT_STAGE_ALL, .action = FC_ACTION_GIT_STAGE_ALL, .disabled = menu_p_stage_off },
    { .label_key = UI_GIT_PUSH, .action = FC_ACTION_GIT_PUSH, .disabled = menu_p_sync_off },
    { .label_key = UI_GIT_PULL, .action = FC_ACTION_GIT_PULL, .disabled = menu_p_sync_off },
};
static const fc_menu_item_def menu_items_tools[] = {
    { .label_key = UI_OPTIONS, .action = FC_ACTION_OPTIONS },
};
static const fc_menu_item_def menu_items_help[] = {
    { .label_key = UI_ABOUT, .action = FC_ACTION_ABOUT },
    { .label_key = UI_LOG_LEVEL, .disabled = menu_p_always, .visible = menu_p_dev,
      .separator_before = true },
    { .label_key = UI_LEVEL_ERROR, .action = FC_ACTION_LOG_ERROR, .checked = menu_p_level_0,
      .visible = menu_p_dev },
    { .label_key = UI_LEVEL_WARN, .action = FC_ACTION_LOG_WARN, .checked = menu_p_level_1,
      .visible = menu_p_dev },
    { .label_key = UI_LEVEL_INFO, .action = FC_ACTION_LOG_INFO, .checked = menu_p_level_2,
      .visible = menu_p_dev },
    { .label_key = UI_LEVEL_DEBUG, .action = FC_ACTION_LOG_DEBUG, .checked = menu_p_level_3,
      .visible = menu_p_dev },
    { .label_key = UI_OPEN_LOG_FOLDER, .action = FC_ACTION_OPEN_LOG, .visible = menu_p_dev },
    { .label_key = UI_DEV_DISABLE, .action = FC_ACTION_DEV_DISABLE, .visible = menu_p_dev },
};
#define FC_MENU_COUNT(arr) (int)(sizeof arr / sizeof arr[0])
static const fc_menu_def fc_menus[] = {
    { UI_FILE, menu_items_file, FC_MENU_COUNT(menu_items_file) },
    { UI_EDIT_MENU, menu_items_edit, FC_MENU_COUNT(menu_items_edit) },
    { UI_VIEW, menu_items_view, FC_MENU_COUNT(menu_items_view) },
    { UI_RUN_MENU, menu_items_run, FC_MENU_COUNT(menu_items_run) },
    { UI_GIT_MENU, menu_items_git, FC_MENU_COUNT(menu_items_git) },
    { UI_TOOLS_MENU, menu_items_tools, FC_MENU_COUNT(menu_items_tools) },
    { UI_HELP, menu_items_help, FC_MENU_COUNT(menu_items_help) },
};

/* 0106：文件菜单"最近打开"子菜单（special 项）。CUI 无原生子菜单，浮层套浮层：
   子浮层锚定父菜单体内的触发行，故只在父菜单打开时构建。
   0114：子层打开期间键事件定向——Enter 先 take 挡住父层触发行（否则走 menu_item
   选中路径把整个菜单关掉），到子层块内再 post 回放给高亮条目；Esc/Left 收子层
   而父菜单保持打开。0106 尾帧回写：菜单体在动画尾帧仍会重建，以浮层槽的可见态
   回写内部展开态，否则下次展开文件菜单会不经悬停直接弹出。 */
static void menu_special_recent(cui_ctx *ui, const void *app, const fc_menu_item_def *item) {
    (void)app; (void)item;
    fc_recent_submenu_state *sub = cui_state(
        ui, cui_make_id(ui, FC_RECENT_SUBMENU_ID), sizeof *sub);
    cui_push_id(ui, FC_RECENT_SUBMENU_ID);
    bool body_live = cui_popover_is_open(ui, "body");
    cui_pop_id(ui);
    if (sub->open && !body_live) { sub->open = false; sub->hold = 0; sub->left_frame = 0; }
    uint64_t now = cui_frame_count(ui);
    bool body_open = sub->open && body_live;
    bool took_enter = false;
    if (body_open) {
        if (cui_key_pressed(ui, CUI_KEY_ESCAPE) || cui_key_pressed(ui, CUI_KEY_LEFT)) {
            cui_key_take(ui, CUI_KEY_ESCAPE);
            cui_key_take(ui, CUI_KEY_LEFT);
            /* 关 "body" 槽须进 FC_RECENT_SUBMENU_ID 作用域，
               裸用 FC_RECENT_SUBMENU_ID 字符串会解析成另一个槽。 */
            cui_push_id(ui, FC_RECENT_SUBMENU_ID);
            cui_popover_close(ui, "body");
            cui_pop_id(ui);
            sub->open = false; sub->hold = 0; sub->left_frame = 0;
        } else if (cui_key_pressed(ui, CUI_KEY_ENTER)) {
            cui_key_take(ui, CUI_KEY_ENTER);
            took_enter = true;
        }
    }
    bool on_trigger = cui_menu_item(ui, T(&state, UI_RECENT_PROJECTS)) ||
                      cui_last_hovered(ui) ||
                      cui_kbd_highlighted(ui, T(&state, UI_RECENT_PROJECTS));
    bool kbd_opened = false;
    if (on_trigger) {
        sub->hold++;
        if (sub->hold >= 2 && !sub->open) {
            sub->open = true;
            /* 0114：键盘通道打开的子层要在 open 之后补 prime——
               popup_set 开层时会把 nav 重置为无高亮非键盘态，
               不 prime 则子层条目既不亮也吃不到 Enter/方向键。 */
            kbd_opened = cui_kbd_highlighted(ui, T(&state, UI_RECENT_PROJECTS));
        }
    } else {
        sub->hold = 0;
        /* 指针已离开触发行：子菜单只靠浮层内的悬停续命，收起后不再自动弹回。 */
        if (sub->open && sub->left_frame && now - sub->left_frame >= 2) sub->open = false;
    }
    if (sub->open) {
        cui_push_id(ui, FC_RECENT_SUBMENU_ID);
        cui_popover_open(ui, "body");   /* 先建浮层槽，begin 才会绘制 */
        if (kbd_opened) cui_popover_key_prime(ui, "body");
        if (cui_popover_begin(ui, "body",
                              &(cui_popover_opts){ .placement = CUI_PLACE_RIGHT_START,
                                                  .width = 320, .pad = 6, .gap = 2,
                                                  .menu = true })) {
            if (took_enter) cui_key_post(ui, CUI_KEY_ENTER);
            draw_recent_submenu(ui, now, sub, on_trigger);
            cui_popover_end(ui);
        }
        cui_pop_id(ui);
    }
}

static const fc_action_hints *g_menu_hints; /* 帧内有效：draw_menubar 每帧先写入 */
static const char *menu_hint_text(const void *app, int slot) {
    (void)app;
    const fc_action_hints *h = g_menu_hints;
    if (!h) return "";
    switch (slot) {
    case FC_HINT_NEW: return h->hint_new;
    case FC_HINT_OPEN: return h->hint_open;
    case FC_HINT_OPEN_FOLDER: return h->hint_open_folder;
    case FC_HINT_SAVE: return h->hint_save;
    case FC_HINT_CLOSE: return h->hint_close;
    case FC_HINT_OUTPUT: return h->hint_output;
    case FC_HINT_ZOOM_IN: return h->hint_zoom_in;
    case FC_HINT_ZOOM_OUT: return h->hint_zoom_out;
    case FC_HINT_ZOOM_RESET: return h->hint_zoom_reset;
    case FC_HINT_TAB_NEXT: return h->hint_tab_next;
    case FC_HINT_TAB_PREV: return h->hint_tab_prev;
    default: return "";
    }
}
static void menu_activate(cui_ctx *ui, const void *app, fc_action action) {
    (void)app;
    perform_action(&state, ui, action);
}

/* 0132：标题条右端工具组，定义在下方，供回调表前向引用。 */
static void fc_caption_tools(cui_ctx *ui, const void *app, float *out_left);
static const fc_chrome_host g_menu_host = { &state, menu_hint_text, menu_special_recent,
                                            menu_activate, fc_caption_tools };
static bool g_native_menubar; /* 0129：macOS 系统菜单栏桥接装好后跳过窗内菜单栏 */

static void native_menubar_rebuild(void) {
#if defined(__APPLE__) && !defined(CUI_NO_APP)
    if (g_native_menubar) fc_chrome_macos_rebuild();
    else fc_chrome_macos_preflight();   /* 欢迎阶段：CUI 最小菜单已实现，标题即时改名 */
#endif
}

#if defined(__APPLE__) && !defined(CUI_NO_APP)
/* 0129（0009 阶段1）：原生菜单命中动作走 shortcuts.pending 单通道回投帧循环，
   不在 AppKit 回调里直接 perform_action（非帧上下文）。 */
static void menu_queue_action(fc_action a) {
    if (state.session.shortcuts.pending == FC_ACTION_NONE) state.session.shortcuts.pending = a;
}
static int menu_recent_count(void) { return state.prefs.preferences.recent_count; }
static const char *menu_recent_get(int i) { return state.prefs.preferences.recent_folders[i]; }
static void menu_recent_open(const char *path) { open_workspace(&state, path); }
static void menu_recent_clear(void) {
    state.prefs.preferences.recent_count = 0;
    persist_preferences(&state);
    welcome_refresh_branches(&state);
}
static const fc_chrome_macos_hooks g_mac_hooks = {
    menu_queue_action, menu_recent_count, menu_recent_get, menu_recent_open, menu_recent_clear,
};
#endif

static void draw_menubar(cui_ctx *ui, const fc_action_hints *h) {
    g_menu_hints = h;
    fc_chrome_draw_menu_bar(ui, &g_menu_host, fc_menus, FC_MENU_COUNT(fc_menus));
}

static void draw_toolbar(cui_ctx *ui, const fc_action_hints *h) {
        cui_toolbar(ui, "toolbar", .style = CUI_TOOLBAR_PLAIN) {
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_PLUS, .tooltip = T(&state, UI_NEW), .shortcut = h->hint_new))
                    perform_action(&state, ui, FC_ACTION_NEW_C);
                if (cui_toolbar_button(ui, CUI_ICON_FILE, .tooltip = T(&state, UI_OPEN_FILE), .shortcut = h->hint_open)) perform_action(&state, ui, FC_ACTION_OPEN_FILE);
                if (cui_toolbar_button(ui, CUI_ICON_FOLDER, .tooltip = T(&state, UI_OPEN_FOLDER), .shortcut = h->hint_open_folder)) perform_action(&state, ui, FC_ACTION_OPEN_FOLDER);
                if (cui_toolbar_button(ui, CUI_ICON_SAVE, .tooltip = T(&state, UI_SAVE), .shortcut = h->hint_save,
                                       .disabled = !current(&state))) perform_action(&state, ui, FC_ACTION_SAVE);
            }
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_CHECK,
                                       .tooltip = T(&state, UI_COMPILE), .shortcut = "F9",
                                       .disabled = !state.session.project_mode && !current(&state)))
                    perform_action(&state, ui, FC_ACTION_COMPILE);
                if (cui_toolbar_button(ui, CUI_ICON_PLAY,
                                       .tooltip = T(&state, state.session.project_mode ? UI_BUILD_PROJECT : UI_BUILD_RUN),
                                       .shortcut = "F5",
                                       .disabled = !state.session.project_mode && !current(&state)))
                    perform_action(&state, ui, FC_ACTION_BUILD_RUN);
                if (cui_toolbar_button(ui, CUI_ICON_BUG,
                                       .tooltip = T(&state, UI_DEBUG_START)))
                    perform_action(&state, ui, FC_ACTION_DEBUG_START);
                /* 0083 S3：输出钮改走 perform_action 单路径；toggle 态用帧内
                   局部镜像显示，点击回投 TOGGLE_OUTPUT 统一翻转。 */
                bool output_on = state.ui.bottom_visible;
                if (cui_toolbar_button(ui, CUI_ICON_SQUARE_TERMINAL, .tooltip = T(&state, UI_OUTPUT), .shortcut = h->hint_output,
                                       .toggle = &output_on))
                    perform_action(&state, ui, FC_ACTION_TOGGLE_OUTPUT);
            }
            cui_toolbar_group(ui) {
                if (cui_toolbar_button(ui, CUI_ICON_ZOOM_OUT, .tooltip = T(&state, UI_ZOOM_OUT), .shortcut = h->hint_zoom_out,
                                       .disabled = state.ui.text_zoom_step <= -3))
                    perform_action(&state, ui, FC_ACTION_ZOOM_OUT);
                if (cui_toolbar_button(ui, CUI_ICON_ZOOM_IN, .tooltip = T(&state, UI_ZOOM_IN), .shortcut = h->hint_zoom_in,
                                       .disabled = state.ui.text_zoom_step >= 11))
                    perform_action(&state, ui, FC_ACTION_ZOOM_IN);
                if (cui_toolbar_button(ui, CUI_ICON_TYPE, .tooltip = T(&state, UI_ZOOM_RESET), .shortcut = h->hint_zoom_reset))
                    perform_action(&state, ui, FC_ACTION_ZOOM_RESET);
            }
        }
}

/* 0130：顶栏右端面板钮。Lucide 内嵌子集缺 panel-bottom/panel-right 字形
   （子集与 cui.h 宏一一对应，168 枚），三枚统一用矢量原语按 IDEA 样式补画：
   圆角矩形描边＋靠边填充条；命中区是空图标钮本体，图标叠绘于其后不占布局。
   side：0＝左侧栏 1＝底部面板 2＝右侧栏。
   0132：macOS 顶栏与 Windows 自绘标题条共用，解除 APPLE-only 限制。 */
static bool fc_tray_panel_button(cui_ctx *ui, int side, const char *tip, bool on) {
    bool clicked = cui_icon_button(ui, "", .size = CUI_SIZE_SM, .width = CUI_PX(30),
                                   .tooltip = tip, .selected = on);
    cui_rect r = cui_last_rect(ui);
    cui_color col = on ? CUI_COLOR_ACCENT : CUI_COLOR_TEXT_MUTED;
    cui_rect box = { r.x + (r.w - 16.0f) / 2.0f, r.y + (r.h - 13.0f) / 2.0f, 16.0f, 13.0f };
    cui_draw_rect_border(ui, box, CUI_CORNERS(2.0f), CUI_TRANSPARENT, col, 1.4f);
    cui_rect strip;
    if (side == 0)      strip = (cui_rect){ box.x + 1.6f, box.y + 1.6f, 4.6f, box.h - 3.2f };
    else if (side == 1) strip = (cui_rect){ box.x + 1.6f, box.y + box.h - 6.2f, box.w - 3.2f, 4.6f };
    else                strip = (cui_rect){ box.x + box.w - 6.2f, box.y + 1.6f, 4.6f, box.h - 3.2f };
    cui_draw_rect(ui, strip, CUI_CORNERS(1.0f), col);
    return clicked;
}

/* 0132：标题条右端工具组——← → 导航占位（应用尚无回退/前进动作，先绘制不接线）、
   三枚面板开关、分隔线、齿轮设置。macOS 顶栏与 Windows 自绘标题条共用；
   五枚占位/面板钮用 TEXT_MUTED 浅一档，与齿轮默认色区分。
   out_left 非空时回填组最左缘 x（供命中区并集）。 */
static void fc_caption_tools(cui_ctx *ui, const void *app_v, float *out_left) {
    (void)app_v;
    cui_icon_button(ui, CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM, .width = CUI_PX(30),
                    .color = CUI_COLOR_TEXT_MUTED);
    if (out_left) *out_left = cui_last_rect(ui).x;
    cui_icon_button(ui, CUI_ICON_ARROW_RIGHT, .size = CUI_SIZE_SM, .width = CUI_PX(30),
                    .color = CUI_COLOR_TEXT_MUTED);
    bool pl_on = state.ui.project_panel_visible;
    if (fc_tray_panel_button(ui, 0, T(&state, pl_on ? UI_HIDE_PROJECT_PANEL : UI_SHOW_PROJECT_PANEL), pl_on))
        perform_action(&state, ui, FC_ACTION_TOGGLE_PROJECT_PANEL);
    bool pb_on = state.ui.bottom_visible;
    if (fc_tray_panel_button(ui, 1, T(&state, UI_OUTPUT), pb_on))
        perform_action(&state, ui, FC_ACTION_TOGGLE_OUTPUT);
    bool pr_on = state.ui.agent_panel_visible;
    if (fc_tray_panel_button(ui, 2, T(&state, pr_on ? UI_AGENT_CLOSE : UI_AGENT_PANEL), pr_on))
        perform_action(&state, ui, FC_ACTION_TOGGLE_AGENT);
    cui_box(ui, .width = CUI_PX(1), .height = CUI_PX(18), .bg = CUI_COLOR_BORDER);
    if (cui_icon_button(ui, CUI_ICON_SETTINGS, .size = CUI_SIZE_SM, .width = CUI_PX(30),
                        .tooltip = T(&state, UI_OPTIONS)))
        perform_action(&state, ui, FC_ACTION_OPTIONS);
}

static void draw_editor_tab_bar(cui_ctx *ui) {
                /* 0078：无标签时不建标签条行，空态提示区直接顶到工具条下方；
                   有标签时 flush_top 去掉条容器 4pt 顶距。 */
                if (state.session.count > 0)
                cui_row(ui, .id = "editor-tabs", .width = CUI_FILL, .gap = 4,
                        .align = CUI_ALIGN_CENTER) {
                    /* 文档标签条：选中标签与下方编辑器无缝融合（0076）。
                       标题带 "##<id>" 后缀保证同名文件与未保存标签的身份稳定。 */
                    static cui_doc_tab dt[MAX_TABS];
                    static char dt_title[MAX_TABS][FC_PATH_CAP + 16];
                    for (int i = 0; i < state.session.count; i++) {
                        editor_tab *tab = state.session.tabs[i];
                        snprintf(dt_title[i], sizeof dt_title[i], "%s##%u",
                                 tab_name(&state, tab), tab->id);
                        dt[i].title = dt_title[i];
                        dt[i].icon = tab->doc.has_path ? ws_file_icon(base_name(tab->doc.path)) : CUI_ICON_FILE;
                        dt[i].tooltip = tab->doc.has_path ? tab->doc.path : T(&state, UI_UNSAVED_FILE);
                        dt[i].dirty = tab->doc.dirty != 0;
                    }
                    int before_active = state.session.active;  /* 0117（批次 D3）：对比快照 */
                    cui_doc_tabs_result tr = cui_doc_tabs(ui, "doc-tabs", dt, state.session.count,
                                                          &state.session.active,
                                                          .square_corners = true,
                                                          .flush_top = true);
                    if (state.session.active != before_active) {
                        /* 标签条直写 active 无清消息钩子；残留的结果消息
                           （如上一标签的运行结果）会误导新标签的用户。 */
                        state.session.message[0] = 0;
                        state.session.has_result_message = false;
                        state.session.last_message_key = UI_TEXT_COUNT;
                    }
                    if (tr.move_from >= 0 && tr.move_to >= 0) {
                        int from = tr.move_from, to = tr.move_to;
                        editor_tab *m = state.session.tabs[from];
                        if (from < to)
                            memmove(&state.session.tabs[from], &state.session.tabs[from + 1],
                                    (size_t)(to - from) * sizeof *state.session.tabs);
                        else
                            memmove(&state.session.tabs[to + 1], &state.session.tabs[to],
                                    (size_t)(from - to) * sizeof *state.session.tabs);
                        state.session.tabs[to] = m;
                        ws_persist(&state);
                    }
                    if (tr.close >= 0) request_close(&state, tr.close);
                    editor_tab *active_tab = current(&state);
                    if (active_tab && active_tab->doc.language == FC_MD) {
                        if (cui_icon_button(ui, CUI_ICON_EYE,
                                            .selected = active_tab->md_preview,
                                            .tooltip = T(&state, UI_MD_PREVIEW)))
                            perform_action(&state, ui, FC_ACTION_TOGGLE_MD_PREVIEW);
                    }
                }
}

static void draw_main_layout(cui_ctx *ui) {
        /* 0124：面板间距（选项→外观，0..16px）。窄条与内容区用行 gap；
           分屏把手两侧（左工具窗↔编辑区、编辑区↔Agent、工作区↔底部
           面板）用外包容器的单缘 pad 让位，两侧面板底色矩形互不贴边。 */
        const float pgap = (float)state.prefs.preferences.panel_gap;
        cui_row(ui, .id = "main-area", .width = CUI_FILL, .height = CUI_FILL,
                .gap = pgap, .align = CUI_ALIGN_STRETCH) {
            draw_project_entry(ui, &state);
            cui_column(ui, .id = "content-area", .gap = 0,
                       .width = CUI_FILL, .height = CUI_FILL) {
                /* Snapshot before building the layout stack: a rail button click may
                   change panel state while its split is still open. */
                bool show_bottom_panel = state.ui.bottom_visible;
                bool git_in_left_slot = state.ui.git_panel_visible && state.git.git_state.is_repo;
                bool show_left_panel = git_in_left_slot || state.ui.project_panel_visible;
                bool show_agent = state.ui.agent_panel_visible;
                if (show_bottom_panel) {
                    /* IDEA-style vertical split: the three-pane workspace above, the
                       bottom tool window spanning the content width below. */
                    cui_split_begin(ui, "content-v", &state.ui.bottom_ratio,
                                    &(cui_split_opts){ .vertical = true, .min_first = 120,
                                                      .min_second = 140,
                                                      .width = CUI_FILL, .height = CUI_FILL });
                    /* 0124：content-v 两格是分割的 pane 而非兄弟容器，
                       列 gap 管不到，改由两侧单缘 pad 让出间距。 */
                    cui_row_begin(ui, CUI__OPTS(cui_box, .id = "workspace-gap",
                                                .width = CUI_FILL, .height = CUI_FILL,
                                                .pad_bottom = pgap));
                }
                cui_row(ui, .id = "workspace-layout", .width = CUI_FILL, .height = CUI_FILL,
                        .gap = 0, .align = CUI_ALIGN_STRETCH) {
                    bool pane2_gap = false;
                    if (show_left_panel) {
                        cui_split_begin(ui, "main", &state.ui.sidebar_ratio,
                                        &(cui_split_opts){ .min_first = 190, .min_second = 440,
                                                          .width = CUI_FILL, .height = CUI_FILL });
                        cui_row(ui, .id = "left-panel-gap", .width = CUI_FILL,
                                .height = CUI_FILL, .pad_right = pgap) {
                            if (git_in_left_slot) draw_git_changes_panel(ui, &state);
                            else draw_project_panel(ui, &state);
                        }
                        cui_split_next(ui);
                        /* 第二格整体包一层容器让位，编辑区与 Agent 列同享内缩。 */
                        cui_row_begin(ui, CUI__OPTS(cui_box, .id = "main-pane2-gap",
                                                    .width = CUI_FILL, .height = CUI_FILL,
                                                    .pad_left = pgap));
                        pane2_gap = true;
                    }
                    if (show_agent) {
                        /* Right-docked chat pane: the editor column is pane one,
                           the Agent panel pane two of a horizontal split. */
                        cui_split_begin(ui, "agent", &state.ui.agent_ratio,
                                        &(cui_split_opts){ .min_first = 380, .min_second = 280,
                                                          .width = CUI_FILL, .height = CUI_FILL });
                    }
            cui_column(ui, .id = "editor-workspace", .gap = 0,
                       .width = CUI_FILL, .height = CUI_FILL) {
                draw_editor_tab_bar(ui);
                editor_tab *pane_tab = current(&state);
                if (pane_tab && pane_tab->doc.language == FC_MD && pane_tab->md_preview) {
                    /* Markdown tabs pair the live editor with a re-rendered
                       preview pane; the split ratio is session-only. */
                    cui_split(ui, "md-split", &state.ui.md_ratio,
                              .min_first = 260, .min_second = 260,
                              .width = CUI_FILL, .height = CUI_FILL) {
                        draw_editor(ui, &state, pane_tab);
                        cui_split_next(ui);
                        draw_md_preview(ui, &state, pane_tab);
                    }
                } else if (pane_tab) draw_editor(ui, &state, pane_tab);
                else draw_empty_editor(ui, &state);
            }
                    if (show_agent) {
                        cui_split_next(ui);
                        cui_row(ui, .id = "agent-panel-gap", .width = CUI_FILL,
                                .height = CUI_FILL, .pad_left = pgap)
                            draw_agent_panel(ui, &state);
                        cui_split_end(ui);
                    }
                    if (pane2_gap) cui_box_end(ui);
                    if (show_left_panel) cui_split_end(ui);
                }
                /* 底部工具窗口：content-v 分割的第二格，横跨内容宽度，
                   左侧窄条仍一路延伸到状态栏。 */
                if (show_bottom_panel) {
                    cui_box_end(ui);
                    cui_split_next(ui);
                    cui_row(ui, .id = "bottom-panel-gap", .width = CUI_FILL,
                            .height = CUI_FILL, .pad_top = pgap)
                        draw_bottom_panel(ui, &state, current(&state));
                    cui_split_end(ui);
                }
            }
            }
}

static void draw_status_bar(cui_ctx *ui) {
        /* Full-width status bar: the narrow project stripe above it runs down
           to its top edge, so the left rail stays continuous to the bottom. */
        cui_status_bar(ui, "statusbar") {
            editor_tab *tab = current(&state);
            if (state.session.project_mode) {
                cui_status_bar_text(ui, base_name(state.session.workspace));
                if (state.session.project_exec.configure_exit >= 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_CONFIGURE_STATUS,
                              state.session.project_exec.configure_exit);
                    cui_status_bar_text(ui, buf);
                }
                if (state.session.project_exec.build_exit >= 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_BUILD_STATUS,
                              state.session.project_exec.build_exit);
                    cui_status_bar_text(ui, buf);
                }
                if (state.session.project_exec.run_exit >= 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_RUN_STATUS,
                              state.session.project_exec.run_exit);
                    cui_status_bar_text(ui, buf);
                }
            } else if (tab) {
                cui_status_bar_text(ui, tab_name(&state, tab));
                const char *lang_label = tab->doc.language == FC_C ? "C" :
                    tab->doc.language == FC_CPP ? "C++" :
                    tab->doc.language == FC_HEADER ? "Header" : "Text";
                cui_status_bar_text(ui, lang_label);
                if (state.ui.editor_line > 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_CURSOR_POS,
                              state.ui.editor_line, state.ui.editor_column);
                    cui_status_bar_text(ui, buf);
                }
                cui_status_bar_text(ui, tab->doc.encoding == FC_ENC_GBK ? "GBK" : "UTF-8");
                cui_status_bar_text(ui, tab->doc.eol == FC_EOL_CRLF ? "CRLF" : "LF");
                {   /* indent widget (OpenIDEA): shows the mode, click for quick choices */
                    char ind[48];
                    fc_format(ind, sizeof ind,
                              state.prefs.preferences.use_tabs ? UI_INDENT_TAB
                                                         : UI_INDENT_SPACES,
                              state.prefs.preferences.tab_size);
                    cui_menu(ui, ind, .variant = CUI_BUTTON_GHOST) {
                        const int presets[] = { 2, 4, 8 };
                        for (int i = 0; i < 3; i++) {
                            char b[48];
                            fc_format(b, sizeof b, UI_INDENT_SPACES, presets[i]);
                            if (cui_menu_item(ui, b, .checked = !state.prefs.preferences.use_tabs &&
                                                      state.prefs.preferences.tab_size == presets[i])) {
                                state.prefs.preferences.use_tabs = 0;
                                state.prefs.preferences.tab_size = presets[i];
                                persist_preferences(&state);
                            }
                        }
                        bool ut = state.prefs.preferences.use_tabs != 0;
                        if (cui_menu_item(ui, T(&state, UI_USE_TABS_LABEL), .checked = ut)) {
                            state.prefs.preferences.use_tabs = !ut;
                            persist_preferences(&state);
                        }
                        cui_menu_separator(ui);
                        if (cui_menu_item(ui, T(&state, UI_INDENT_CONFIGURE))) {
                            open_options(&state);
                            options_goto(&state, 2);   /* 0105 S1：走历史入口，分组同步展开 */
                        }
                    }
                }
                if (tab->execution.compile_exit >= 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_COMPILE_STATUS, tab->execution.compile_exit);
                    cui_status_bar_text(ui, buf);
                }
                if (tab->execution.run_exit >= 0) {
                    char buf[64];
                    fc_format(buf, sizeof buf, UI_RUN_STATUS, tab->execution.run_exit);
                    cui_status_bar_text(ui, buf);
                }
            } else cui_status_bar_text(ui, T(&state, UI_NO_FILE));
            if (state.git.git_state.is_repo && state.git.git_state.file_count > 0) {
                char buf[64];
                snprintf(buf, sizeof buf, "%s*", state.git.git_state.branch);
                cui_status_bar_text(ui, buf);
            }
            cui_status_bar_spacer(ui);
            if (state.session.message[0]) cui_status_bar_text(ui, state.session.message);
        }
}

static void draw_clone_dialog(cui_ctx *ui) {
        if (state.dlg.clone_job) {
            int pct = 0;
            char cerr[512] = "";
            int st = fc_git_clone_poll(state.dlg.clone_job, &pct, NULL, 0, cerr, sizeof cerr);
            if (st) {
                char done_target[FC_PATH_CAP];
                snprintf(done_target, sizeof done_target, "%s", state.dlg.clone_target);
                fc_git_clone_free(state.dlg.clone_job);
                state.dlg.clone_job = NULL;
                state.dlg.clone_cancelling = false;
                if (st == 3) {
                    state.dlg.open[FC_DIALOG_CLONE] = false; /* 反悔：目录已清理，直接收场 */
                    state.dlg.clone_status[0] = 0;
                } else if (state.dlg.open[FC_DIALOG_CLONE]) {
                    if (st == 1) {
                        state.dlg.open[FC_DIALOG_CLONE] = false;
                        open_workspace(&state, done_target);
                    } else {
                        snprintf(state.dlg.clone_status, sizeof state.dlg.clone_status, "%s: %s",
                                 T(&state, UI_CLONE_FAILED), cerr);
                    }
                }
            }
        }
        cui_dialog(ui, T(&state, UI_CLONE_REPO), &state.dlg.open[FC_DIALOG_CLONE], .width = 560) {
            cui_column(ui, .gap = 8, .width = CUI_FILL) {
                cui_label(ui, T(&state, UI_CLONE_URL));
                cui_input(ui, "clone-url", state.dlg.clone_url, sizeof state.dlg.clone_url,
                          .width = CUI_FILL,
                          .placeholder = "https://github.com/user/repo.git");
                cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
                    cui_label(ui, T(&state, UI_CLONE_TARGET));
                    cui_text_ex(ui, state.dlg.clone_dir, &(cui_text_opts){
                        .size = 13.0f, .color = CUI_COLOR_TEXT_MUTED, .nowrap = true,
                        .width = CUI_FILL });
                    if (cui_button(ui, T(&state, UI_CLONE_PICK), .size = CUI_SIZE_SM)) {
                        char picked[FC_PATH_CAP];
                        if (fc_file_dialog(&(cui_file_dialog_opts){
                                .kind = CUI_FILE_FOLDER, .title = T(&state, UI_CLONE_TARGET)
                            }, picked, sizeof picked)) {
                            size_t length = strlen(picked);
                            while (length > 1 && (picked[length - 1] == '/' ||
                                                  picked[length - 1] == '\\') &&
                                   !(length == 3 && picked[1] == ':')) picked[--length] = 0;
                            snprintf(state.dlg.clone_dir, sizeof state.dlg.clone_dir, "%s", picked);
                            state.dlg.clone_status[0] = 0;
                        }
                    }
                }
                if (state.dlg.clone_job) {
                    int pct = 0;
                    char phase[128] = "";
                    fc_git_clone_poll(state.dlg.clone_job, &pct, phase, sizeof phase, NULL, 0);
                    cui_text_ex(ui, T(&state, UI_CLONE_RUNNING), &(cui_text_opts){
                        .size = 13.0f, .color = CUI_COLOR_TEXT_MUTED, .width = CUI_FILL });
                    cui_progress(ui, (float)pct / 100.0f, .indeterminate = pct <= 0,
                                 .show_value = pct > 0, .label = phase[0] ? phase : NULL,
                                 .width = CUI_FILL);
                }
                if (state.dlg.clone_status[0])
                    cui_text_ex(ui, state.dlg.clone_status, &(cui_text_opts){
                        .size = 13.0f, .color = CUI_COLOR_DANGER, .width = CUI_FILL });
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL), .disabled = state.dlg.clone_job != NULL))
                    state.dlg.open[FC_DIALOG_CLONE] = false;
                if (state.dlg.clone_job &&
                    cui_button(ui, T(&state, state.dlg.clone_cancelling ? UI_CLONE_CANCELLING
                                                                    : UI_CLONE_CANCEL),
                               .variant = CUI_BUTTON_DANGER, .disabled = state.dlg.clone_cancelling)) {
                    fc_git_clone_cancel(state.dlg.clone_job);
                    state.dlg.clone_cancelling = true;
                }
                if (cui_button(ui, T(&state, UI_CLONE_START), .variant = CUI_BUTTON_PRIMARY,
                               .disabled = !state.dlg.clone_url[0] || !state.dlg.clone_dir[0],
                               .loading = state.dlg.clone_job != NULL))
                    welcome_start_clone(&state);
            }
        }
}

static void draw_confirm_dialogs(cui_ctx *ui) {
        cui_dialog(ui, T(&state, UI_CLOSE_TITLE), &state.session.confirm_close,
                   .description = T(&state, UI_CLOSE_DESC)) {
            cui_dialog_footer(ui) {
                int index = state.session.pending_close;
                if (cui_button(ui, T(&state, UI_CANCEL))) state.session.confirm_close = false;
                if (index < 0 || index >= state.session.count) state.session.confirm_close = false;
                else if (cui_button(ui, T(&state, UI_DISCARD), .variant = CUI_BUTTON_DANGER)) {
                    remove_tab(&state, index);
                    state.session.confirm_close = false;
                }
                else if (cui_button(ui, T(&state, UI_SAVE_CLOSE), .variant = CUI_BUTTON_PRIMARY)) {
                    int previously_active = state.session.active;
                    state.session.active = index;
                    if (save_file(&state)) {
                        remove_tab(&state, index);
                        state.session.confirm_close = false;
                    } else state.session.active = previously_active;
                }
            }
        }
        if (!state.session.confirm_close) state.session.pending_close = -1;
        cui_dialog(ui, T(&state, UI_CLOSE_ALL_TITLE), &state.dlg.confirm_close_all,
                   .description = T(&state, UI_CLOSE_ALL_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.confirm_close_all = false;
                if (cui_button(ui, T(&state, UI_DISCARD_ALL_CLOSE), .variant = CUI_BUTTON_DANGER)) {
                    close_all_tabs(&state);
                    state.dlg.confirm_close_all = false;
                }
                if (cui_button(ui, T(&state, UI_SAVE_ALL_CLOSE), .variant = CUI_BUTTON_PRIMARY)) {
                    if (save_all(&state)) {
                        close_all_tabs(&state);
                        state.dlg.confirm_close_all = false;
                    }
                }
            }
        }
        cui_dialog(ui, T(&state, UI_CLOSE_FOLDER_TITLE), &state.dlg.confirm_close_folder,
                   .description = T(&state, UI_CLOSE_FOLDER_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.confirm_close_folder = false;
                if (cui_button(ui, T(&state, UI_DISCARD_ALL_CLOSE), .variant = CUI_BUTTON_DANGER)) {
                    close_all_tabs(&state);
                    close_folder(&state);
                    state.dlg.confirm_close_folder = false;
                }
                if (cui_button(ui, T(&state, UI_SAVE_ALL_CLOSE), .variant = CUI_BUTTON_PRIMARY)) {
                    if (save_all(&state)) {
                        close_all_tabs(&state);
                        close_folder(&state);
                        state.dlg.confirm_close_folder = false;
                    }
                }
            }
        }
        /* 切换工作区前的脏标签处置（8.2）：全部保存或全部放弃后才继续切换，
           未保存内容既不丢，也不会被抄进新项目的 workspace.json（8.3）。 */
        cui_dialog(ui, T(&state, UI_WS_SWITCH_TITLE), &state.dlg.confirm_ws_switch,
                   .description = T(&state, UI_WS_SWITCH_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) {
                    state.dlg.confirm_ws_switch = false;
                    state.dlg.ws_switch_target[0] = 0;
                    state.dlg.ws_switch_post = 0;
                }
                if (cui_button(ui, T(&state, UI_WS_SWITCH_DISCARD), .variant = CUI_BUTTON_DANGER)) {
                    state.dlg.confirm_ws_switch = false;
                    finish_workspace_switch(&state);
                }
                if (cui_button(ui, T(&state, UI_WS_SWITCH_SAVE), .variant = CUI_BUTTON_PRIMARY)) {
                    if (save_all(&state)) {
                        state.dlg.confirm_ws_switch = false;
                        finish_workspace_switch(&state);
                    }
                }
            }
        }
        /* 保存撞上磁盘改动：重新载入或覆盖，不再一闪而过（6.1）。 */
        cui_dialog(ui, T(&state, UI_DISK_CONFLICT_TITLE), &state.dlg.disk_conflict,
                   .description = T(&state, UI_DISK_CONFLICT_DESC)) {
            int index = state.dlg.disk_conflict_tab;
            editor_tab *tab = index >= 0 && index < state.session.count ? state.session.tabs[index] : NULL;
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.disk_conflict = false;
                if (cui_button(ui, T(&state, UI_DISK_KEEP), .variant = CUI_BUTTON_DANGER)) {
                    state.dlg.disk_conflict = false;
                    if (tab && fc_save_over(&tab->doc, tab->doc.path) == FC_OK) {
                        ws_persist(&state);
                        message_text(&state, UI_RESULT_OK);
                    } else if (tab) status(&state, FC_IO);
                }
                if (cui_button(ui, T(&state, UI_DISK_RELOAD), .variant = CUI_BUTTON_PRIMARY)) {
                    state.dlg.disk_conflict = false;
                    if (tab) reload_tab(&state, tab);
                }
            }
        }
        if (!state.dlg.disk_conflict) state.dlg.disk_conflict_tab = -1;
        /* 脏标签确认“从磁盘重新载入”后才丢弃编辑器改动。 */
        cui_dialog(ui, T(&state, UI_RELOAD_TITLE), &state.dlg.confirm_reload,
                   .description = T(&state, UI_RELOAD_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.confirm_reload = false;
                if (cui_button(ui, T(&state, UI_RELOAD_FROM_DISK),
                               .variant = CUI_BUTTON_PRIMARY)) {
                    state.dlg.confirm_reload = false;
                    if (state.dlg.reload_tab_index >= 0 && state.dlg.reload_tab_index < state.session.count)
                        reload_tab(&state, state.session.tabs[state.dlg.reload_tab_index]);
                }
            }
        }
        if (!state.dlg.confirm_reload) state.dlg.reload_tab_index = -1;
        /* 首次向 Git 仓库写 .fangcun/ 时询问是否加入 .gitignore；
           两个选择都记住，右上角关闭视为未决定，下次打开再问。 */
        cui_dialog(ui, T(&state, UI_WS_IGNORE_TITLE), &state.ws.ws_ignore_ask,
                   .description = T(&state, UI_WS_IGNORE_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_WS_IGNORE_KEEP))) {
                    state.ws.ws_ignore_asked = true;
                    state.ws.ws_ignore_ask = false;
                    ws_persist(&state);
                }
                if (cui_button(ui, T(&state, UI_WS_IGNORE_ADD), .variant = CUI_BUTTON_PRIMARY)) {
                    if (fc_ws_update_gitignore(state.session.workspace))
                        FC_LOGI("ws", "added .fangcun/ to %.128s/.gitignore", state.session.workspace);
                    state.ws.ws_ignore_asked = true;
                    state.ws.ws_ignore_ask = false;
                    ws_persist(&state);
                }
            }
        }
}

/* ---- 0083 S1 选项对话框草稿管线（IDEA 语义） ---- */

/* 页内"重新检测"按草稿目录预览扫描：结果只进运行时探测表与草稿，不落盘。
   钉定目录与已保存值不同时记污染，取消须还原。 */
static void options_preview_rescan(app_state *a) {
    toolchain_scan_with(a, a->dlg.draft.compiler_root);
    kit_migrate(&a->dlg.draft, &a->session.toolchains);
    a->dlg.draft_preview_rescan =
        strcmp(a->prefs.preferences.compiler_root, a->dlg.draft.compiler_root) != 0;
    options_probe_edition(a);   /* 0083 S5：kit 表变了，清单匹配与哨兵一并重算 */
    payload_verify_start();     /* 0112（0005 §五）：载荷清单变更后重新校验 */
    sync_dialog_choices(a);
}

/* 校验通过后整表回写并触发副作用；模型真实变更才重建 Agent。
   close_after＝"确定"路径。调用方保证 draft 已过 ui_validate_settings。 */
static void options_commit(app_state *a, cui_ctx *ui, bool close_after) {
    ui_settings *p = &a->prefs.preferences, *d = &a->dlg.draft;
    bool lang_changed = strcmp(d->lang_code, p->lang_code) != 0;
    bool theme_changed = d->theme != p->theme;
    bool zoom_changed = d->text_zoom != p->text_zoom;
    bool font_changed = strcmp(d->font_family, p->font_family) != 0;
    bool wrap_changed = d->soft_wrap != p->soft_wrap;
    bool kit_changed = strcmp(d->compiler_root, p->compiler_root) ||
                       strcmp(d->kit_id, p->kit_id) ||
                       strcmp(d->cc_path, p->cc_path) ||
                       strcmp(d->cxx_path, p->cxx_path);
    bool models_changed = d->model_count != p->model_count ||
                          d->default_model != p->default_model ||
                          memcmp(d->models, p->models, sizeof d->models) != 0;
    bool radius_changed = d->radius_control != p->radius_control ||
                          d->radius_panel != p->radius_panel ||
                          d->radius_surface != p->radius_surface;
    bool logcfg_changed = d->dev_mode != p->dev_mode || d->log_level != p->log_level;
    if (lang_changed)
        set_language(a, d->lang_code[0] ? fc_bundle_find(d->lang_code) : NULL);
    if (theme_changed) set_theme(a, app, ui, d->theme);
    if (zoom_changed) set_text_zoom(a, ui, d->text_zoom);
    *p = *d;
    if (radius_changed) apply_radius(ui, p);
    if (logcfg_changed) log_apply(a);   /* 0105 S1：高级页开发者模式/日志级别即时生效 */
    if (font_changed) fc_editor_font_apply(ui, p->font_family);
    if (wrap_changed) a->ui.wrap_view = -1;   /* 设置重新压过视图开关 */
    /* 0115 切④：预览（重新检测）扫过的目录虽改回保存值，运行时表仍是
       预览产物，确定时须重扫；否则污染表留存到重启。 */
    if (kit_changed || a->dlg.draft_preview_rescan) rescan_toolchains(a);
    a->dlg.draft_preview_rescan = false;
    if (models_changed) {
        fc_agent_destroy(a->agent.agent);
        a->agent.agent = NULL;
        a->agent.agent_busy = false;
        a->agent.agent_model_sel = p->default_model;
        a->agent.agent_block_count = 0;
        a->agent.agent_sid[0] = 0;
        agent_clear_attachments(a);
    }
    persist_preferences(a);
    if (close_after) a->dlg.open[FC_DIALOG_OPTIONS] = false;
}

/* 应用/确定共用入口：校验→（模型变更且有活会话时）弹重建确认，否则直接提交。
   确认取消＝中止本次应用，选项窗保持打开、草稿保留。 */
static void options_apply(app_state *a, cui_ctx *ui, bool close_after) {
    if (!ui_validate_settings(&a->dlg.draft)) {
        message_text(a, UI_OPTIONS_INVALID);
        return;
    }
    ui_settings *p = &a->prefs.preferences, *d = &a->dlg.draft;
    bool models_changed = d->model_count != p->model_count ||
                          d->default_model != p->default_model ||
                          memcmp(d->models, p->models, sizeof d->models) != 0;
    if (models_changed && a->agent.agent) {
        a->dlg.options_pending_close = close_after;
        a->dlg.open[FC_DIALOG_AGENT_REBUILD] = true;
        return;
    }
    options_commit(a, ui, close_after);
}

static void options_cancel(app_state *a) {
    if (a->dlg.draft_preview_rescan) rescan_toolchains(a);   /* 还原预览污染 */
    a->dlg.draft_preview_rescan = false;
    a->dlg.open[FC_DIALOG_OPTIONS] = false;
}

/* 0108：切叶子页并记历史（丢弃前进分支，16 格满时挤掉最旧）。 */
static void options_goto(app_state *a, int page) {
    if (page == a->dlg.options_page) return;
    a->dlg.opt_hist_n = a->dlg.opt_hist_pos + 1;
    if (a->dlg.opt_hist_n >= (int)(sizeof a->dlg.opt_hist / sizeof a->dlg.opt_hist[0])) {
        memmove(a->dlg.opt_hist, a->dlg.opt_hist + 1,
                (sizeof a->dlg.opt_hist) - sizeof a->dlg.opt_hist[0]);
        a->dlg.opt_hist_n = (int)(sizeof a->dlg.opt_hist / sizeof a->dlg.opt_hist[0]) - 1;
    }
    a->dlg.opt_hist[a->dlg.opt_hist_n++] = page;
    a->dlg.opt_hist_pos = a->dlg.opt_hist_n - 1;
    a->dlg.options_page = page;
}

/* 后退/前进：仅移动指针，不产生新历史。 */
static void options_step(app_state *a, int delta) {
    int p = a->dlg.opt_hist_pos + delta;
    if (p < 0 || p >= a->dlg.opt_hist_n) return;
    a->dlg.opt_hist_pos = p;
    a->dlg.options_page = a->dlg.opt_hist[p];
}

/* 面包屑叶子名，按页号索引（见 app_dlg.options_page 注释）。 */
static const ui_text_key opt_page_keys[7] = {
    UI_APPEARANCE, UI_TOOLCHAIN_PAGE, UI_EDITOR_PAGE, UI_RUN_PAGE, UI_MODEL_PAGE,
    UI_GIT_PAGE, UI_ADVANCED_PAGE
};

/* 0105 S2：选项窗 IDEA 化配色与度量——帧入口覆写主题、帧尾还原
   （welcome_palette 同款手法，零 CUI 改动）。色值按用户 IDEA 截图目视
   标定（深浅各一张表，暗色 ACTIVE 为用户拍板 #4C5052）；导航行高随
   字号倍率联动。
   2026-12-31 用户裁定：深色底不再用 IDEA 中灰——选项窗整窗底统一取主
   窗口背景色（即主题 CUI_TOKEN_BACKGROUND，深色窗口清屏色）。为此把
   SURFACE/SURFACE_MUTED/SURFACE_RAISED 三面在帧内平铺为同值：面板底与
   well 井（cui__well_bg＝SURFACE±SURFACE_MUTED 混合）、嵌入面等 mix 派生
   色全部自然落到同一底色，窗内不再出现第二种黑；描边、选中块与文字层级
   维持原 IDEA 观感。亮色分支不引入视觉变化：SURFACE 覆写为纯白（与主题
   原生值相同），SURFACE_MUTED 直取主题原生值，保持 no-op。 */
static const int fc_opt_tokens[10] = {
    CUI_TOKEN_SURFACE, CUI_TOKEN_SURFACE_MUTED, CUI_TOKEN_SURFACE_RAISED,
    CUI_TOKEN_BORDER, CUI_TOKEN_FOREGROUND, CUI_TOKEN_TEXT_SECONDARY,
    CUI_TOKEN_TEXT_MUTED, CUI_TOKEN_ACTIVE, CUI_TOKEN_HOVER, CUI_TOKEN_ACCENT
};

static void options_palette(cui_ctx *ui, cui_color *save, float *size_save) {
    cui_theme *th = cui_theme_get(ui);
    float s = th->font_scale;
    cui_color cols[10];
    if (cui_get_theme_mode(ui) == CUI_THEME_DARK) {
        cui_color bg = th->colors[CUI_TOKEN_BACKGROUND];  /* 主窗口背景＝窗口清屏色 */
        cols[0] = bg;                             /* SURFACE：随面板平铺 */
        cols[1] = bg;                             /* SURFACE_MUTED：well 井同底 */
        cols[2] = bg;                             /* SURFACE_RAISED：对话框面板底 */
        cols[3] = CUI_RGB(0x5C5F60);              /* 对话框描边/控件边框 */
        cols[4] = CUI_RGB(0xDFE1E5);              /* 正文 */
        cols[5] = CUI_RGB(0xA9ACB0);              /* 未选中导航文字/图标 */
        cols[6] = CUI_RGB(0x86888B);              /* 节题灰/说明 */
        cols[7] = CUI_RGB(0x4C5052);              /* 导航选中块 */
        cols[8] = cui_alpha(cols[4], 0.05f);      /* 悬停随新前景重算 */
        cols[9] = th->colors[CUI_TOKEN_ACCENT];   /* 暗色强调色不动 */
    } else {
        cols[0] = CUI_RGB(0xFFFFFF);                /* SURFACE：主题原生即纯白，no-op */
        cols[1] = th->colors[CUI_TOKEN_SURFACE_MUTED]; /* SURFACE_MUTED：直取原生，no-op */
        cols[2] = CUI_RGB(0xFFFFFF);              /* 对话框面板底 */
        cols[3] = CUI_RGB(0xD3D5D9);              /* 控件边框 */
        cols[4] = th->colors[CUI_TOKEN_FOREGROUND]; /* 亮色正文不动 */
        cols[5] = CUI_RGB(0x565A5F);              /* 未选中导航 */
        cols[6] = CUI_RGB(0x6E7176);              /* 节题灰/说明 */
        cols[7] = CUI_RGB(0xDAE3F3);              /* IDEA 淡蓝选中 */
        cols[8] = th->colors[CUI_TOKEN_HOVER];    /* 悬停不动 */
        cols[9] = CUI_RGB(0x4276E8);              /* JetBrains 蓝，与欢迎页同源 */
    }
    for (int i = 0; i < 10; i++) { save[i] = th->colors[fc_opt_tokens[i]]; th->colors[fc_opt_tokens[i]] = cols[i]; }
    size_save[0] = th->nav_h;  th->nav_h = 28.0f * s;   /* IDEA 设置树行高（子行缩进＝nav_pad+18 不变） */
}

static void options_palette_restore(cui_ctx *ui, const cui_color *save, const float *size_save) {
    cui_theme *th = cui_theme_get(ui);
    for (int i = 0; i < 10; i++) th->colors[fc_opt_tokens[i]] = save[i];
    th->nav_h = size_save[0];
}

/* 0105 S3：树顶搜索框页面级过滤。查询串与导航文案做 ASCII 大小写不敏感的
   子串匹配（非 ASCII 按 UTF-8 字节等值），空查询恒过。 */
static bool opt_nav_match(int key, const char *q) {
    if (!q[0]) return true;
    const char *label = T(a, key);
    for (const char *s = label; *s; s++) {
        const char *h = s, *n = q;
        while (*n && *h) {
            char ch = (*h >= 'A' && *h <= 'Z') ? (char)(*h + 32) : *h;
            char cn = (*n >= 'A' && *n <= 'Z') ? (char)(*n + 32) : *n;
            if (ch != cn) break;
            h++; n++;
        }
        if (!*n) return true;
    }
    return false;
}

static void draw_options_dialog(cui_ctx *ui) {
        /* 选项对话框无条件构建（CUI 靠 open 标志管理开合；外层再包 if 会让
           内部状态滞留，重开时收不起菜单等弹层）。 */
        {
            char cmake_label[FC_TOOL_VERSION_MAX + 8];
            const char *cmake_items[3];
            int cmake_count = 0;
            cmake_items[cmake_count++] = T(&state, UI_SUITE_AUTO);
            if (state.session.toolchains.cmake[0]) {
                snprintf(cmake_label, sizeof cmake_label, "%s", state.session.toolchains.cmake_version);
                cmake_items[cmake_count++] = cmake_label;
            }
            cmake_items[cmake_count++] = T(&state, UI_SUITE_MANUAL);
            if (state.dlg.dialog_cmake_choice < 0) state.dlg.dialog_cmake_choice = cmake_count - 1;
            if (state.dlg.dialog_cmake_choice >= cmake_count) state.dlg.dialog_cmake_choice = cmake_count - 1;
            /* 0105 R1：圆角实时预览——选项窗本帧内用草稿值覆写主题三档半径，
               块尾按 prefs 重放；其余草稿项仍按"应用/确定"才生效。 */
            cui_theme *opt_th = cui_theme_get(ui);
            opt_th->radius_control = (float)state.dlg.draft.radius_control;
            opt_th->radius_panel = (float)state.dlg.draft.radius_panel;
            opt_th->radius_surface = (float)state.dlg.draft.radius_surface;
            /* 0105 S2：IDEA 配色表与导航行高覆写，帧尾还原 */
            cui_color opt_pal_save[10];
            float opt_size_save[1];
            options_palette(ui, opt_pal_save, opt_size_save);
            cui_dialog(ui, T(&state, UI_OPTIONS), &state.dlg.open[FC_DIALOG_OPTIONS],
                       .width = 1000, .persistent = true, .no_close_button = true) {
                /* 正文高度跟随内容：能放下就不滚动、不裁剪，只有窗口真放不下
                   (max_height) 才限高滚动，页脚常驻滚动区外。上限 = 视口−48
                   (CUI 面板钳制线) − 170×字号（实测标题+页脚+内边距≈154–157pt，
                   余量防面板被钳制后页脚溢出面板底边）。 */
                float scale = cui_theme_get(ui)->font_scale;
                float page_height = cui_viewport_size(ui).y - 48 - 170 * scale;
                if (page_height < 160 * scale) page_height = 160 * scale;
                /* 0109：选项窗不带标题栏 X（页脚取消/确定承担关闭）；
                   滚动列右侧留 14px 保留带，滚动条画在带内不覆盖控件 */
                float detail_width = fminf(1000.0f, cui_viewport_size(ui).x - 32) - 48 - 240 - 12 - 14;
                cui_column(ui, .id = "options-scroll", .width = CUI_FILL, .max_height = page_height,
                           .scroll_y = true, .clip = true, .pad_right = 14) {
                cui_row(ui, .id = "options-body", .gap = 12, .width = CUI_FILL,
                        .align = CUI_ALIGN_START) {
                    cui_column(ui, .gap = 2, .width = CUI_PX(240)) {
                        /* 0105 S3：树顶搜索框——页面级过滤，命中即显；空查询全树 */
                        const char *oq = state.dlg.opt_search;
                        cui_input(ui, "opt-search", state.dlg.opt_search,
                                  sizeof state.dlg.opt_search, .size = 13.0f,
                                  .width = CUI_FILL, .placeholder = T(&state, UI_OPT_SEARCH));
                        if (opt_nav_match(UI_APPEARANCE, oq) &&
                            cui_nav_item(ui, T(&state, UI_APPEARANCE), .icon = CUI_ICON_PALETTE,
                                         .selected = state.dlg.options_page == 0))
                            options_goto(&state, 0);
                        /* 0108：编辑器为扁平叶子页；搜索命中旧子页键（常规/字体/编码换行）
                           仍导航到本页，页面级过滤语义不变 */
                        if (opt_nav_match(UI_EDITOR_PAGE, oq) || opt_nav_match(UI_EDITOR_GENERAL, oq) ||
                            opt_nav_match(UI_SECTION_FONT, oq) || opt_nav_match(UI_EDITOR_EOL, oq)) {
                            if (cui_nav_item(ui, T(&state, UI_EDITOR_PAGE), .icon = CUI_ICON_CODE,
                                             .selected = state.dlg.options_page == 2))
                                options_goto(&state, 2);
                        }
                        if (opt_nav_match(UI_TOOLCHAIN_PAGE, oq) &&
                            cui_nav_item(ui, T(&state, UI_TOOLCHAIN_PAGE), .icon = CUI_ICON_TERMINAL,
                                         .selected = state.dlg.options_page == 1))
                            options_goto(&state, 1);
                        if (opt_nav_match(UI_RUN_PAGE, oq) &&
                            cui_nav_item(ui, T(&state, UI_RUN_PAGE), .icon = CUI_ICON_SETTINGS,
                                         .selected = state.dlg.options_page == 3))
                            options_goto(&state, 3);
                        if (opt_nav_match(UI_GIT_PAGE, oq) &&
                            cui_nav_item(ui, T(&state, UI_GIT_PAGE), .icon = CUI_ICON_GIT_BRANCH,
                                         .selected = state.dlg.options_page == 5))
                            options_goto(&state, 5);
                        if (opt_nav_match(UI_MODEL_PAGE, oq) &&
                            cui_nav_item(ui, T(&state, UI_MODEL_PAGE), .icon = CUI_ICON_SPARKLES,
                                         .selected = state.dlg.options_page == 4))
                            options_goto(&state, 4);
                        if (opt_nav_match(UI_ADVANCED_PAGE, oq) &&
                            cui_nav_item(ui, T(&state, UI_ADVANCED_PAGE),
                                         .icon = CUI_ICON_SLIDERS_HORIZONTAL,
                                         .selected = state.dlg.options_page == 6))
                            options_goto(&state, 6);
                    }
                    /* 0124：外观页新增间距滑条后，正文列距 10→8，
                       保证 1200×780 默认窗一屏放下（dialog_layout 闸门）。 */
                    cui_column(ui, .gap = 8, .width = CUI_FILL, .max_width = detail_width) {
                        /* 0105 S1：历史前进/后退＋面包屑路径（IDEA 式） */
                        cui_row(ui, .id = "options-crumb", .width = CUI_FILL, .gap = 4,
                                .align = CUI_ALIGN_CENTER) {
                            if (cui_button(ui, CUI_ICON_CHEVRON_LEFT, .variant = CUI_BUTTON_GHOST,
                                           .disabled = state.dlg.opt_hist_pos <= 0))
                                options_step(&state, -1);
                            if (cui_button(ui, CUI_ICON_CHEVRON_RIGHT, .variant = CUI_BUTTON_GHOST,
                                           .disabled = state.dlg.opt_hist_pos >= state.dlg.opt_hist_n - 1))
                                options_step(&state, 1);
                            int pg = state.dlg.options_page;
                            if (pg < 0 || pg > 6) pg = 0;
                            char crumb[96];
                            snprintf(crumb, sizeof crumb, "%s", T(&state, opt_page_keys[pg]));
                            cui_text(ui, crumb, .size = 13.0f, .font = CUI_FONT_MEDIUM);
                        }
                        if (state.dlg.options_page == 0) {
                            cui_row(ui, .id = "opt-language", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_LANGUAGE));
                                cui_spacer(ui);
                                /* 动态列表：跟随系统 + 注册表全部语言（P4 装包后自动出现） */
                                const fc_bundle *langs[8];
                                const char *lang_names[9];
                                int lang_n = 0;
                                lang_names[lang_n++] = T(&state, UI_LANG_AUTO);
                                for (int i = 0; i < fc_bundle_count() && lang_n < (int)(sizeof lang_names / sizeof lang_names[0]); i++) {
                                    const fc_bundle *b = fc_bundle_at(i);
                                    langs[lang_n - 1] = b;
                                    lang_names[lang_n] = b->native_name;
                                    lang_n++;
                                }
                                int lang = 0;
                                const fc_bundle *cur =
                                    fc_bundle_find(state.dlg.draft.lang_code);
                                if (cur)
                                    for (int i = 0; i + 1 < lang_n; i++)
                                        if (langs[i] == cur) lang = i + 1;
                                if (cui_segmented(ui, "options-language", lang_names, lang_n, &lang)) {
                                    const fc_bundle *nb = lang ? langs[lang - 1] : NULL;
                                    snprintf(state.dlg.draft.lang_code,
                                             sizeof state.dlg.draft.lang_code, "%s",
                                             nb ? nb->code : "");
                                }
                            }
                            cui_row(ui, .id = "opt-theme", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_THEME));
                                cui_spacer(ui);
                                int theme = state.dlg.draft.theme;
                                const char *themes[] = { T(&state, UI_SYSTEM), T(&state, UI_LIGHT), T(&state, UI_DARK) };
                                if (cui_segmented(ui, "options-theme", themes, 3, &theme))
                                    state.dlg.draft.theme = (ui_theme)theme;
                            }
                            /* Stops are the same 1pt steps the menu zoom uses
                               (10..24pt over the 13pt base); the choice
                               persists as the startup default. */
                            static const char *const zoom_labels[] = {
                                "10pt", "11pt", "12pt", "13pt", "14pt", "15pt", "16pt", "17pt",
                                "18pt", "19pt", "20pt", "21pt", "22pt", "23pt", "24pt"
                            };
                            if (cui_step_slider(ui, T(&state, UI_DEFAULT_TEXT_SIZE),
                                                &state.dlg.draft.text_zoom, -3, 11,
                                                .labels = zoom_labels, .plain = true) & CUI_WELL_CHANGED) {}
                            /* 0105 R1：边框圆角三档滑条。草稿值经帧内主题覆写
                               实时预览（见选项窗块首），"应用/确定"才落全局。
                               plain 无框行＋节题右侧快捷钮，控制页高不触发滚动。 */
                            cui_row(ui, .id = "opt-radius-head", .width = CUI_FILL,
                                    .align = CUI_ALIGN_CENTER) {
                                cui_text_ex(ui, T(&state, UI_SECTION_RADIUS),
                                            &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                .size = 13.0f });
                                cui_spacer(ui);
                                cui_push_id(ui, "radius-square");
                                if (cui_button(ui, T(&state, UI_RADIUS_SQUARE),
                                               .size = CUI_SIZE_SM)) {
                                    state.dlg.draft.radius_control = 0;
                                    state.dlg.draft.radius_panel = 0;
                                    state.dlg.draft.radius_surface = 0;
                                }
                                cui_pop_id(ui);
                                cui_push_id(ui, "radius-default");
                                if (cui_button(ui, T(&state, UI_RADIUS_DEFAULT),
                                               .size = CUI_SIZE_SM)) {
                                    state.dlg.draft.radius_control = 10;
                                    state.dlg.draft.radius_panel = 14;
                                    state.dlg.draft.radius_surface = 18;
                                }
                                cui_pop_id(ui);
                            }
                            if (cui_step_slider(ui, T(&state, UI_RADIUS_CONTROL),
                                                 &state.dlg.draft.radius_control, 0, 16,
                                                 .format = "%d px", .plain = true) & CUI_WELL_CHANGED) {}
                            if (cui_step_slider(ui, T(&state, UI_RADIUS_PANEL),
                                                 &state.dlg.draft.radius_panel, 0, 20,
                                                 .format = "%d px", .plain = true) & CUI_WELL_CHANGED) {}
                            if (cui_step_slider(ui, T(&state, UI_RADIUS_SURFACE),
                                                 &state.dlg.draft.radius_surface, 0, 24,
                                                 .format = "%d px", .plain = true) & CUI_WELL_CHANGED) {}
                            /* 0124：面板间距。主布局逐帧读 prefs，应用/确定后
                               下一帧即生效；无草稿实时预览（见 0124 记录）。 */
                            if (cui_step_slider(ui, T(&state, UI_PANEL_GAP),
                                                &state.dlg.draft.panel_gap, 0, 16,
                                                .format = "%d px", .plain = true) & CUI_WELL_CHANGED) {}
                            cui_text_ex(ui, T(&state, UI_SECTION_STARTUP),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            {
                                bool olp = state.dlg.draft.open_last_project != 0;
                                if (cui_switch(ui, T(&state, UI_OPEN_LAST_PROJECT), &olp))
                                    state.dlg.draft.open_last_project = olp;
                            }
                        } else if (state.dlg.options_page == 1) {
                            cui_text_ex(ui, T(&state, UI_TOOLCHAIN_HINT),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            cui_row(ui, .id = "opt-compiler", .gap = 6, .width = CUI_FILL,
                                    .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_COMPILER_DIR));
                                cui_input(ui, "dialog-compiler-root", state.dlg.draft.compiler_root,
                                          sizeof state.dlg.draft.compiler_root, .size = 13.0f,
                                          .width = CUI_FILL, .placeholder = "C:\\mingw64");
                                /* CUI 按钮 id＝hash(文案,作用域)，容器与对话框不压作用域：
                                   同页三个「浏览」同文案同 id，一次点击会全部触发（选择器
                                   叠三层的根因）。每个按钮单独压一层作用域。 */
                                cui_push_id(ui, "browse-compiler-dir");
                                bool browse_compiler = cui_button(ui, T(&state, UI_BROWSE), .size = CUI_SIZE_SM);
                                cui_pop_id(ui);
                                if (browse_compiler) {
                                    char picked[FC_PATH_CAP];
                                    if (fc_file_dialog(&(cui_file_dialog_opts){
                                            .kind = CUI_FILE_FOLDER,
                                            .title = T(&state, UI_PICK_COMPILER_DIR)
                                        }, picked, sizeof picked)) {
                                        size_t length = strlen(picked);
                                        while (length > 1 && (picked[length - 1] == '/' ||
                                                              picked[length - 1] == '\\') &&
                                               !(length == 3 && picked[1] == ':')) picked[--length] = 0;
                                        /* 0083 S1：浏览只进草稿，随"应用"生效；
                                           想立刻看 kit 列表效果点"重新检测"。 */
                                        snprintf(state.dlg.draft.compiler_root,
                                                 sizeof state.dlg.draft.compiler_root, "%s", picked);
                                    }
                                }
                                cui_push_id(ui, "rescan-toolchains");
                                if (cui_button(ui, T(&state, UI_RESCAN), .size = CUI_SIZE_SM))
                                    options_preview_rescan(&state);
                                cui_pop_id(ui);
                            }
                            /* 0101（0005 §P3）：kit 卡片列表替代只读探测行。
                               首卡「自动」＝kit_id 留空（手动覆盖 → 环境 → 首个
                               探测 kit 的回退链）；其余每 kit 一卡，徽标标来源，
                               描述给成员可用性与 root。columns=1 控制页高。 */
                            {
                                int shown = state.session.toolchains.count;
                                if (shown > 6) shown = 6;
                                cui_choice kit_cards[7];
                                static char kit_title[7][128];
                                static char kit_desc[7][FC_PATH_CAP + 128];
                                static char kit_badge[7][32];
                                int cur = 0;
                                for (int i = 0; i < shown; i++) {
                                    const fc_kit *s = &state.session.toolchains.kits[i];
                                    if (state.dlg.draft.kit_id[0] &&
                                        !strcmp(state.dlg.draft.kit_id, s->id))
                                        cur = i + 1;
                                }
                                snprintf(kit_title[0], sizeof kit_title[0], "%s",
                                         T(&state, UI_KIT_AUTO));
                                snprintf(kit_desc[0], sizeof kit_desc[0], "%s",
                                         T(&state, UI_KIT_AUTO_DESC));
                                kit_badge[0][0] = 0;
                                kit_cards[0] = (cui_choice){ kit_title[0], kit_desc[0],
                                    CUI_ICON_SETTINGS, NULL };
                                for (int i = 0; i < shown; i++) {
                                    const fc_kit *s = &state.session.toolchains.kits[i];
                                    int t = i + 1;
                                    /* 标题只用带点的版本号（如 14.2.0）：banner 太长
                                       放不进卡片一行，裸数字段又易撞上 x86_64 里的数字，
                                       找不到点分版本就只显示系列名＋位宽。 */
                                    char vnum[32] = "";
                                    for (const char *p = s->version; *p; p++) {
                                        if (*p < '0' || *p > '9') continue;
                                        const char *q = p;
                                        size_t n = 0;
                                        while (n + 1 < sizeof vnum &&
                                               ((*q >= '0' && *q <= '9') ||
                                                (*q == '.' && q[1] >= '0' && q[1] <= '9')))
                                            vnum[n++] = *q++;
                                        vnum[n] = 0;
                                        if (strchr(vnum, '.')) break;
                                        vnum[0] = 0;
                                    }
                                    snprintf(kit_title[t], sizeof kit_title[0],
                                             "%s%s%s (%d-bit)%s%s", s->family,
                                             vnum[0] ? " " : "", vnum,
                                             s->abi,
                                             s->probe_state == FC_KIT_PROBE_FAILED
                                                 ? " · " : "",
                                             s->probe_state == FC_KIT_PROBE_FAILED
                                                 ? T(&state, UI_KIT_PROBE_FAILED) : "");
                                    snprintf(kit_desc[t], sizeof kit_desc[0],
                                             "%s · cc%s cxx%s make%s ninja%s gdb%s · %s",
                                             s->target,
                                             s->cc[0] ? "✓" : "✗",
                                             s->cxx[0] ? "✓" : "✗",
                                             s->make[0] ? "✓" : "✗",
                                             s->ninja[0] ? "✓" : "✗",
                                             s->gdb[0] ? "✓" : "✗",
                                             s->root[0] ? s->root : s->cc);
                                    snprintf(kit_badge[t], sizeof kit_badge[0], "%s",
                                             s->origin == FC_KIT_BUNDLED
                                                 ? T(&state, UI_KIT_ORIGIN_BUNDLED)
                                                 : s->origin == FC_KIT_PINNED
                                                     ? T(&state, UI_KIT_ORIGIN_PINNED)
                                                     : T(&state, UI_KIT_ORIGIN_SYSTEM));
                                    kit_cards[t] = (cui_choice){ kit_title[t], kit_desc[t],
                                        CUI_ICON_TERMINAL, kit_badge[t] };
                                }
                                if (cui_radio_cards(ui, "kit-cards", kit_cards, shown + 1,
                                                    &cur, .columns = 1)) {
                                    if (cur <= 0) state.dlg.draft.kit_id[0] = 0;
                                    else snprintf(state.dlg.draft.kit_id,
                                                  sizeof state.dlg.draft.kit_id, "%s",
                                                  state.session.toolchains.kits[cur - 1].id);
                                }
                                /* 高级区：手动覆盖仅在没有选中 kit 时参与解析
                                   （compiler_cc/cxx 的 kitId 优先语义）。 */
                                cui_tree(ui, T(&state, UI_KIT_ADVANCED),
                                         &state.dlg.dialog_advanced) {
                                    cui_text_ex(ui, T(&state, UI_KIT_ADVANCED_HINT),
                                                &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                    .size = 12.0f, .width = CUI_FILL });
                                    cui_label(ui, T(&state, UI_KIT_CC));
                                    cui_input(ui, "dialog-cc", state.dlg.draft.cc_path,
                                              sizeof state.dlg.draft.cc_path, .size = 13.0f,
                                              .width = CUI_FILL, .placeholder = "gcc");
                                    cui_label(ui, T(&state, UI_KIT_CXX));
                                    cui_input(ui, "dialog-cxx", state.dlg.draft.cxx_path,
                                              sizeof state.dlg.draft.cxx_path, .size = 13.0f,
                                              .width = CUI_FILL, .placeholder = "g++");
                                }
                            }
                            /* 0083 S5（0005 R1）：完整版载荷清单只读段。清单缺失
                               （轻量版）整段不渲染，工具链页与基线逐路径一致；
                               全部信息来自 edition 缓存，无任何写点。 */
                            if (state.dlg.edition.present) {
                                const fc_edition *ed = &state.dlg.edition;
                                cui_gap(ui, 6);
                                cui_text_ex(ui, T(&state, UI_EDITION_TITLE),
                                            &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                .size = 13.0f, .width = CUI_FILL });
                                for (int i = 0; i < ed->kit_count; i++) {
                                    const fc_edition_kit *k = &ed->kits[i];
                                    bool matched = state.dlg.edition_matched == i;
                                    char head[FC_KIT_ID_MAX + 64];
                                    snprintf(head, sizeof head, "%s · %s · %s", k->id,
                                             k->libc_flavor[0] ? k->libc_flavor : "-",
                                             k->abi == 64 ? "x64" : k->abi == 32 ? "x86" : "-");
                                    cui_text_ex(ui, head,
                                                &(cui_text_opts){ .size = 13.0f,
                                                    .width = CUI_FILL, .nowrap = true });
                                    if (k->version[0])
                                        cui_text_ex(ui, k->version,
                                                    &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                        .size = 12.0f, .width = CUI_FILL,
                                                        .nowrap = true });
                                    char comps[FC_EDITION_TOOLS_MAX * (FC_EDITION_TOOL_MAX + 4) + 16];
                                    size_t used = 0;
                                    comps[0] = 0;
                                    for (int t = 0; t < k->tool_count && used < sizeof comps - 8; t++)
                                        used += (size_t)snprintf(
                                            comps + used, sizeof comps - used, "%s%s%s",
                                            t ? " " : "", k->tools[t],
                                            k->tool_ok[t] ? "✓" : "✗");
                                    if (used < sizeof comps - 8)
                                        snprintf(comps + used, sizeof comps - used, " gdb%s",
                                                 k->gdb ? "✓" : "✗");
                                    cui_text_ex(ui, comps,
                                                &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                    .size = 12.0f, .width = CUI_FILL,
                                                    .nowrap = true });
                                    if (!k->gdb && k->gdb_note[0])
                                        cui_text_ex(ui, k->gdb_note,
                                                    &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                        .size = 12.0f, .width = CUI_FILL });
                                    if (!matched)
                                        cui_text_ex(ui, T(&state, UI_EDITION_KIT_MISSING),
                                                    &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                                        .size = 12.0f, .width = CUI_FILL });
                                    else if (state.dlg.edition_gdb_py == 0)
                                        cui_text_ex(ui, T(&state, UI_EDITION_GDB_CLEAN),
                                                    &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                        .size = 12.0f, .width = CUI_FILL });
                                    else if (state.dlg.edition_gdb_py == 1)
                                        cui_text_ex(ui, T(&state, UI_EDITION_GDB_PYTHON),
                                                    &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                                        .size = 12.0f, .width = CUI_FILL });
                                }
                                /* 0112（0005 §五/§82）：校验状态行。失败如实红字展示，
                                   清单 kit 保留不改选、不静默回退系统工具。 */
                                if (g_payload.active) {
                                    cui_text_ex(ui, T(&state, UI_PAYLOAD_STATE_RUNNING),
                                                &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                    .size = 12.0f, .width = CUI_FILL });
                                } else if (!state.dlg.payload_ran) {
                                    cui_text_ex(ui, T(&state, UI_PAYLOAD_STATE_NA),
                                                &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                    .size = 12.0f, .width = CUI_FILL });
                                } else if (state.dlg.payload.state == 1) {
                                    char ok[96];
                                    fc_format(ok, sizeof ok, UI_PAYLOAD_STATE_OK,
                                              state.dlg.payload.checked);
                                    cui_text_ex(ui, ok,
                                                &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                    .size = 12.0f, .width = CUI_FILL });
                                } else {
                                    char bad[128];
                                    fc_format(bad, sizeof bad, UI_PAYLOAD_STATE_FAIL,
                                              state.dlg.payload.missing,
                                              state.dlg.payload.mismatched);
                                    cui_text_ex(ui, bad,
                                                &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                                    .size = 12.0f, .width = CUI_FILL });
                                }
                            }
                            cui_row(ui, .id = "opt-cmake", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_CMAKE_TOOL_LABEL));
                                cui_spacer(ui);
                                if (state.session.toolchains.cmake[0]) {
                                    char found[FC_PATH_CAP + 32];
                                    snprintf(found, sizeof found, "%s", state.session.toolchains.cmake);
                                    cui_text_ex(ui, found, &(cui_text_opts){
                                        .color = CUI_COLOR_TEXT_MUTED, .size = 13.0f,
                                        .nowrap = true, .width = CUI_FILL
                                    });
                                }
                            }
                            bool cmake_sel = cui_select(ui, "options-cmake", cmake_items, cmake_count,
                                       &state.dlg.dialog_cmake_choice, .width = CUI_FILL);
                            if (state.dlg.dialog_cmake_choice == cmake_count - 1) {
                                cui_row(ui, .id = "manual-cmake", .gap = 6, .width = CUI_FILL) {
                                    cui_input(ui, "dialog-cmake", state.dlg.draft.cmake_path,
                                              sizeof state.dlg.draft.cmake_path,
                                              .size = 13.0f, .width = CUI_FILL, .placeholder = "cmake");
                                    cui_push_id(ui, "browse-cmake");
                                    bool browse_cmake = cui_button(ui, T(&state, UI_BROWSE), .size = CUI_SIZE_SM);
                                    cui_pop_id(ui);
                                    if (browse_cmake)
                                        fc_browse_tool_dir(T(&state, UI_PICK_CMAKE),
                                                           (const char *[]){ "cmake" }, 1,
                                                           state.dlg.draft.cmake_path, sizeof state.dlg.draft.cmake_path);
                                }
                            } else if (cmake_sel) {
                                /* 选择即回写草稿路径：自动＝空，探测项＝探测值；
                                   手动分支由输入框自行维护。 */
                                if (state.dlg.dialog_cmake_choice == 0)
                                    state.dlg.draft.cmake_path[0] = 0;
                                else
                                    snprintf(state.dlg.draft.cmake_path,
                                             sizeof state.dlg.draft.cmake_path, "%s",
                                             state.session.toolchains.cmake);
                            }
                            cui_row(ui, .id = "opt-generator", .gap = 6, .width = CUI_FILL,
                                    .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_GENERATOR));
                                cui_input(ui, "dialog-generator", state.dlg.draft.generator,
                                          sizeof state.dlg.draft.generator, .size = 13.0f,
                                          .width = CUI_FILL);
                            }
                        } else if (state.dlg.options_page == 2) {
                            /* 0108 编辑器页（合并旧常规/字体/编码换行三子页）：
                               全部改动进草稿随"应用"落盘。 */
                            cui_text_ex(ui, T(&state, UI_SECTION_TABS),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            if (cui_step_slider(ui, T(&state, UI_TAB_WIDTH_LABEL),
                                                &state.dlg.draft.tab_size, 1, 16)
                                & CUI_WELL_CHANGED) {}
                            {
                                bool ut = state.dlg.draft.use_tabs != 0;
                                if (cui_switch(ui, T(&state, UI_USE_TABS_LABEL), &ut))
                                    state.dlg.draft.use_tabs = ut;
                            }
                            cui_text_ex(ui, T(&state, UI_SECTION_INPUT),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            {
                                bool ac = state.dlg.draft.auto_close_brackets != 0;
                                if (cui_switch(ui, T(&state, UI_AUTO_CLOSE_LABEL), &ac))
                                    state.dlg.draft.auto_close_brackets = ac;
                            }
                            cui_text_ex(ui, T(&state, UI_SECTION_DISPLAY),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            {
                                bool sw = state.dlg.draft.soft_wrap != 0;
                                if (cui_switch(ui, T(&state, UI_SOFT_WRAP_LABEL), &sw))
                                    state.dlg.draft.soft_wrap = sw;
                            }
                        
                            cui_gap(ui, 14);
                            cui_text_ex(ui, T(&state, UI_SECTION_FONT),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            fc_mono_font mfonts[8];
                            int mn = fc_mono_fonts(mfonts, 8);
                            static char font_names[10][64];
                            const char *font_items[10];
                            int font_count = 0;
                            snprintf(font_names[0], sizeof font_names[0], "%s",
                                     T(&state, UI_FONT_BUNDLED_LABEL));
                            font_items[font_count++] = font_names[0];
                            for (int i = 0; i < mn && font_count < 10; i++) {
                                if (!strcmp(mfonts[i].name, "Sarasa Fixed SC")) continue;
                                snprintf(font_names[font_count], sizeof font_names[0],
                                         "%s", mfonts[i].name);
                                font_items[font_count] = font_names[font_count];
                                font_count++;
                            }
                            int sel = 0;
                            for (int i = 1; i < font_count; i++)
                                if (!strcmp(font_items[i], state.dlg.draft.font_family))
                                    sel = i;
                            if (cui_select(ui, "options-font", font_items, font_count, &sel,
                                           .width = CUI_FILL)) {
                                if (sel == 0) state.dlg.draft.font_family[0] = 0;
                                else snprintf(state.dlg.draft.font_family,
                                              sizeof state.dlg.draft.font_family, "%s",
                                              font_items[sel]);
                            }
                            if (cui_step_slider(ui, T(&state, UI_FONT_SIZE_LABEL),
                                                &state.dlg.draft.font_size, 6, 72)
                                & CUI_WELL_CHANGED) {}
                        
                            cui_gap(ui, 14);
                            cui_row(ui, .id = "opt-encoding", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_DEFAULT_ENCODING));
                                cui_spacer(ui);
                                int enc = state.dlg.draft.default_encoding;
                                const char *encs[] = { T(&state, UI_UTF8_LABEL), T(&state, UI_GBK_LABEL) };
                                if (cui_segmented(ui, "options-encoding", encs, 2, &enc))
                                    state.dlg.draft.default_encoding = enc;
                            }
                            cui_row(ui, .id = "opt-eol", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_DEFAULT_EOL));
                                cui_spacer(ui);
                                int eol = state.dlg.draft.default_eol;
                                const char *eols[] = { T(&state, UI_LF_LABEL), T(&state, UI_CRLF_LABEL) };
                                if (cui_segmented(ui, "options-eol", eols, 2, &eol))
                                    state.dlg.draft.default_eol = eol;
                            }
                        
} else if (state.dlg.options_page == 3) {
                            /* 运行页：编译与运行配置，进草稿随"应用"落盘（0083 S1）。 */
                            cui_text_ex(ui, T(&state, UI_SECTION_COMPILE),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            cui_row(ui, .id = "opt-build-profile", .width = CUI_FILL,
                                    .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_BUILD_PROFILE_LABEL));
                                cui_spacer(ui);
                                int prof = state.dlg.draft.debug_build;
                                const char *profs[] = { T(&state, UI_PROFILE_DEFAULT),
                                                        T(&state, UI_PROFILE_DEBUG) };
                                if (cui_segmented(ui, "options-build-profile", profs, 2, &prof))
                                    state.dlg.draft.debug_build = prof;
                            }
                            cui_input(ui, "run-c-flags", state.dlg.draft.extra_cflags,
                                      sizeof state.dlg.draft.extra_cflags,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .placeholder = "-O2 -Wall",
                                      .hint = T(&state, UI_COMPILE_HINT));
                            cui_input(ui, "run-cxx-flags", state.dlg.draft.extra_cxxflags,
                                      sizeof state.dlg.draft.extra_cxxflags,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .placeholder = "-O2 -Wall",
                                      .hint = T(&state, UI_COMPILE_HINT));
                            cui_input(ui, "run-libs", state.dlg.draft.link_libs,
                                      sizeof state.dlg.draft.link_libs,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .placeholder = "-lm -lpthread");
                            cui_text_ex(ui, T(&state, UI_SECTION_RUNTIME),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            cui_input(ui, "run-args", state.dlg.draft.run_args,
                                      sizeof state.dlg.draft.run_args,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .hint = T(&state, UI_ARGS_HINT));
                            cui_input(ui, "run-cwd", state.dlg.draft.run_cwd,
                                      sizeof state.dlg.draft.run_cwd,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .hint = T(&state, UI_CWD_HINT));
                            cui_input(ui, "run-env", state.dlg.draft.run_env,
                                      sizeof state.dlg.draft.run_env,
                                      .size = 13.0f, .width = CUI_FILL,
                                      .hint = T(&state, UI_ENV_HINT));
                        } else if (state.dlg.options_page == 4) {
                            /* 模型页：多模型草稿列表 + 行内编辑表单，应用按钮统一回写。 */
                            for (int i = 0; i < state.dlg.draft.model_count; i++) {
                                fc_model *m = &state.dlg.draft.models[i];
                                cui_row(ui, .id = "model-row", .width = CUI_FILL, .gap = 8,
                                        .align = CUI_ALIGN_CENTER) {
                                    if (cui_button(ui, i == state.dlg.draft.default_model
                                                   ? T(&state, UI_MODEL_IS_DEFAULT)
                                                   : T(&state, UI_MODEL_SET_DEFAULT),
                                                   .size = CUI_SIZE_SM))
                                        state.dlg.draft.default_model = i;
                                    cui_column(ui, .width = CUI_FILL, .gap = 0) {
                                        cui_text(ui, m->name[0] ? m->name : m->model, .size = 13);
                                        cui_muted(ui, m->model);
                                    }
                                    /* 0083 S6（3.5）：降级保存的模型带警示位 */
                                    if (m->unverified)
                                        cui_text_ex(ui, T(&state, UI_MODEL_UNVERIFIED),
                                            &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                                .size = 12.0f });
                                    if (cui_button(ui, T(&state, UI_MODEL_EDIT), .size = CUI_SIZE_SM)) {
                                        state.dlg.dialog_edit_index = i;
                                        state.dlg.dialog_model_err[0] = 0;
                                        state.dlg.model_check_failed = false;
                                        snprintf(state.dlg.dialog_model_name,
                                                 sizeof state.dlg.dialog_model_name, "%s", m->name);
                                        state.dlg.dialog_model_provider = m->provider;
                                        snprintf(state.dlg.dialog_model_url,
                                                 sizeof state.dlg.dialog_model_url, "%s", m->base_url);
                                        snprintf(state.dlg.dialog_model_key,
                                                 sizeof state.dlg.dialog_model_key, "%s", m->api_key);
                                        snprintf(state.dlg.dialog_model_id,
                                                 sizeof state.dlg.dialog_model_id, "%s", m->model);
                                        snprintf(state.dlg.dialog_model_ctx,
                                                 sizeof state.dlg.dialog_model_ctx, "%d", m->context_window);
                                    }
                                    if (cui_button(ui, T(&state, UI_MODEL_DELETE), .size = CUI_SIZE_SM)) {
                                        for (int j = i; j < state.dlg.draft.model_count - 1; j++)
                                            state.dlg.draft.models[j] = state.dlg.draft.models[j + 1];
                                        state.dlg.draft.model_count--;
                                        if (state.dlg.draft.default_model >= state.dlg.draft.model_count)
                                            state.dlg.draft.default_model = state.dlg.draft.model_count - 1;
                                        if (state.dlg.dialog_edit_index == i) state.dlg.dialog_edit_index = -1;
                                        else if (state.dlg.dialog_edit_index > i) state.dlg.dialog_edit_index--;
                                        i--;
                                    }
                                }
                            }
                            if (state.dlg.draft.model_count == 0)
                                cui_muted(ui, T(&state, UI_MODEL_EMPTY_HINT));
                            if (state.dlg.dialog_edit_index < 0) {
                                if (cui_button(ui, T(&state, UI_MODEL_ADD)) &&
                                    state.dlg.draft.model_count < FC_MODEL_MAX) {
                                    state.dlg.dialog_edit_index = FC_MODEL_MAX; /* 新增 */
                                    state.dlg.dialog_model_err[0] = 0;
                                    state.dlg.model_check_failed = false;
                                    state.dlg.dialog_model_name[0] = 0;
                                    state.dlg.dialog_model_provider = FC_AGENT_OPENAI;
                                    state.dlg.dialog_model_url[0] = 0;
                                    state.dlg.dialog_model_key[0] = 0;
                                    state.dlg.dialog_model_id[0] = 0;
                                    snprintf(state.dlg.dialog_model_ctx, sizeof state.dlg.dialog_model_ctx,
                                             "%d", 200000);
                                }
                            } else {
                                cui_column(ui, .id = "model-form", .width = CUI_FILL, .gap = 8,
                                           .pad = 10, .border = 1, .radius = fc_r_panel(ui, 6)) {
                                    cui_input(ui, "dialog-model-name", state.dlg.dialog_model_name,
                                              sizeof state.dlg.dialog_model_name, .size = 13.0f,
                                              .placeholder = T(&state, UI_MODEL_NAME));
                                    const char *providers[] = {
                                        T(&state, UI_AGENT_PROVIDER_ANTHROPIC),
                                        T(&state, UI_AGENT_PROVIDER_OPENAI),
                                        T(&state, UI_AGENT_PROVIDER_CUSTOM)
                                    };
                                    int sel = state.dlg.dialog_model_provider - 1;
                                    if (sel < 0) sel = 0;
                                    if (sel > 2) sel = 2;
                                    if (cui_select(ui, "dialog-model-provider", providers, 3, &sel,
                                                   .width = CUI_FILL))
                                        state.dlg.dialog_model_provider = sel + 1;
                                    if (state.dlg.dialog_model_provider == FC_AGENT_CUSTOM) {
                                        cui_input(ui, "dialog-model-url", state.dlg.dialog_model_url,
                                                  sizeof state.dlg.dialog_model_url, .size = 13.0f,
                                                  .placeholder = T(&state, UI_AGENT_BASE_URL));
                                    }
                                    cui_row(ui, .id = "opt-model-key", .width = CUI_FILL,
                                            .align = CUI_ALIGN_CENTER) {
                                        cui_label(ui, T(&state, UI_AGENT_API_KEY));
                                        cui_spacer(ui);
                                        if (cui_button(ui, T(&state, UI_AGENT_CLEAR_KEY),
                                                       .size = CUI_SIZE_SM))
                                            state.dlg.dialog_model_key[0] = 0;
                                    }
                                    /* password=true shows dots with a reveal eye; the real key
                                       stays in the draft so 应用 keeps it. */
                                    cui_input(ui, "dialog-model-key", state.dlg.dialog_model_key,
                                              sizeof state.dlg.dialog_model_key, .size = 13.0f,
                                              .password = true,
                                              .placeholder = T(&state, UI_AGENT_API_KEY));
                                    cui_input(ui, "dialog-model-id", state.dlg.dialog_model_id,
                                              sizeof state.dlg.dialog_model_id, .size = 13.0f,
                                              .placeholder = T(&state, UI_AGENT_MODEL));
                                    cui_label(ui, T(&state, UI_AGENT_CONTEXT));
                                    cui_input(ui, "dialog-model-ctx", state.dlg.dialog_model_ctx,
                                              sizeof state.dlg.dialog_model_ctx, .size = 13.0f,
                                              .placeholder = "200000");
                                    cui_row(ui, .width = CUI_FILL, .gap = 8) {
                                        cui_spacer(ui);
                                        if (cui_button(ui, T(&state, UI_CANCEL))) {
                                            state.dlg.dialog_edit_index = -1;
                                            state.dlg.dialog_model_err[0] = 0;
                                            state.dlg.model_check_failed = false;
                                        }
                                        /* 0083 S6（3.5）：校验失败后的降级入口——
                                           不重发校验，直接带警示位写草稿，随应用落盘。 */
                                        if (!state.dlg.model_check && state.dlg.model_check_failed &&
                                            cui_button(ui, T(&state, UI_MODEL_SAVE_IGNORE))) {
                                            model_form_commit(&state, true);
                                        }
                                        if (cui_button(ui, T(&state, UI_MODEL_FORM_SAVE),
                                                       .variant = CUI_BUTTON_PRIMARY,
                                                       .loading = state.dlg.model_check != NULL)) {
                                            bool ok = state.dlg.dialog_model_id[0] &&
                                                state.dlg.dialog_model_key[0] &&
                                                (state.dlg.dialog_model_provider != FC_AGENT_CUSTOM ||
                                                 state.dlg.dialog_model_url[0]);
                                            if (ok && !state.dlg.model_check) {
                                                /* 可用后才允许保存：发起后台 1 token 测试请求，
                                                   完成帧再提交表单，期间按钮转圈不卡 UI */
                                                bool anth = state.dlg.dialog_model_provider == FC_AGENT_ANTHROPIC;
                                                char vbase[256];
                                                const char *base = state.dlg.dialog_model_url;
                                                if (!base[0]) {
                                                    snprintf(vbase, sizeof vbase, "%s",
                                                             anth ? "https://api.anthropic.com"
                                                                  : "https://api.openai.com/v1");
                                                    base = vbase;
                                                }
                                                state.dlg.model_check = fc_agent_check_start(
                                                    anth ? "anthropic" : "openai", base,
                                                    state.dlg.dialog_model_key, state.dlg.dialog_model_id);
                                                if (state.dlg.model_check) {
                                                    state.dlg.dialog_model_err[0] = 0;
                                                    state.dlg.model_check_failed = false;
                                                } else {
                                                    snprintf(state.dlg.dialog_model_err,
                                                             sizeof state.dlg.dialog_model_err, "%s",
                                                             T(&state, UI_CHECK_START_FAILED));
                                                }
                                            }
                                        }
                                    }
                                    if (state.dlg.model_check) {
                                        cui_text_ex(ui, T(&state, UI_MODEL_CHECKING),
                                            &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                                .size = 12.0f, .width = CUI_FILL });
                                    } else if (state.dlg.dialog_model_err[0]) {
                                        char vbuf[320];
                                        fc_format(vbuf, sizeof vbuf,
                                                  UI_MODEL_VALIDATE_FAIL,
                                                  state.dlg.dialog_model_err);
                                        cui_text_ex(ui, vbuf,
                                            &(cui_text_opts){ .color = CUI_COLOR_DANGER,
                                                .size = 12.0f, .width = CUI_FILL });
                                    }
                                    cui_text_ex(ui, T(&state, UI_AGENT_KEY_HINT),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 12.0f, .width = CUI_FILL });
                                }
                            }
                        } else if (state.dlg.options_page == 5) {
                            /* 0101：Git 从工具链页拆出独立导航页，控制工具链页
                               内容高度（默认窗口零裁剪约束）。 */
                            cui_text_ex(ui, T(&state, UI_GIT_PAGE_HINT),
                                        &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                            .size = 13.0f, .width = CUI_FILL });
                            cui_row(ui, .id = "opt-git", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_GIT_MENU));
                                cui_spacer(ui);
                                if (state.session.toolchains.git[0]) {
                                    char found[FC_PATH_CAP + 32];
                                    snprintf(found, sizeof found, "%s", state.session.toolchains.git);
                                    cui_text_ex(ui, found, &(cui_text_opts){
                                        .color = CUI_COLOR_TEXT_MUTED, .size = 13.0f,
                                        .nowrap = true, .width = CUI_FILL
                                    });
                                }
                            }
                            cui_row(ui, .id = "manual-git", .gap = 6, .width = CUI_FILL) {
                                /* 留空＝自动（环境变量 → 常见安装目录），不再把
                                   探测结果回填成固化配置。 */
                                cui_input(ui, "dialog-git", state.dlg.draft.git_path,
                                          sizeof state.dlg.draft.git_path,
                                          .size = 13.0f, .width = CUI_FILL,
                                          .placeholder = T(&state, UI_GIT_AUTO_HINT));
                                cui_push_id(ui, "browse-git");
                                bool browse_git = cui_button(ui, T(&state, UI_BROWSE), .size = CUI_SIZE_SM);
                                cui_pop_id(ui);
                                if (browse_git)
                                    fc_browse_tool_dir(T(&state, UI_GIT_PICK_GIT),
                                                       (const char *[]){ "git" }, 1,
                                                       state.dlg.draft.git_path, sizeof state.dlg.draft.git_path);
                            }
                        } else if (state.dlg.options_page == 6) {
                            /* 高级页（0105 S1，页号 0108 由 8 改 6）：dev_mode/log_level 收编进草稿模型，
                               "应用"落盘并触发 log_apply；"打开日志位置"是即时动作，
                               非设置项。 */
                            {
                                bool dev = state.dlg.draft.dev_mode != 0;
                                if (cui_switch(ui, T(&state, UI_DEV_MODE), &dev))
                                    state.dlg.draft.dev_mode = dev;
                            }
                            cui_row(ui, .id = "opt-log-level", .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_LOG_LEVEL));
                                cui_spacer(ui);
                                int lvl = state.dlg.draft.log_level;
                                const char *lvls[] = { T(&state, UI_LEVEL_ERROR), T(&state, UI_LEVEL_WARN),
                                                       T(&state, UI_LEVEL_INFO), T(&state, UI_LEVEL_DEBUG) };
                                if (cui_segmented(ui, "options-log-level", lvls, 4, &lvl))
                                    state.dlg.draft.log_level = lvl;
                            }
                            if (cui_button(ui, T(&state, UI_OPEN_LOG_FOLDER), .variant = CUI_BUTTON_SECONDARY))
                                fc_log_open_folder();
                        }
                    }
                }
                }
                cui_dialog_footer(ui) {
                    /* 0083 S1：IDEA 草稿式三钮。取消＝丢弃草稿零回写；应用＝
                       校验后回写并按真实变更触发副作用；确定＝应用成功才关窗。 */
                    if (cui_button(ui, T(&state, UI_CANCEL))) options_cancel(&state);
                    if (cui_button(ui, T(&state, UI_COMPILER_APPLY))) options_apply(&state, ui, false);
                    if (cui_button(ui, T(&state, UI_COMPILER_OK), .variant = CUI_BUTTON_PRIMARY))
                        options_apply(&state, ui, true);
                }
            }
            options_palette_restore(ui, opt_pal_save, opt_size_save);
            apply_radius(ui, &state.prefs.preferences);
        }
        /* 模型变更触发的重建确认压在选项窗之上：确定＝续做本次应用，
           取消＝中止应用、选项窗与草稿原样保留。
           0083 S4（7.2）：Agent 面板的模型切换复用本弹窗，文案与落地动作分流。 */
        int switch_pending = state.dlg.agent_switch_pending;
        cui_dialog(ui, T(&state, UI_AGENT_REBUILD_TITLE), &state.dlg.open[FC_DIALOG_AGENT_REBUILD],
                   .description = T(&state, switch_pending ? UI_AGENT_SWITCH_MSG
                                                           : UI_AGENT_REBUILD_MSG)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) {
                    state.dlg.open[FC_DIALOG_AGENT_REBUILD] = false;
                    state.dlg.options_pending_close = false;
                    state.dlg.agent_switch_pending = 0;
                }
                if (cui_button(ui, T(&state, UI_COMPILER_OK), .variant = CUI_BUTTON_PRIMARY)) {
                    state.dlg.open[FC_DIALOG_AGENT_REBUILD] = false;
                    if (switch_pending) {
                        state.dlg.agent_switch_pending = 0;
                        agent_switch_apply(&state, switch_pending - 1);
                    } else {
                        bool close = state.dlg.options_pending_close;
                        state.dlg.options_pending_close = false;
                        options_commit(&state, ui, close);
                    }
                }
            }
        }
}

static void draw_new_page_dialog(cui_ctx *ui) {
        /* 新建页同样无条件构建；kind 0/1 create untitled tabs, 2/3 run the
           project flow (0002). 计算放正文内，关闭时不做文件系统探测。 */
        cui_dialog(ui, T(&state, UI_NEW_PAGE_TITLE), &state.dlg.open[FC_DIALOG_NEW_PAGE], .width = 720,
                   .persistent = true) {
            bool file_kind = state.dlg.new_kind < 2 || state.dlg.new_kind == 4;
            fc_project_type page_type = state.dlg.new_kind == 3 ? FC_PROJECT_LIB : FC_PROJECT_APP;
            bool name_ok = fc_project_name_valid(state.dlg.wizard_name) == FC_OK;
            bool dir_ok = state.dlg.wizard_dir[0] != 0;
            bool exists = name_ok && dir_ok &&
                fc_project_target_exists(state.dlg.wizard_dir, state.dlg.wizard_name);
            bool can_create = file_kind || (name_ok && dir_ok && !exists);
            const char *name_error = NULL;
            if (state.dlg.wizard_name[0] && !name_ok) name_error = T(&state, UI_PROJECT_NAME_RULE);
            else if (exists) name_error = T(&state, UI_PROJECT_EXISTS);
            char preview[FC_PATH_CAP + 1024];
            preview[0] = 0;
            if (!file_kind && name_ok && dir_ok) {
                fc_project_desc desc;
                memset(&desc, 0, sizeof desc);
                snprintf(desc.dir, sizeof desc.dir, "%s", state.dlg.wizard_dir);
                snprintf(desc.name, sizeof desc.name, "%s", state.dlg.wizard_name);
                desc.type = page_type;
                desc.language = (fc_language)state.dlg.wizard_lang;
                desc.shared_lib = state.dlg.wizard_shared;
                char files[1024];
                char root[FC_PATH_CAP];
                project_root(root, sizeof root, state.dlg.wizard_dir, state.dlg.wizard_name);
                if (fc_project_preview(&desc, files, sizeof files) == FC_OK)
                    snprintf(preview, sizeof preview, "%s\n%s", root, files);
            }
            /* 正文高度跟随内容：能放下就不滚动、不裁剪，只有窗口真放不下
               (max_height) 才限高滚动，页脚常驻滚动区外；上限 = 视口−48
               (CUI 面板钳制线) − 170×字号（同选项页，防面板钳制后页脚溢出）。 */
            float scale = cui_theme_get(ui)->font_scale;
            float page_height = cui_viewport_size(ui).y - 48 - 170 * scale;
            if (page_height < 160 * scale) page_height = 160 * scale;
            float detail_width = fminf(720.0f, cui_viewport_size(ui).x - 32) - 48 - 180 - 12;
            cui_column(ui, .id = "new-scroll", .width = CUI_FILL, .max_height = page_height,
                       .scroll_y = true, .clip = true) {
                cui_row(ui, .id = "new-page-body", .gap = 12, .width = CUI_FILL,
                        .align = CUI_ALIGN_START) {
                    cui_column(ui, .gap = 2, .width = CUI_PX(180)) {
                        cui_nav_section(ui, T(&state, UI_FILE));
                        if (cui_nav_item(ui, T(&state, UI_NEW_C), .icon = CUI_ICON_FILE,
                                         .selected = state.dlg.new_kind == 0)) state.dlg.new_kind = 0;
                        if (cui_nav_item(ui, T(&state, UI_NEW_CPP), .icon = CUI_ICON_CODE,
                                         .selected = state.dlg.new_kind == 1)) state.dlg.new_kind = 1;
                        if (cui_nav_item(ui, T(&state, UI_NEW_MD), .icon = CUI_ICON_FILE_TEXT,
                                         .selected = state.dlg.new_kind == 4)) state.dlg.new_kind = 4;
                        cui_nav_section(ui, T(&state, UI_SECTION_PROJECT));
                        if (cui_nav_item(ui, T(&state, UI_APP_TYPE_TITLE), .icon = CUI_ICON_ROCKET,
                                         .selected = state.dlg.new_kind == 2)) state.dlg.new_kind = 2;
                        if (cui_nav_item(ui, T(&state, UI_LIB_TYPE_TITLE), .icon = CUI_ICON_LAYERS,
                                         .selected = state.dlg.new_kind == 3)) state.dlg.new_kind = 3;
                    }
                    cui_column(ui, .gap = 12, .width = CUI_FILL, .max_width = detail_width) {
                        const char *icon = state.dlg.new_kind == 0 ? CUI_ICON_FILE :
                            state.dlg.new_kind == 1 ? CUI_ICON_CODE :
                            state.dlg.new_kind == 4 ? CUI_ICON_FILE_TEXT :
                            state.dlg.new_kind == 2 ? CUI_ICON_ROCKET : CUI_ICON_LAYERS;
                        const char *title = T(&state,
                            state.dlg.new_kind == 0 ? UI_NEW_C :
                            state.dlg.new_kind == 1 ? UI_NEW_CPP :
                            state.dlg.new_kind == 4 ? UI_NEW_MD :
                            state.dlg.new_kind == 2 ? UI_APP_TYPE_TITLE : UI_LIB_TYPE_TITLE);
                        const char *intro = T(&state,
                            state.dlg.new_kind == 0 ? UI_C_FILE_DESC :
                            state.dlg.new_kind == 1 ? UI_CPP_FILE_DESC :
                            state.dlg.new_kind == 4 ? UI_MD_FILE_DESC :
                            state.dlg.new_kind == 2 ? UI_APP_TYPE_DESC : UI_LIB_TYPE_DESC);
                        cui_row(ui, .id = "new-heading", .gap = 8, .align = CUI_ALIGN_CENTER) {
                            cui_icon(ui, icon, 18.0f, CUI_COLOR_ACCENT);
                            cui_label(ui, title);
                        }
                        cui_text_ex(ui, intro, &(cui_text_opts){
                            .color = CUI_COLOR_TEXT_MUTED, .size = 13.0f, .width = CUI_FILL
                        });
                        if (file_kind) {
                            cui_card(ui, .id = "template", .width = CUI_FILL, .pad = 12,
                                     .muted = true) {
                                cui_column(ui, .gap = 6, .width = CUI_FILL) {
                                    cui_muted(ui, T(&state, UI_TEMPLATE_PREVIEW));
                                    cui_code(ui, fc_template_text(
                                        state.dlg.new_kind == 0 ? FC_C :
                                        state.dlg.new_kind == 1 ? FC_CPP : FC_MD));
                                }
                            }
                        } else {
                            cui_row(ui, .id = "new-lang", .gap = 10, .align = CUI_ALIGN_CENTER) {
                                cui_label(ui, T(&state, UI_LANGUAGE));
                                const char *project_langs[] = { "C", "C++" };
                                cui_segmented(ui, "new-lang", project_langs, 2, &state.dlg.wizard_lang);
                            }
                            if (state.dlg.new_kind == 3) {
                                cui_column(ui, .gap = 6, .width = CUI_FILL) {
                                    cui_label(ui, T(&state, UI_LIB_KIND_LABEL));
                                    cui_row(ui, .id = "new-libkind", .gap = 10, .width = CUI_FILL,
                                            .wrap = true, .align = CUI_ALIGN_STRETCH) {
                                        for (int k = 0; k < 2; ++k) {
                                            if (cui_card_begin(ui, &(cui_card_opts){
                                                    .id = k ? "shared" : "static",
                                                    .width = CUI_FILL, .min_width = 180,
                                                    .pad = 12, .gap = 6,
                                                    .selected = state.dlg.wizard_shared == k, .hoverable = true}))
                                                state.dlg.wizard_shared = k;
                                            cui_label(ui, T(&state, k ? UI_LIB_SHARED : UI_LIB_STATIC));
                                            cui_muted(ui, T(&state, k ? UI_SHARED_DESC : UI_STATIC_DESC));
                                            cui_card_end(ui);
                                        }
                                    }
                                }
                            }
                            cui_column(ui, .gap = 6, .width = CUI_FILL) {
                                cui_label(ui, T(&state, UI_PROJECT_NAME_LABEL));
                                cui_input(ui, "wizard-name", state.dlg.wizard_name, sizeof state.dlg.wizard_name,
                                          .size = 13.0f, .error = name_error,
                                          .hint = name_error ? NULL : T(&state, UI_PROJECT_NAME_RULE),
                                          .width = CUI_FILL);
                            }
                            cui_column(ui, .gap = 6, .width = CUI_FILL) {
                                cui_label(ui, T(&state, UI_PROJECT_LOCATION));
                                cui_row(ui, .id = "new-location", .gap = 6, .width = CUI_FILL) {
                                    cui_input(ui, "wizard-dir", state.dlg.wizard_dir, sizeof state.dlg.wizard_dir,
                                              .size = 13.0f, .width = CUI_FILL);
                                    if (cui_button(ui, T(&state, UI_BROWSE))) {
                                        char path[FC_PATH_CAP];
                                        if (fc_file_dialog(&(cui_file_dialog_opts){
                                                .kind = CUI_FILE_FOLDER, .title = T(&state, UI_OPEN_FOLDER_TITLE)
                                            }, path, sizeof path)) {
                                            size_t length = strlen(path);
                                            while (length > 1 && (path[length - 1] == '/' || path[length - 1] == '\\') &&
                                                   !(length == 3 && path[1] == ':')) path[--length] = 0;
                                            snprintf(state.dlg.wizard_dir, sizeof state.dlg.wizard_dir, "%s", path);
                                        }
                                    }
                                }
                                if (!dir_ok) cui_muted(ui, T(&state, UI_PROJECT_NO_DIR));
                            }
                            cui_card(ui, .id = "preview", .width = CUI_FILL, .pad = 12, .muted = true) {
                                cui_column(ui, .gap = 6, .width = CUI_FILL) {
                                    cui_muted(ui, T(&state, UI_PROJECT_PREVIEW));
                                    cui_code(ui, preview[0] ? preview : "—");
                                }
                            }
                            cui_muted(ui, T(&state, UI_WIZARD_HINT));
                        }
                    }
                }
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.open[FC_DIALOG_NEW_PAGE] = false;
                if (cui_button(ui, T(&state, UI_CREATE),
                               .disabled = !can_create, .variant = CUI_BUTTON_PRIMARY))
                    create_from_page(&state);
            }
        }
}

static void draw_git_dialogs(cui_ctx *ui) {
        /* Git init dialog */
        cui_dialog(ui, T(&state, UI_GIT_INIT_REPO), &state.dlg.open[FC_DIALOG_GIT_INIT],
                   .description = T(&state, UI_GIT_NO_REPO)) {
            cui_column(ui, .width = CUI_FILL, .gap = 8) {
                cui_muted(ui, T(&state, UI_GIT_INIT_REPO));
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.open[FC_DIALOG_GIT_INIT] = false;
                if (cui_button(ui, T(&state, UI_GIT_INIT_REPO), .variant = CUI_BUTTON_PRIMARY))
                    git_init_repo(&state);
            }
        }
        /* Git commit dialog */
        cui_dialog(ui, T(&state, UI_GIT_COMMIT_BTN), &state.dlg.open[FC_DIALOG_GIT_COMMIT],
                   .description = T(&state, UI_GIT_CHANGES)) {
            cui_column(ui, .width = CUI_FILL, .gap = 8) {
                cui_input(ui, "commit-msg-input", state.dlg.git_commit_msg, sizeof state.dlg.git_commit_msg,
                          .size = 13.0f, .width = CUI_FILL,
                          .placeholder = T(&state, UI_GIT_COMMIT_MSG));
            }
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.dlg.open[FC_DIALOG_GIT_COMMIT] = false;
                if (cui_button(ui, T(&state, UI_GIT_COMMIT_BTN), .variant = CUI_BUTTON_PRIMARY,
                               .disabled = state.dlg.git_op_job != NULL,
                               .loading = state.dlg.git_op_job && state.dlg.git_op_kind == FC_GIT_OP_COMMIT))
                    git_do_commit(&state);
            }
        }
        /* 0113（Git 异步化）：commit/push/pull 后台作业进度窗，镜像克隆对话框三段式
           （运行中＝取消钮＋进度条；失败＝红字摘要＋只读输出；成功/取消由 pump 自动关窗）。 */
        if (state.dlg.open[FC_DIALOG_GIT_OP]) {
            bool running = state.dlg.git_op_job != NULL;
            const char *op_title = T(&state,
                state.dlg.git_op_kind == FC_GIT_OP_PUSH ? UI_GIT_PUSH :
                state.dlg.git_op_kind == FC_GIT_OP_PULL ? UI_GIT_PULL : UI_GIT_COMMIT_BTN);
            cui_dialog(ui, op_title, &state.dlg.open[FC_DIALOG_GIT_OP],
                       .description = T(&state, running ? UI_GIT_OP_RUNNING : UI_GIT_OP_FAILED)) {
                if (running) {
                    cui_progress(ui, (float)state.dlg.git_op_pct / 100.0f,
                                 .indeterminate = state.dlg.git_op_pct <= 0,
                                 .show_value = state.dlg.git_op_pct > 0,
                                 .label = state.dlg.git_op_phase[0] ? state.dlg.git_op_phase : NULL,
                                 .width = CUI_FILL);
                } else {
                    if (state.dlg.git_op_err[0])
                        cui_text_ex(ui, state.dlg.git_op_err, &(cui_text_opts){
                            .size = 13.0f, .color = CUI_COLOR_DANGER, .width = CUI_FILL });
                    if (state.dlg.git_op_output[0])
                        cui_card(ui, .id = "git-op-out-card", .width = CUI_FILL, .pad = 8, .muted = true) {
                            cui_column(ui, .gap = 4, .width = CUI_FILL) {
                                cui_muted(ui, T(&state, UI_GIT_OP_OUTPUT));
                                cui_textarea(ui, "git-op-out", state.dlg.git_op_output,
                                             FC_OUTPUT_CAP, .read_only = true, .height = 168.0f);
                            }
                        }
                }
                cui_dialog_footer(ui) {
                    if (running) {
                        if (cui_button(ui, T(&state, state.dlg.git_op_cancelling
                                                       ? UI_GIT_OP_CANCELLING : UI_GIT_OP_CANCEL),
                                       .variant = CUI_BUTTON_DANGER, .disabled = state.dlg.git_op_cancelling)) {
                            fc_git_op_cancel(state.dlg.git_op_job);
                            state.dlg.git_op_cancelling = true;
                        }
                    } else if (cui_button(ui, T(&state, UI_GIT_OP_CLOSE), .variant = CUI_BUTTON_PRIMARY)) {
                        state.dlg.open[FC_DIALOG_GIT_OP] = false;
                    }
                }
            }
        }
}


/* 0111（0005 §十二 P2）：非调试档血统产物上按 F9 的三分支确认——
   重新构建并调试走 job 的强制调试档＋续启；仍用当前产物＝明知无 -g
   也启动（断点失效场景由调试器状态行提示）；取消＝什么都不做。 */
static void draw_debug_rebuild_dialog(cui_ctx *ui) {
        cui_dialog(ui, T(&state, UI_DEBUG_REBUILD_TITLE),
                   &state.dlg.open[FC_DIALOG_DEBUG_REBUILD],
                   .description = T(&state, UI_DEBUG_REBUILD_MSG)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL)))
                    state.dlg.open[FC_DIALOG_DEBUG_REBUILD] = false;
                if (cui_button(ui, T(&state, UI_DEBUG_USE_CURRENT))) {
                    state.dlg.open[FC_DIALOG_DEBUG_REBUILD] = false;
                    if (fc_dbgui_alive()) message_text(&state, UI_DEBUG_BUSY);
                    else debug_launch_product(&state);
                }
                if (cui_button(ui, T(&state, UI_DEBUG_REBUILD_RUN),
                               .variant = CUI_BUTTON_PRIMARY)) {
                    state.dlg.open[FC_DIALOG_DEBUG_REBUILD] = false;
                    if (job_busy(&state)) return;
                    if (state.dlg.debug_rebuild_project) {
                        if (job_start(&state, NULL, 0, 1, 1)) show_bottom(&state, 0);
                    } else {
                        editor_tab *tab = current(&state);
                        if (job_start(&state, tab, 0, 0, 1)) show_bottom(&state, 0);
                    }
                }
            }
        }
}

/* 0112（0005 §227 P2）：载荷校验失败的一次性提示（pump 只开一次）。 */
static void draw_payload_dialog(cui_ctx *ui) {
    if (!state.dlg.open[FC_DIALOG_PAYLOAD_VERIFY]) return;
    char desc[256];
    fc_format(desc, sizeof desc, UI_PAYLOAD_VERIFY_DESC,
              state.dlg.payload.missing, state.dlg.payload.mismatched);
    cui_dialog(ui, T(&state, UI_PAYLOAD_VERIFY_TITLE),
               &state.dlg.open[FC_DIALOG_PAYLOAD_VERIFY],
               .description = desc) {
        cui_column(ui, .width = CUI_FILL, .gap = 6) {
            for (int i = 0; i < state.dlg.payload.bad_count && i < 3; i++)
                cui_text_ex(ui, state.dlg.payload.bad_sample[i],
                            &(cui_text_opts){ .color = CUI_COLOR_TEXT_MUTED,
                                .size = 12.0f, .width = CUI_FILL, .nowrap = true });
        }
        cui_dialog_footer(ui) {
            if (cui_button(ui, T(&state, UI_PAYLOAD_VERIFY_OK), .variant = CUI_BUTTON_PRIMARY))
                state.dlg.open[FC_DIALOG_PAYLOAD_VERIFY] = false;
        }
    }
}

static void draw_frame(cui_ctx *ui, void *user);
static void draw_welcome_frame(cui_ctx *ui, void *user);

/* Compute a default window size that fits the primary screen: 80% of the
   screen, capped at max_w x max_h, with a minimum of min_w x min_h.
   The window is centered both horizontally and vertically.
   On Windows, placement coordinates are in physical pixels and
   cui_app_desc size is in logical points; on macOS both are in points. */
static void compute_window_geometry(cui_window_placement *pl,
                                   int max_w, int max_h, int min_w, int min_h) {
    int screen_w = 1920, screen_h = 1080;
    float scale = 1.0f;

#if defined(_WIN32)
    SetProcessDPIAware();
    screen_w = GetSystemMetrics(SM_CXSCREEN);
    screen_h = GetSystemMetrics(SM_CYSCREEN);
    HDC dc = GetDC(NULL);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    if (dpi > 0) scale = (float)dpi / 96.0f;
#elif defined(__APPLE__)
    CGDirectDisplayID display = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(display);
    screen_w = (int)bounds.size.width;
    screen_h = (int)bounds.size.height;
#endif

    int win_w = (int)(screen_w / scale * 0.8f);
    int win_h = (int)(screen_h / scale * 0.8f);
    if (win_w > max_w) win_w = max_w;
    if (win_h > max_h) win_h = max_h;
    if (win_w < min_w) win_w = min_w;
    if (win_h < min_h) win_h = min_h;

    pl->width = win_w;
    pl->height = win_h;
    pl->state = CUI_WINDOW_NORMAL;
    pl->has_position = true;

#if defined(_WIN32)
    pl->x = (int)((screen_w - win_w * scale) / 2.0f);
    pl->y = (int)((screen_h - win_h * scale) / 2.0f);
#else
    pl->x = (screen_w - win_w) / 2;
    pl->y = (screen_h - win_h) / 2;
#endif
}

/* 0083 S2：两阶段共用的建窗配方——摆放、主题、字体、文本缩放与帧回调。
   快捷键挂载只属于主窗口；欢迎态的接线由页内点击直接驱动。 */
static cui_app *create_app_window(app_state *a, const cui_window_placement *placement, bool main_window) {
#if defined(_WIN32)
    /* 0130（0010）：主窗自绘标题条；欢迎窗保持系统标题栏（0009 口径） */
    bool self_caption = main_window;
#elif defined(__APPLE__) && !defined(CUI_NO_APP)
    bool self_caption = main_window;   /* 0130：macOS 主窗自绘标题条 */
#else
    bool self_caption = false;
#endif
    cui_app *w = cui_app_create(&(cui_app_desc){
        .title = fc_brand_title(),
        .self_caption = self_caption,
        .placement = placement,
        .follow_system_theme = a->prefs.preferences.theme == UI_THEME_SYSTEM,
        .theme = a->prefs.preferences.theme == UI_THEME_DARK ? CUI_THEME_DARK : CUI_THEME_LIGHT });
    if (!w) return NULL;
    if (fc_font_setup(cui_app_ui(w)) == FC_FONT_MISSING) {
        fprintf(stderr, "Fangcun: assets/fonts/SarasaFixedSC-Regular.ttf is required\n");
        cui_app_destroy(w);
        return NULL;
    }
    apply_text_scale(a, cui_app_ui(w));
    apply_radius(cui_app_ui(w), &a->prefs.preferences);
    fc_editor_font_apply(cui_app_ui(w), a->prefs.preferences.font_family);
    if (main_window) fc_shortcut_attach(cui_app_ui(w), &a->session.shortcuts);
    /* 0130：帧回调以 app 为 user，供自绘标题条取原生句柄 */
    cui_app_set_frame_callback(w, main_window ? draw_frame : draw_welcome_frame, w);
    return w;
}

/* 0083 S2：欢迎态唯一载体是独立欢迎窗口（1100×720，版式冻结）。
   返回 1＝新建/打开/克隆/最近已在工作窗内定下工作区，0＝未做选择关窗（退出），
   -1＝建窗失败（致命）。对话框取消一律留在本循环，workspace 落定才离开（0080 口径）。 */
static int run_welcome_window(app_state *a) {
    cui_window_placement wpl;
    compute_window_geometry(&wpl, 1100, 720, 760, 520);
    cui_app *wapp = create_app_window(a, &wpl, false);
    if (!wapp) { FC_LOGE("app", "welcome window create failed"); return -1; }
#ifdef __APPLE__
    fc_chrome_macos_preflight();   /* 0129：CUI 建窗已实现系统菜单，立即校正标题 */
#endif
    FC_LOGI("app", "welcome window ready");
    while (cui_app_frame(wapp)) {
        draw_welcome_frame(cui_app_ui(wapp), NULL);
        if (a->session.workspace[0]) break;
    }
    bool chosen = a->session.workspace[0] != '\0';
    FC_LOGI("app", "welcome loop end chosen=%d", (int)chosen);
    cui_app_destroy(wapp);
    return chosen ? 1 : 0;
}

/* 0083 S2：主窗口阶段循环。返回 0＝用户退出，1＝关闭文件夹回欢迎阶段，
   -1＝窗口重建失败（致命）。 */
static int run_workspace_phase(app_state *a, const cui_window_placement *placement) {
    for (;;) {
        if (!cui_app_frame(app)) {
            if (getenv("CUI_SCREENSHOT") || !handle_window_close(a)) return 0;
            /* Hide the old window before creating the new one, so there
               is no black gap between destroy and create. */
#if defined(_WIN32)
            void *old_hwnd = cui_app_native_window(app);
            if (old_hwnd) ShowWindow((HWND)old_hwnd, SW_HIDE);
#endif
            cui_app *new_app = create_app_window(a, placement, true);
            if (!new_app) return -1;
            cui_app_destroy(app);
            app = new_app;
            continue;
        }
        draw_frame(cui_app_ui(app), NULL);
        if (a->session.back_to_welcome) {
            a->session.back_to_welcome = false;
            return 1;
        }
    }
}

static int fangcun_main(void) {
    state.session.active = -1;
    state.session.pending_close = -1;
    state.ui.sidebar_ratio = 0.22f;
    state.ui.bottom_ratio = 0.68f; /* content-v split: fraction of the top pane */
    state.ui.agent_ratio = 0.70f; /* editor:agent split; ratio is the editor pane's share */
    state.ui.agent_panel_visible = false;   /* 0083 S4（7.1）：默认收起，工作区状态可覆盖 */
    state.ui.project_panel_visible = true;
    state.ui.git_panel_visible = false;
    state.ui.bottom_visible = false;
    state.ui.bottom_tab = 0;
    state.session.last_message_key = UI_TEXT_COUNT;
    state.prefs.preferences = ui_default_settings();
    state.prefs.preferences_ready = ui_settings_path(state.prefs.preferences_path, sizeof state.prefs.preferences_path);
    if (state.prefs.preferences_ready)
        state.prefs.preferences_ready = ui_load_settings_migrating(state.prefs.preferences_path, &state.prefs.preferences);
    {   /* 语言激活链：偏好 code → 系统 locale → 内置默认 */
        const fc_bundle *lb = fc_bundle_find(state.prefs.preferences.lang_code);
        if (!lb) {
            char os_code[32];
            lb = fc_bundle_find(fc_locale_default_code(os_code, sizeof os_code));
        }
        if (!lb) lb = fc_bundle_builtin(0);
        fc_bundle_activate(lb);
    }
#ifdef __APPLE__
    fc_chrome_macos_preflight();   /* 0129：在首窗实现菜单栏前按语言定好 app 菜单名 */
#endif
    /* Diagnostic log: developer mode setting plus environment overrides. */
    log_apply(&state);
    FC_LOGI("app", "start");
    welcome_refresh_branches(&state);
    if (!state.prefs.preferences.cc_path[0] && !state.prefs.preferences.cxx_path[0] &&
        !state.prefs.preferences.cmake_path[0])
        rescan_toolchains(&state);
    /* 0112（0005 §五约束 3）：启动即触发载荷后台校验，完成前不阻塞进窗。 */
    payload_verify_start();
    state.ui.text_zoom_step = state.prefs.preferences.text_zoom;
    state.agent.agent_model_sel = state.prefs.preferences.default_model;
    state.ui.wrap_view = -1;   /* the View-menu toggle starts by following settings */
    /* Test hook: a screenshot run can force a page/kind for visual smoke. */
    if (getenv("FC_SMOKE_PAGE")) {
        switch (getenv("FC_SMOKE_PAGE")[0]) {
        case 'n': open_new_page(&state, atoi(getenv("FC_SMOKE_PAGE") + 1)); break;
        case 'o': open_options(&state);   /* 走正式入口：草稿快照、工具链兜底扫描 */
                  options_goto(&state, atoi(getenv("FC_SMOKE_PAGE") + 1));
                  if (getenv("FC_SMOKE_SEARCH"))
                      snprintf(state.dlg.opt_search, sizeof state.dlg.opt_search, "%s",
                               getenv("FC_SMOKE_SEARCH"));
                  break;
        case 'c': state.dlg.open[FC_DIALOG_CLONE] = true;
                  snprintf(state.dlg.clone_url, sizeof state.dlg.clone_url, "%s",
                           getenv("FC_SMOKE_PAGE") + 1); break;
        case 'f': open_path(&state, getenv("FC_SMOKE_PAGE") + 1); break;
        }
    }

    /* === 两阶段生命周期（0083 S2，仿 IDEA）===
       默认先停在独立欢迎窗口；新建/打开/克隆/最近真正定下工作区后
       才创建主窗进入工作区阶段（无中间态主窗闪烁）。"关闭文件夹"
       ＝销毁主窗回欢迎窗，状态复位走 close_folder 单入口。
       截图冒烟与"启动打开上次项目"开关直接进工作区阶段。 */
    bool direct_workspace = false;
    if (getenv("FC_SMOKE_WORKSPACE")) {
        open_workspace(&state, getenv("FC_SMOKE_WORKSPACE"));
        if (state.git.git_state.is_repo) {
            state.ui.git_panel_visible = true;
            show_bottom(&state, 2);
        }
        if (getenv("FC_SMOKE_CLOSE_FOLDER")) close_folder(&state);
        direct_workspace = true;
    } else if (startup_open_last_project(&state)) {
        direct_workspace = true; /* 设置允许且上次项目仍存在：跳过欢迎窗口。 */
    }

    cui_window_placement placement;
    compute_window_geometry(&placement, 1200, 780, 800, 500);
    int fatal = 0;
    for (;;) {
        if (!direct_workspace) {
            int wrc = run_welcome_window(&state);
            if (wrc < 0) { fatal = 1; break; }
            if (wrc == 0) return 0; /* 未做选择关窗：无工作区可落盘，直接退出 */
        }
        direct_workspace = false;
        app = create_app_window(&state, &placement, true);
        if (!app) { FC_LOGE("app", "main window create failed"); fatal = 1; break; }
#if defined(__APPLE__) && !defined(CUI_NO_APP)
        /* 0129：主窗阶段把七菜单桥接到系统菜单栏；重建幂等，回欢迎再进主窗可重入。 */
        if (fc_chrome_get_mode() == FC_CHROME_NATIVE_MENUBAR &&
            fc_chrome_macos_install(fc_menus, FC_MENU_COUNT(fc_menus), &g_menu_host, &g_mac_hooks))
            g_native_menubar = true;
#endif
        int rc = run_workspace_phase(&state, &placement);
        if (rc != 1) { fatal = rc < 0; break; }
        /* 关闭文件夹回欢迎阶段：先藏旧窗再销毁，避免与欢迎窗之间的黑缝。 */
#if defined(_WIN32)
        void *old_hwnd = cui_app_native_window(app);
        if (old_hwnd) ShowWindow((HWND)old_hwnd, SW_HIDE);
#endif
        cui_app_destroy(app);
        app = NULL;
    }
    ws_persist(&state);
    fc_term_stop();  /* 0123：退出前收终端会话与 worker 线程 */
    for (int i = 0; i < state.session.count; i++) free(state.session.tabs[i]);
    fc_agent_destroy(state.agent.agent);
    state.agent.agent = NULL;
    fc_agent_store_close(state.agent.agent_store);
    state.agent.agent_store = NULL;
    if (app) cui_app_destroy(app);
    return fatal ? 1 : 0;
}

#if defined(_WIN32)
/* 闪退取证：把未处理异常的异常码与故障地址（相对模块基址的 RVA）写进日志，
   可在构建机上用 llvm-addr2line 对同一次构建的 fangcun.exe 还原到函数行。 */
static LONG WINAPI fc_exception_filter(EXCEPTION_POINTERS *info) {
    DWORD code = info->ExceptionRecord->ExceptionCode;
    void *addr = info->ExceptionRecord->ExceptionAddress;
    unsigned long rva = 0;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery(addr, &mbi, sizeof mbi))
        rva = (unsigned long)((size_t)addr - (size_t)mbi.AllocationBase);
    FC_LOGE("crash", "exception code=0x%08lx fault=+0x%lx", (unsigned long)code, rva);
    /* 栈溢出场景下 EXCEPTION_EXECUTE_HANDLER 的展开会二次故障、进程滞留不退；
       记完日志直接 ExitProcess，保证不产生僵尸进程。 */
    ExitProcess(code);
    return EXCEPTION_EXECUTE_HANDLER; /* 不可达 */
}
#endif

int main(void) {
#if defined(_WIN32)
    SetUnhandledExceptionFilter(fc_exception_filter);
#endif
    int rc = fangcun_main();
    FC_LOGI("app", "exit rc=%d", rc);
    fc_log_close();
    return rc;
}

/* Also runs from inside the backend's modal resize loop (cui_app_set_frame_callback):
   while the main loop is blocked there, CUI re-runs this frame with the new viewport
   instead of replaying stale draw data, so the picture follows the window being dragged. */

/* 0083 S2：两阶段共用的弹层与每帧驱动。弹层相对顺序与 P3 分层约束一致，
   欢迎窗与主窗都挂同一份，避免两套弹窗清单漂移。 */
static void draw_shared_dialogs(cui_ctx *ui) {
        cui_dialog(ui, T(&state, UI_EXIT_TITLE), &state.session.confirm_exit,
                   .description = T(&state, UI_EXIT_DESC)) {
            cui_dialog_footer(ui) {
                if (cui_button(ui, T(&state, UI_CANCEL))) state.session.confirm_exit = false;
                if (cui_button(ui, T(&state, UI_DISCARD_EXIT), .variant = CUI_BUTTON_DANGER)) {
                    state.session.exit_approved = true;
                    state.session.confirm_exit = false;
                    cui_app_quit(app);
                }
                if (cui_button(ui, T(&state, UI_SAVE_ALL_EXIT), .variant = CUI_BUTTON_PRIMARY)) {
                    if (save_all(&state)) {
                        state.session.exit_approved = true;
                        state.session.confirm_exit = false;
                        cui_app_quit(app);
                    }
                }
            }
        }
        draw_clone_dialog(ui);
        /* 气泡缩略图点开：CUI 现成的可缩放平移图片查看器。 */
        cui_dialog(ui, T(&state, UI_AGENT_IMG_VIEW), &state.agent.image_view_open,
                   .width = 680, .persistent = true) {
            int iw = 0, ih = 0;
            cui_texture tex = fc_tex_get(ui, state.agent.image_view_path, &iw, &ih);
            if (tex)
                cui_image_viewer_ex(ui, "agent-image-viewer", tex, iw, ih,
                                    &state.agent.image_view, NULL);
            else
                cui_muted(ui, T(&state, UI_AGENT_IMG_BAD));
        }
        draw_confirm_dialogs(ui);
        draw_debug_rebuild_dialog(ui);
        draw_payload_dialog(ui);
        ws_draw_dialogs(ui, &state);
        /* 模型可用性后台校验：完成帧提交表单或显示失败原因；对话框关闭则丢弃结果 */
        if (state.dlg.model_check) {
            char verr[256] = "";
            int vres = fc_agent_check_poll(state.dlg.model_check, verr, sizeof verr);
            if (vres) {
                if (vres == 1) {
                    if (state.dlg.open[FC_DIALOG_OPTIONS] && state.dlg.dialog_edit_index >= 0)
                        model_form_commit(&state, false);
                } else {
                    snprintf(state.dlg.dialog_model_err, sizeof state.dlg.dialog_model_err,
                             "%s", verr);
                    state.dlg.model_check_failed = true;   /* 0083 S6：出降级入口 */
                }
                fc_agent_check_free(state.dlg.model_check);
                state.dlg.model_check = NULL;
            } else if (!state.dlg.open[FC_DIALOG_OPTIONS]) {
                fc_agent_check_free(state.dlg.model_check);
                state.dlg.model_check = NULL;
            }
        }
        draw_options_dialog(ui);
        draw_new_page_dialog(ui);
        draw_git_dialogs(ui);
        /* 首帧完成标记：闪退取证用，区分“崩在首帧内”与“崩在后续帧”。 */
        static bool first_frame_logged;
        if (!first_frame_logged) {
            first_frame_logged = true;
            FC_LOGI("app", "first frame done");
        }
}

/* 0083 S2：欢迎态唯一载体是独立欢迎窗口——无菜单栏、状态栏与编辑器区，
   仅欢迎页本体＋共用弹层（设置齿轮、新建向导、克隆都挂这里）。 */
static void draw_welcome_frame(cui_ctx *ui, void *user) {
    (void)user;
        job_pump(&state);
        payload_pump(&state);   /* 0112：欢迎窗阶段同样消费载荷校验结果 */
        git_op_pump(&state);    /* 0113：欢迎窗阶段同样消费 Git 作业终态 */
        draw_welcome_page(ui, &state);
        draw_shared_dialogs(ui);
}

static void draw_frame(cui_ctx *ui, void *user) {
    /* 0130 修复：主循环以 user=NULL 直调本函数（run_workspace_phase），
       早前用 user 取 app 会遮蔽全局 app 使标题条分支恒不执行、工具条顶到
       红绿灯下；工作区阶段内全局 app 恒存活，模态重入亦可安全取用。 */
    (void)user;
        /* 构建/运行任务每帧先推进：镜像流式输出、切换标签、收尾回收结果。 */
        job_pump(&state);
        payload_pump(&state);   /* 0112：载荷校验终态消费（开一次性失败提示） */
        git_op_pump(&state);    /* 0113：Git 作业进度回投与终态消费 */
        /* F5, like the menu/toolbar, is available even while the editor has focus.
           CUI's own find/copy/undo bindings are untouched. */
        fc_action_hints hints;
        build_action_hints(&hints);
        fc_action shortcut = fc_shortcut_poll(&state.session.shortcuts,
                                               state.session.confirm_close || state.session.confirm_exit ||
                                               state.dlg.confirm_close_all || state.dlg.confirm_close_folder ||
                                               state.dlg.confirm_ws_switch || state.dlg.disk_conflict ||
                                               state.dlg.confirm_reload ||
                                               state.dlg.open[FC_DIALOG_NEW_PAGE] || state.dlg.open[FC_DIALOG_OPTIONS] ||
                                               state.dlg.open[FC_DIALOG_AGENT_REBUILD] ||
                                               state.dlg.open[FC_DIALOG_DEBUG_REBUILD] ||
                                               state.dlg.open[FC_DIALOG_PAYLOAD_VERIFY] ||
                                               state.dlg.open[FC_DIALOG_WS_NAME_FILE] || state.dlg.open[FC_DIALOG_WS_NAME_FOLDER] ||
                                               state.dlg.open[FC_DIALOG_WS_RENAME] || state.dlg.open[FC_DIALOG_WS_DELETE]);
        if (shortcut != FC_ACTION_NONE) perform_action(&state, ui, shortcut);
        bool toolbar_in_row = false;   /* macOS 单行顶栏已在行内画过工具条 */
#if defined(_WIN32)
        /* 0130（0010 阶段2a）：Win 自绘标题条替代窗内菜单栏（≡ 折叠菜单）。
           app 取文件级全局（5bf6a45 修复后不再经 user 形参）。 */
        if (app) {
            /* 0133：品牌文字移入标题条左端品牌区，此串只传工作区目录名；
               原"品牌 · 路径"前缀会与品牌区重复。路径以分隔符结尾时回退全串。 */
            char cap_title[128];
            const char *ws = state.session.workspace;
            cap_title[0] = 0;
            if (ws && ws[0]) {
                const char *base = ws;
                for (const char *p = ws; *p; p++)
                    if (*p == '/' || *p == '\\') base = p + 1;
                if (!*base) base = ws;
                snprintf(cap_title, sizeof cap_title, "%s", base);
            }
            fc_chrome_win32_draw_title_bar(ui, app, &g_menu_host, fc_menus,
                                          FC_MENU_COUNT(fc_menus), cap_title);
        }
#elif defined(__APPLE__) && !defined(CUI_NO_APP)
        /* 0130（0010 阶段2b，IDEA 式单行）：红绿灯在左让位 80px，工具条按钮同行
           续排；右端不再显示品牌与路径文案，改画右侧按钮组（← → 导航占位、
           三枚面板开关、分隔线、选项）。带高 36 由 CUI cocoa 补丁分流：
           带内命中交互件走点击，空白处拖动/双击缩放。 */
        if (app) {
            cui_row(ui, .id = "fc-mac-topbar", .width = CUI_FILL,
                    .pad_left = 80, .pad_right = 12, .gap = 12,
                    .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_BETWEEN) {
                draw_toolbar(ui, &hints);
                cui_row(ui, .id = "fc-mac-tray", .gap = 4, .align = CUI_ALIGN_CENTER) {
                    /* 0132：右端六图标组提公共函数（与 Windows 标题条共用），
                       外观与接线零变化。 */
                    fc_caption_tools(ui, NULL, NULL);
                }
            }
            toolbar_in_row = true;
            cui_app_set_caption_band(app, 36);
        }
#else
        if (!g_native_menubar) draw_menubar(ui, &hints); /* 0129：菜单已上移系统菜单栏 */
#endif
        if (!toolbar_in_row) draw_toolbar(ui, &hints);
        draw_main_layout(ui);
        draw_status_bar(ui);
        draw_shared_dialogs(ui);
}
