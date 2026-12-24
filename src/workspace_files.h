#ifndef FANGCUN_WORKSPACE_FILES_H
#define FANGCUN_WORKSPACE_FILES_H

#include "single_file.h"
#include <stdbool.h>

/* 工作区目录树的文件系统操作。除名称校验与路径查询外，所有入口都要求目标
   位于当前工作区内且不跟随符号链接逃逸；结果使用通用 fc_result：FC_OK、
   FC_INVALID（路径/名称非法或越界）、FC_CONFLICT（同名已存在）、FC_IO、
   FC_TOOL_MISSING。创建/重命名在 out_path 非空时写回新条目的完整路径。 */
typedef enum {
    FC_WS_NAME_OK = 0,
    FC_WS_NAME_EMPTY,
    FC_WS_NAME_DOT,
    FC_WS_NAME_INVALID_CHARS,
    FC_WS_NAME_TRAILING,
    FC_WS_NAME_RESERVED,
    FC_WS_NAME_TOO_LONG
} fc_ws_name_status;

fc_ws_name_status fc_ws_check_name(const char *name);
bool fc_ws_exists(const char *path);
bool fc_ws_is_dir(const char *path);
fc_result fc_ws_create_file(const char *root, const char *parent, const char *name,
                            char *out_path, size_t out_cap);
fc_result fc_ws_create_folder(const char *root, const char *parent, const char *name,
                              char *out_path, size_t out_cap);
fc_result fc_ws_rename(const char *root, const char *path, const char *new_name,
                       char *out_path, size_t out_cap);
fc_result fc_ws_delete(const char *root, const char *path);
fc_result fc_ws_reveal(const char *path, bool open_directory);

#endif
