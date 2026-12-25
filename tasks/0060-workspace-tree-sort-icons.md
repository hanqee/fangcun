# 任务：工作区目录树排序与文件类型图标

状态：已完成

## 目标、范围与验收条件

- 目标：工作区目录树默认按目录优先、文件其次、dotfile 末尾排列，各自 a→z 字典序；C/C++ 源文件、文本文件、图片文件显示对应类型图标。
- 范围：`src/main.c` 的 `draw_folder`——`cui_fs_list` 返回后 `qsort` 排序，文件节点按扩展名传 `cui_tree_opts.icon`。
- 不包含：用户可配置排序规则、文件大小/修改时间排序、更多扩展名图标映射。
- 验收条件：
  1. 目录排在文件前面，dotfile 排在普通文件后面；
  2. 各类内部按名字 a→z 排序（dotfile 去掉前导 `.` 后排序）；
  3. `.c`/`.h`/`.cpp` 等显示 `CUI_ICON_CODE`，`.txt`/`.md` 显示 `CUI_ICON_FILE_TEXT`，图片显示 `CUI_ICON_IMAGE`，其他显示 `CUI_ICON_FILE`；
  4. 目录节点仍用默认文件夹图标；
  5. `make` 与 `make CROSS=win` 编译通过；既有回归测试通过。

## 实施记录

- 2026-12-25：新增 `ws_tree_cmp` 比较函数——目录优先（`dir` 字段），然后非点开头文件，再点开头文件（去掉前导 `.` 后 `strcmp`）；`draw_folder` 在 `cui_fs_list` 返回后 `qsort`。
- 2026-12-25：新增 `ws_file_icon` 按扩展名映射——`.c`/`.h`/`.cpp`/`.cc`/`.hpp`/`.cxx` → `CUI_ICON_CODE`，`.txt`/`.md`/`.log` → `CUI_ICON_FILE_TEXT`，图片扩展名 → `CUI_ICON_IMAGE`，其余 → `CUI_ICON_FILE`；文件节点 `cui_tree_begin` 传入 `.icon = ws_file_icon(name)`。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | `ws_tree_cmp` 排序 + `ws_file_icon` 图标映射 | 已验证（macOS 编译+测试；Win 交叉编译通过） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1–4. 排序与图标 | macOS，`build/workspace_context_menu_test`、`build/workspace_state_flow_test`、`build/workspace_refresh_test`、`build/workspace_files_test`（真实 CUI 帧） | 通过 | 全部打印 PASS |
| 5. 构建与回归 | macOS `make -j4`、`make CROSS=win -j4` | 通过 | 无 error，仅有既有警告 |

## 提交记录

- 本任务提交：见本次提交。

## 遗留问题与下一步

- Windows 真机未测试；仅交叉编译验证。

## 外部参考（如适用）

- 无。
