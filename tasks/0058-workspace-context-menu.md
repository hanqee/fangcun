# 任务：工作区目录树右键菜单

状态：已完成

## 目标、范围与验收条件

- 目标：为工作区目录树补齐右键菜单，使文件、目录与工作区根节点都能就地完成常用文件操作，并保持标签页、目录展开状态与 `.fangcun/workspace.json` 同步。
- 范围：
  - 文件节点菜单：打开、重命名…、删除、复制路径、在文件管理器中显示。
  - 目录节点菜单：新建文件…、新建文件夹…、重命名…、删除、复制路径、在文件管理器中显示、刷新。
  - 工作区根节点菜单（根行可折叠/展开）：新建文件…、新建文件夹…、刷新、在文件管理器中打开、关闭文件夹。
  - 新增 `src/workspace_files.c/h`：名称校验、创建文件/文件夹、重命名、递归删除（不跟随符号链接）、在文件管理器中显示/打开。
  - 新建文件/文件夹与重命名使用固定标题的独立对话框；删除先弹出确认框，明确为永久删除且不可撤销；名称非法、同名冲突、越出工作区均阻止并在对话框或状态栏给出原因。
  - 重命名或删除后同步标签页路径、打开的目录展开状态、Git 差异选择并落盘工作区状态；删除成功后关闭受影响标签页；重命名保留标签页内容与未保存状态。
  - 实施分两阶段提交：先落地菜单框架与打开、复制路径、在文件管理器中显示、刷新等无破坏性操作；再补新建、重命名、删除及状态同步。
- 不包含：剪切/复制/粘贴文件、拖拽移动、多选批量操作、内置终端、回收站；不修改欢迎页最近项目交互；不处理符号链接指向工作区外的创建/重命名（直接拒绝）。
- 验收条件：
  1. 文件、目录与工作区根节点右键均弹出各自菜单项；右键不触发文件打开或目录展开/折叠；同名文件位于不同目录时各自菜单作用于正确路径。
  2. 文件菜单“打开”打开标签页；“复制路径”把该节点完整路径写入剪贴板；“在文件管理器中显示/打开”调用系统文件管理器并正确传参，缺失工具时给出可读错误；“刷新”清掉失效目录状态并回到顶部。
  3. 新建文件/文件夹：名称实时校验，非法或重名时禁用/报错不落盘；成功后新文件在新标签页打开（或选中已有标签），新目录/文件出现在树中，父目录自动展开，工作区状态写入磁盘；含空格与非 ASCII 名称可用。
  4. 重命名：预填当前名称；同名目标报错；成功后文件系统更名、打开标签页路径同步且保留内容/未保存标记、展开目录状态路径同步、`workspace.json` 中路径更新。
  5. 删除：确认框写明目标名称及受影响的打开标签页/未保存修改数量；取消不产生副作用；确认后递归删除文件或目录（不跟随符号链接），关闭受影响标签页并清理失效展开状态与 Git 差异选择，`workspace.json` 同步。
  6. 根节点行可左键折叠/展开；根节点“关闭文件夹”沿用既有未保存确认流程，“在文件管理器中打开”传入目录路径。
  7. 新增测试与既有回归测试通过；`make` 与 `make CROSS=win` 编译通过；Windows 真机未测试需标注。

## 实施记录

- 2026-12-24：开始实施。确定两阶段提交与模块划分；POSIX 侧用 `realpath` 校验父目录位于工作区内，Windows 侧用最终路径归一化做大小写不敏感前缀校验；删除递归不跟随符号链接，Windows 清理只读属性。
- 2026-12-24：第一阶段（菜单框架与无破坏操作）完成。
  - 新增 `src/workspace_files.h/c`：先实现 `fc_ws_reveal(path, open_directory)`，Windows 走 `ShellExecuteW("explorer.exe", ...)`（目录直接打开或 `/select,"path"`），macOS 走 `open -R path` / 目录直接 `open path`，其他 POSIX 走 `xdg-open`（文件打开父目录、目录直接打开），预览存在性并映射缺失工具/失败结果。
  - `src/main.c`：`app_state` 增加仅会话级的 `ws_root_collapsed`；工作区根行改为 `cui_list_item_ex`，左键折叠/展开，右键弹根菜单（刷新、在文件管理器中打开、关闭文件夹）；`draw_folder` 的目录/文件节点在 `cui_tree_begin` 后立即挂右键菜单（打开、复制路径、在文件管理器中显示、刷新），菜单 id 带完整路径避免同名节点串扰，右键不触发打开或展开；目录操作后先重校验目录状态再递归绘制；刷新复用 `refresh_workspace`；新增 `clear_message` 清掉旧状态提示。
  - `src/ui_settings.h/c`：追加工作区菜单与状态提示文案键（中英文）：打开、复制路径、在文件管理器中显示、在文件管理器中打开、刷新、已复制路径、无法在文件管理器中显示该位置。
  - `Makefile`：纳入 `src/workspace_files.c`，链接目标加入 `workspace_files.o`。
  - 测试：新增 `tests/workspace_files_test.c`（模块级 reveal 参数映射、缺失路径拒绝、缺失工具映射）；新增 `tests/workspace_context_menu_test.c`（真实 CUI 帧驱动文件/目录/根菜单：复制路径、打开文件、缺失工具报错、假 `open` 脚本验证显示参数、刷新清理、同名文件独立菜单、根折叠/展开、关闭文件夹回欢迎页）；同步更新三份包含 `main.c` 的测试编译注释补 `workspace_files.o`。
