/* 0009 阶段0：统一窗口外壳接口。菜单内容模型化 + 通用菜单栏渲染器；
 * 平台差异（macOS 全局菜单栏 / Win 自绘标题条 / Linux 内容条）在后续阶段
 * 经 fc_chrome_mode 分实现，本阶段各平台行为一致（窗内菜单栏）。 */
#ifndef FC_CHROME_H
#define FC_CHROME_H

#include "cui.h"
#include "i18n.h"
#include "shortcuts.h"

typedef enum {
    FC_CHROME_NATIVE_MENUBAR, /* macOS：菜单在系统菜单栏（阶段1） */
    FC_CHROME_SELF_DRAWN,     /* Windows：自绘标题条＋折叠菜单（阶段2） */
    FC_CHROME_NATIVE_DECOR    /* Linux 过渡：WM 装饰＋内容条折叠菜单（阶段3） */
} fc_chrome_mode;

fc_chrome_mode fc_chrome_get_mode(void);

/* 动态快捷键槽位：宿主按帧解析为实际文本（如 "Cmd N"）。
 * NONE 必须为 0，让未显式赋槽位的表项默认无动态快捷键。 */
enum {
    FC_HINT_NONE = 0,
    FC_HINT_NEW, FC_HINT_OPEN, FC_HINT_OPEN_FOLDER, FC_HINT_SAVE, FC_HINT_CLOSE,
    FC_HINT_OUTPUT, FC_HINT_ZOOM_IN, FC_HINT_ZOOM_OUT, FC_HINT_ZOOM_RESET,
    FC_HINT_TAB_NEXT, FC_HINT_TAB_PREV
};

typedef enum {
    FC_MENU_NORMAL,
    FC_MENU_SPECIAL /* 渲染交给宿主 special 回调（如文件›最近打开子菜单） */
} fc_menu_item_kind;

typedef struct fc_menu_item_def {
    ui_text_key label_key;
    ui_text_key label_key_alt;        /* alt_pred 为真时改用此键（动态文案） */
    const char *shortcut;             /* 静态快捷键文本；无则 NULL */
    const char *mod_hint;             /* 主修饰键快捷键后缀（如 "Z"）；无则 NULL */
    int hint_slot;                    /* FC_HINT_* 动态槽位；无则 FC_HINT_NONE */
    fc_action action;                 /* 命中后派发；FC_ACTION_NONE＝不派发 */
    fc_menu_item_kind kind;
    bool separator_before;
    bool (*alt_pred)(const void *app);    /* 动态文案条件 */
    bool (*disabled)(const void *app);
    bool (*checked)(const void *app);
    bool (*visible)(const void *app);     /* NULL＝恒显示 */
} fc_menu_item_def;

typedef struct fc_menu_def {
    ui_text_key title_key;
    const fc_menu_item_def *items;
    int count;
} fc_menu_def;

/* 宿主回调表：main.c 以 app_state 实例化；app 对 fc_chrome 不透明。 */
typedef struct fc_chrome_host {
    const void *app;
    const char *(*hint)(const void *app, int slot);
    void (*special)(cui_ctx *ui, const void *app, const fc_menu_item_def *item);
    void (*activate)(cui_ctx *ui, const void *app, fc_action action);
    /* 0132：标题条右端工具组（六图标），由宿主绘制；out_left 回填组最左缘 x，
     * 供 Windows 标题条把可点击区并入命中区上报。NULL＝不绘制。 */
    void (*caption_tools)(cui_ctx *ui, const void *app, float *out_left);
} fc_chrome_host;

/* 立即模式渲染入口：每帧由宿主帧回调调用。 */
void fc_chrome_draw_menu_bar(cui_ctx *ui, const fc_chrome_host *host,
                             const fc_menu_def *menus, int count);

#ifdef __APPLE__
/* 阶段1：macOS 系统菜单栏桥接（fc_chrome_macos.m）。宿主在主窗建窗成功后
 * 安装；命中动作经 queue_action 写入 shortcuts.pending 单通道回投帧循环，
 * 桥接侧不直接触碰 cui 帧上下文。 */
typedef struct fc_chrome_macos_hooks {
    void (*queue_action)(fc_action action);
    int (*recent_count)(void);
    const char *(*recent_get)(int i);
    void (*recent_open)(const char *path);
    void (*recent_clear)(void);
} fc_chrome_macos_hooks;

bool fc_chrome_macos_install(const fc_menu_def *menus, int count,
                             const fc_chrome_host *host,
                             const fc_chrome_macos_hooks *hooks);
/* 语言/结构变化后重建主菜单顶层与各子菜单委托。 */
void fc_chrome_macos_rebuild(void);
/* 按活动语言设置 app 菜单显示名（中文"方寸"/英文"Fangcun"）：
   覆写 CFBundleName 与进程名，若菜单栏已存在（CUI 或桥接所建）则同步首项标题。 */
void fc_chrome_macos_preflight(void);
/* 0130（0010 阶段2b）：macOS 顶栏为 IDEA 式单行（红绿灯让位＋工具条＋标题右端），
   布局内联在 main.c draw_frame 的 macOS 分支，无独立绘制入口。 */
#endif /* __APPLE__ */

#ifdef _WIN32
/* 0130（0010 阶段2a）：Windows 自绘标题条。draw_frame 首调绘制（流式首元素，
 * 下方工具条/主布局/状态栏自然顺延）；命中区每帧上报给 CUI。标题文案由宿主
 * 每帧传入（如"方寸C · 工作区名"）。折叠菜单为 IDEA 式单一合并浮层。 */
void fc_chrome_win32_draw_title_bar(cui_ctx *ui, void *app,
                                    const fc_chrome_host *host,
                                    const fc_menu_def *menus, int count,
                                    const char *title);
#endif /* _WIN32 */

#endif /* FC_CHROME_H */
