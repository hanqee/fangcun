#ifndef FANGCUN_WORKSPACE_STATE_H
#define FANGCUN_WORKSPACE_STATE_H

#include "single_file.h"

#include <stdbool.h>
#include <stddef.h>

/* 每项目工作区状态，存 <项目根>/.fangcun/workspace.json（方案见 0054 任务记录）。
   本模块只做序列化、校验与文件操作，不触碰 app_state。 */

#define FC_WS_VERSION 1
#define FC_WS_TAB_MAX 12     /* 与 main.c MAX_TABS 一致 */
#define FC_WS_FOLDER_MAX 128 /* 与 main.c MAX_FOLDERS 一致 */

typedef struct {
    char path[FC_PATH_CAP]; /* 工作区内为相对路径（'/' 分隔），区外为绝对路径 */
    bool md_preview;        /* Markdown 标签页的预览分屏 */
} fc_ws_tab;

typedef struct {
    char path[FC_PATH_CAP]; /* 相对路径 */
    bool open;
} fc_ws_folder;

typedef struct {
    float sidebar_ratio, bottom_ratio, agent_ratio, md_ratio;
    bool bottom_visible, project_panel_visible, agent_panel_visible;
    int bottom_tab; /* 底部工具窗口标签：0=构建输出, 1=运行输出, 2=提交记录 */
    bool ignore_asked; /* 用户已就 .fangcun/ 与 .gitignore 做过选择 */
    fc_ws_tab tabs[FC_WS_TAB_MAX];
    int tab_count, active;
    fc_ws_folder folders[FC_WS_FOLDER_MAX];
    int folder_count;
} fc_ws_state;

void fc_ws_default(fc_ws_state *s);

/* 原子写（tmp+rename）；失败返回 false，调用方只记日志不打断流程。 */
bool fc_ws_save(const char *root, const fc_ws_state *s);
/* out 先填默认值，文件缺失/损坏/字段越界时保持默认并返回 false。 */
bool fc_ws_load(const char *root, fc_ws_state *out);

/* 路径换算：rel 把工作区内绝对路径转为相对路径（'/' 分隔），区外原样复制；
   abs 解析回绝对路径，含 ".." 逃逸段的相对路径返回 false。 */
void fc_ws_rel(const char *root, const char *path, char *out, size_t cap);
bool fc_ws_abs(const char *root, const char *path, char *out, size_t cap);

/* 向 <root>/.gitignore 追加 ".fangcun/"（缺失则创建，无换行先补齐）。 */
bool fc_ws_update_gitignore(const char *root);

#endif