- 2026-12-24：第二阶段（新建、重命名、删除与状态同步）完成。
  - `src/workspace_files.h/c`：补齐 `fc_ws_check_name`、`fc_ws_exists`、`fc_ws_is_dir`、`fc_ws_create_file`、`fc_ws_create_folder`、`fc_ws_rename`、`fc_ws_delete`。名称校验拒绝空名、`.`/`..`、控制字符与 `/\<>:"|?*`、首尾空格、结尾点、Windows 保留设备名和超长名称，允许空格与非 ASCII。POSIX 用 `realpath` 校验父目录、`openat`/`mkdirat`/`renameat`/`fstatat(AT_SYMLINK_NOFOLLOW)` 限制在工作区内且递归删除不跟随符号链接；Windows 用宽字符路径、`GetFinalPathNameByHandleW` 校验边界、`CreateFileW(CREATE_NEW)` 防覆盖、`MoveFileExW` 更名、递归删除清理只读属性且不进入重解析点。缺失路径统一映射 `FC_IO`，越界/根自身/非法名称映射 `FC_INVALID`，同名冲突映射 `FC_CONFLICT`。
  - `src/main.c`：文件/目录/根菜单加入新建文件、新建文件夹、重命名、删除；名称对话框使用固定标题，实时校验并阻止非法或冲突提交，删除确认框展示目标名称、永久删除提示、受影响打开标签页数量及未保存修改数量；名称输入框使用每次打开递增的 epoch 后缀恢复自动聚焦。创建成功后自动展开父目录、刷新树并打开/选中新文件，持久化 `workspace.json`；重命名同步标签页路径并保留内容与 `dirty` 标记，同步目录展开状态、Git 差异选择与探测/工作区状态；删除确认后递归删除、关闭受影响标签页、清理 Git 选择与失效展开状态并落盘，取消不产生副作用。
  - `src/ui_settings.h/c`：追加新建/重命名/删除菜单项、固定对话框标题、名称校验与文件操作错误、删除确认与受影响标签页文案键（中英文）。
  - 测试：`tests/workspace_files_test.c` 扩充名称校验、创建/重命名/删除、重名、非法名、越界与符号链接不跟随断言；`tests/workspace_context_menu_test.c` 扩充真实帧第二阶段流程：根节点新建目录、非法名/重名阻止、含空格与非 ASCII 名称、父目录自动展开、新文件打开标签、`workspace.json` 落盘、文件与目录重命名保留内容/未保存标记并同步标签/目录/Git 路径、删除确认含标签与未保存数量、取消无副作用、确认后关闭受影响标签并清理状态、删除普通文件、脏标签关闭文件夹确认框取消流程。
