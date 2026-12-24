#ifndef FANGCUN_WORKSPACE_FILES_H
#define FANGCUN_WORKSPACE_FILES_H

#include "single_file.h"

#include <stdbool.h>

/* 工作区目录树的文件系统操作。所有入口都要求目标位于当前工作区内且不跟随
   符号链接逃逸；结果使用通用 fc_result：FC_OK、FC_INVALID（路径/名称非法或
   越界）、FC_CONFLICT（同名已存在）、FC_IO、FC_TOOL_MISSING。 */

/* 在系统文件管理器中显示/打开 path：默认“显示”（文件或目录在父级中选中），
   open_directory 为 true 且 path 是目录时直接打开该目录。 */
fc_result fc_ws_reveal(const char *path, bool open_directory);

#endif
