#ifndef FANGCUN_SHORTCUTS_H
#define FANGCUN_SHORTCUTS_H

#include "cui.h"
#include <stdbool.h>

typedef enum {
    FC_ACTION_NONE = 0,
    FC_ACTION_NEW_C, FC_ACTION_NEW_CPP, FC_ACTION_OPEN_FILE, FC_ACTION_OPEN_FOLDER,
    FC_ACTION_SAVE, FC_ACTION_SAVE_ALL, FC_ACTION_RELOAD,
    FC_ACTION_CLOSE_TAB, FC_ACTION_CLOSE_ALL, FC_ACTION_CLOSE_FOLDER,
    FC_ACTION_COMPILE, FC_ACTION_BUILD_RUN,
    /* 0083 S3：输出显示/隐藏合并为单项切换，删除 SHOW/HIDE 两个死动作。 */
    FC_ACTION_TOGGLE_OUTPUT,
    FC_ACTION_ZOOM_IN, FC_ACTION_ZOOM_OUT, FC_ACTION_ZOOM_RESET,
    FC_ACTION_TAB_NEXT, FC_ACTION_TAB_PREV,
    FC_ACTION_TOGGLE_PROJECT_PANEL,
    FC_ACTION_TOGGLE_SOFT_WRAP, FC_ACTION_TOGGLE_MD_PREVIEW,
    FC_ACTION_OPTIONS, FC_ACTION_ABOUT,
    FC_ACTION_EXIT,
    FC_ACTION_GIT_PANEL, FC_ACTION_GIT_LOG, FC_ACTION_GIT_INIT,
    FC_ACTION_GIT_STAGE_ALL, FC_ACTION_GIT_PUSH, FC_ACTION_GIT_PULL,
    /* 0103 R4：调试动作。F8/F10/F11/Shift+F5 对齐 gdb 习惯族。 */
    FC_ACTION_DEBUG_START, FC_ACTION_DEBUG_CONTINUE, FC_ACTION_DEBUG_STEP_OVER,
    FC_ACTION_DEBUG_STEP_INTO, FC_ACTION_DEBUG_STOP,
    /* 0083 S3：编辑菜单动作（命令延后回投编辑器作用域）与 Agent 面板开关。 */
    FC_ACTION_EDIT_UNDO, FC_ACTION_EDIT_REDO, FC_ACTION_EDIT_CUT, FC_ACTION_EDIT_COPY,
    FC_ACTION_EDIT_PASTE, FC_ACTION_EDIT_PASTE_PLAIN, FC_ACTION_EDIT_SELECT_ALL,
    FC_ACTION_EDIT_FIND, FC_ACTION_TOGGLE_AGENT,
    /* 0123：内嵌终端标签开关（Alt+T；避开 Cmd/Ctrl+T 的既有习惯）。 */
    FC_ACTION_TERM,
    /* 0125：rail 下半区按页签切换底部工具窗（构建/运行/调试）；
       终端与提交记录复用 FC_ACTION_TERM／FC_ACTION_GIT_LOG。 */
    FC_ACTION_BOTTOM_BUILD, FC_ACTION_BOTTOM_RUN, FC_ACTION_BOTTOM_DEBUG,
    /* 0127：帮助菜单 dev 段菜单化——日志级别、打开日志目录、关闭开发者模式
       自 draw_menubar 内联实现平移为动作，行为不变。 */
    FC_ACTION_LOG_ERROR, FC_ACTION_LOG_WARN, FC_ACTION_LOG_INFO, FC_ACTION_LOG_DEBUG,
    FC_ACTION_OPEN_LOG, FC_ACTION_DEV_DISABLE
} fc_action;

typedef struct {
    bool held[CUI_KEY_COUNT];
    fc_action pending;
} fc_shortcut_state;
/* Attach to the CUI input stream before frames. The hook observes events but
   leaves editor/system input handling intact. Reattach after window recreation. */
void fc_shortcut_attach(cui_ctx *ui, fc_shortcut_state *state);
/* Call once per frame before building the menu/editor. Modal frames discard
   the pending action; release tracking continues in the input hook. */
fc_action fc_shortcut_poll(fc_shortcut_state *state, bool modal);

/* 0129：查 action 在绑定表中的首个键位，供原生菜单生成 key equivalent；
   无绑定的 action（如编辑菜单项，由 CUI 编辑器直接处理）返回 false。 */
bool fc_shortcut_key_for(fc_action action, int *mods, cui_key *key);

#endif