- 2026-12-24：第三阶段（复制路径拆分，用户追加需求）完成。
  - `src/main.c`：文件/目录右键菜单的“复制路径”拆为“复制绝对路径”与“复制相对路径”两项；新增 `ws_relative_path(root, full, out, cap)`，以当前项目主目录 `a->workspace` 为根计算相对路径（容忍根路径末尾斜杠，full 恰为根时输出 `.`，full 不在根下时回退完整路径，保证剪贴板内容始终可用）。
  - `src/ui_settings.h/c`：`UI_WS_CTX_COPY_PATH` 文案改为“复制绝对路径／Copy Absolute Path”，末尾追加 `UI_WS_CTX_COPY_PATH_REL`（“复制相对路径／Copy Relative Path”）。
  - 测试：`workspace_context_menu_test` 增补两项菜单断言与剪贴板内容校验（文件节点相对路径为 `alpha.c`，目录节点相对路径为 `src`）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0058-workspace-context-menu.md` | 本任务记录 | 已验证（核对记录） |
| `src/workspace_files.h` | 工作区文件操作模块接口（名称校验、创建、重命名、删除、reveal） | 已验证（macOS 编译+测试；Win 交叉编译通过） |
| `src/workspace_files.c` | 工作区文件操作 POSIX/Windows 实现 | 已验证（macOS；Win 交叉编译通过，真机未测） |
| `Makefile` | 纳入 `workspace_files.o`（第一阶段已完成） | 已验证 |
| `src/ui_settings.h` | 工作区菜单、对话框、名称校验与错误提示文案键 | 已验证 |
| `src/ui_settings.c` | 对应中英文案 | 已验证（ui_settings_test 通过） |
| `src/main.c` | 目录树右键菜单、新建/重命名/删除对话框、状态同步与自动聚焦、复制路径拆分为绝对/相对两项 | 已验证（macOS 编译+测试；Win 交叉编译通过） |
| `tests/workspace_files_test.c` | 名称校验、创建/重命名/删除与 reveal 模块测试 | 已验证（macOS 通过） |
| `tests/workspace_context_menu_test.c` | 两阶段真实帧右键菜单与状态同步测试 | 已验证（macOS 通过） |
| `tests/startup_last_project_test.c` | 编译注释补 `workspace_files.o`（第一阶段） | 已验证 |
| `tests/workspace_refresh_test.c` | 编译注释补 `workspace_files.o`（第一阶段） | 已验证 |
| `tests/workspace_state_flow_test.c` | 编译注释补 `workspace_files.o`（第一阶段） | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 第一阶段 1. 菜单项与右键行为 | macOS，`build/workspace_context_menu_test <临时目录>`（真实 CUI 帧与输入注入） | 通过 | 文件菜单含打开/复制路径/在文件管理器中显示且无刷新；目录菜单含复制路径/显示/刷新且无打开；根菜单含刷新/在文件管理器中打开/关闭文件夹且无复制路径；右键不打开标签且不折叠目录；两个 `util.c` 各自作用于对应完整路径 |
| 第一阶段 2. 打开、复制、显示、刷新 | 同上；`build/workspace_files_test <临时目录>`（假 `open`/`xdg-open` 脚本） | 通过 | 菜单打开后 `count==1` 且路径正确；复制路径写入捕获剪贴板并显示提示；缺失 PATH 时状态栏提示 `UI_WS_ERR_REVEAL`；假脚本记录 `-R\n<file>\n` 与根目录打开参数；目录菜单刷新剔除 `stale` 条目并保留展开态；根菜单刷新剔除 `ghost` 条目 |
| 第一阶段 3. 根折叠与关闭文件夹 | 同上 | 通过 | 左键点根行 `ws_root_collapsed` 在 true/false 间切换且 `src` 随之隐藏/显示；根菜单关闭文件夹后 `workspace` 清空、`welcome_page` 为真、标签清零并渲染欢迎标题 |
| 第二阶段 3. 新建文件/文件夹 | macOS，`build/workspace_context_menu_test <临时目录>`；`build/workspace_files_test <临时目录>` | 通过 | 根菜单新建目录：非法名 `bad/name` 实时报错、回车不关闭、取消无副作用；合法含空格中文名创建成功、父目录展开、树行出现且 `workspace.json` 写入。新建文件：重名 `existing.c` 报 `UI_WS_ERR_EXISTS` 不落盘、改名后创建并在新标签打开、`workspace.json` 记录相对路径与目录展开态；折叠目录内新建文件自动展开父目录并打开标签 |
| 第二阶段 4. 重命名 | macOS，`build/workspace_context_menu_test <临时目录>` | 通过 | 文件重命名预填原名，非法名与 `taken.c` 冲突被拒；成功更名后标签路径更新、内容与 `dirty` 保留、`workspace.json` 同步、Git 选择路径更新。目录重命名同步目录状态、嵌套标签路径、内容/未保存标记与 Git 相对路径，旧路径不再存在 |
| 第二阶段 5. 删除 | macOS，`build/workspace_context_menu_test <临时目录>` | 通过 | 删除目录确认框展示目标名、目录永久删除说明、2 个受影响标签与 1 个未保存修改提示；取消后目录/标签/未保存标记/Git 选择均保留；确认后目录递归删除、受影响标签关闭、Git 选择清空、展开状态清理、`workspace.json` 删除对应目录项，剩余标签与激活项有效；删除普通文件展示文件说明且无标签行，确认后文件消失 |
| 第二阶段 6. 根折叠与关闭文件夹（未保存确认） | macOS，`build/workspace_context_menu_test <临时目录>` | 通过 | 脏标签时根菜单关闭文件夹进入既有确认框，展示 `UI_CLOSE_FOLDER_TITLE`/`UI_CLOSE_FOLDER_DESC`，取消后工作区与标签保留；清除脏标记后再次关闭回到欢迎页且标签清零 |
| 第一阶段 4. 构建与回归 | macOS `make -j4`、`make CROSS=win -j4`；`workspace_context_menu_test`、`workspace_files_test`、`workspace_refresh_test`、`startup_last_project_test`、`workspace_state_flow_test`、`workspace_tabs_test`、`main_layout_test`、`md_preview_test`、`dialog_layout_test`、`panel_close_id_test`、`ui_settings_test`（临时目录副本+临时 HOME）、`workspace_state_test`、`project_test`、`git_status_parse_test`、`shortcuts_test`、`toolchain_test`、`font_support_test 1`、`cjk_editor_width_test`、`editor_wrap_test`、`menu_dialog_close_test`、`agent_test`、`agent_img_test` | 通过 | 全部打印 PASS（exit 0）；macOS 与 Windows 交叉编译无 error，仅有既有 `src/main.c:2814`/`2819` `-Wmissing-braces` 及 CUI 既有警告；`workspace_state_flow_test` 按测试说明链接 `build/cui.o`；`single_file_test`/`log_test` 失败与 0054 记录一致（测试自建前置条件未满足，与本次改动无关） |
| 第三阶段 1. 复制路径拆分 | macOS，`build/workspace_context_menu_test <临时目录>`（真实 CUI 帧） | 通过 | 文件与目录菜单均含“复制绝对路径”与“复制相对路径”；绝对路径写入完整路径、相对路径分别写入 `alpha.c` 与 `src`（以项目主目录为根）；菜单关闭、标签数不变 |
| 第三阶段 2. 构建与回归 | macOS `make`、`make CROSS=win`；`workspace_context_menu_test`、`ui_settings_test` | 通过 | 两侧构建仅既有 `src/main.c` 两条 `-Wmissing-braces`，无新增告警；两测试均打印 PASS（exit 0） |
| 第一阶段 5. 截图冒烟 | macOS，`FC_SMOKE_WORKSPACE=<临时工作区含 workspace.json>`、`CUI_SCREENSHOT=/tmp/fc_ctx_stage1_smoke.png CUI_SCREENSHOT_FRAMES=4 build/fangcun`（第一阶段时执行） | 通过 | 截图显示工作区根行、展开的 `src` 与 `main.c` 标签正常；临时修改的 `build/config/ui-settings.json` 已用备份还原并逐字节比对一致 |
| Windows 真机菜单显示、文件管理器调用与文件操作 | 无对应环境 | 未执行 | 仅完成 `make CROSS=win` 交叉编译，真机待验证 |

## 提交记录

- 第一阶段：`9d6534c feat(workspace): 目录树右键菜单与基础文件操作`
- 第二阶段：`86bfd5d feat(workspace): 支持新建重命名删除并同步工作区状态`
- 本任务记录文档更新：将随独立文档提交进入本地仓库；提交后工作区无本任务剩余未提交项。

## 推送记录

- 2026-12-24：第三阶段三组提交 `946bcb5`（feat）、`e20130b`（test）、`51c9b0c`（docs）分别推送三远程，全部快进 `f71c63a..51c9b0c main -> main`；推送后 `git ls-remote` 核对三处 main 指针一致为 `51c9b0c`，gitcode 钩子 PASSED。

## 遗留问题与下一步

- Windows 真机未测试；菜单显示、文件管理器调用以及创建/重命名/删除的 Windows 分支目前只通过交叉编译，需在目标系统验证。
- `single_file_test`、`log_test` 在本机按现有测试说明运行时失败，与 0054 记录的既有问题一致，另行排查。
- 剪切/复制/粘贴、拖拽移动、多选、内置终端、回收站等未包含在本次范围。

## 外部参考（如适用）

- 无。
