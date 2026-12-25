# 任务：统一底部面板（构建输出／运行输出／提交记录）

状态：已实现并通过本机 headless 验证，待用户 GUI 实测

## 目标、范围与验收条件

- 目标：消除底部空间的两套并行机制。此前“构建/运行输出”嵌在编辑器列内部的 `editor-output` 垂直分屏里，只有编辑器宽度；“Git 提交记录”却是 `content-v` 垂直分屏的通栏面板。两者互不知情，同时打开时输出面板被夹在提交记录上方，用户难以理解“底部面板”为何有时通栏有时缩在编辑器下。
- 范围：合并为一个底部工具窗口，三个标签 **构建输出 / 运行输出 / 提交记录** 共用同一块通栏空间；删除只用于旧侧栏切换方案的死字段 `git_panel_tab`；随窗口合并一并去掉不再有作者的 `editor_ratio` 分屏比例。不改 `third_party/cui`，不改左侧窄栏的项目／Git 面板互斥逻辑，不做快捷键重绑。
- 顺带修复：底部窗口打开时 Markdown 预览分屏被整段 `else` 分支吞掉的问题——现在编辑器列始终渲染，Markdown 预览与底部窗口可以共存。
- 验收条件：
  1. 编译（F9）后底部窗口出现并停在“构建输出”，运行（F5）成功后停在“运行输出”；
  2. 窄栏历史图标把同一窗口切到“提交记录”，再点收起；非 Git 仓库时该标签不可选；
  3. 打开底部窗口时状态栏仍贴底贴左（含小视口）；
  4. 底部窗口的显隐、当前标签、高度按项目恢复；
  5. macOS headless 布局/启动测试全过，Windows 交叉编译无新警告。

## 实施记录

- 2026-12-25：`app_state` 用 `bottom_visible` + `bottom_tab`（0=构建输出，1=运行输出，2=提交记录）取代 `output_visible`、`output_tab`、`git_log_visible`，并删除死字段 `git_panel_tab`；新增 `show_bottom(a, tab)` 统一“打开窗口并切标签”的入口，F5/F9/项目构建／运行／窄栏历史图标／菜单／工具条全部走它。
- 布局收口：`draw_frame` 只保留 `content-v` 一条底部垂直分屏（比例仍为 `bottom_ratio`），编辑器列内不再有分屏；`editor_ratio` 随之从 `app_state` 与 `fc_ws_state` 移除，工作区 JSON 的 `layout.editor` 键不再写入。
- 面板绘制：`draw_git_log_panel` 的标题行（图标／标题／刷新／关闭）被底部窗口的标签栏取代，提交记录只剩正文列表 `draw_git_log_body`；`draw_bottom_panel` 负责标签栏、刷新（仅提交记录标签）与关闭按钮，标签数按 `git_state.is_repo` 取 2 或 3，非仓库时把 `bottom_tab` 从 2 归位到 0。
- 持久化：`fc_ws_state` 新增 `bottom_tab`，与 `bottom_visible` 一起写入 `panels.bottomVisible` / `panels.bottomTab`；`bottomTab` 越界回默认 0。旧文件的 `layout.editor`、`panels.outputVisible` 属未知键，加载时被忽略并回默认，不做兼容分支。
- 文案入口：菜单 **执行 → 显示输出／隐藏输出** 现在控制整个底部窗口；**工具 → 提交记录面板** 改为切到该标签并带勾选态；工具条终端按钮的 toggle 绑定 `bottom_visible`。未新增界面文字键。
- 测试同步：`statusbar_gitlog_test` 改为断言三个标签同处一栏且切换标签后状态栏仍贴底；`panel_close_id_test`、`main_layout_test`、`workspace_context_menu_test`、`workspace_refresh_test`、`workspace_state_flow_test`、`workspace_state_test`、`workspace_tabs_test` 随字段改名调整，`workspace_state_test` 增加 `bottomTab` 往返与越界回默认的断言。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 统一底部工具窗口的状态、入口与绘制；删除 `editor_ratio`／`git_panel_tab` | 已验证（headless），待 GUI 实测 |
| `src/workspace_state.h` | `fc_ws_state` 字段调整（去 `editor_ratio`，加 `bottom_tab`） | 已验证 |
| `src/workspace_state.c` | 默认值、JSON 写入与加载（含 `bottomTab` 越界回默认） | 已验证 |
| `tests/statusbar_gitlog_test.c` | 三标签并列与状态栏贴底回归 | 已通过 |
| `tests/{panel_close_id,main_layout,workspace_context_menu,workspace_refresh,workspace_state_flow,workspace_state,workspace_tabs}_test.c` | 随字段改名与持久化调整 | 已通过 |
| `README.md` | 底部工具窗口的标签构成、入口与按项目持久化说明 | 已更新 |
| `tasks/0067-unified-bottom-panel.md` | 本记录 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS headless 回归 | `clang -std=c99` 逐个编译运行嵌入 `src/main.c` 的 11 个测试（macOS 24.6 / clang 17 / adam 后端对象） | 通过 | 全部 PASS，failed=0；含 `statusbar_gitlog`、`panel_close_id`、`main_layout`、`md_preview`、`workspace_tabs` |
| 三标签同栏且状态栏贴底 | `tests/statusbar_gitlog_test.c`：仓库工作区下断言底部标签栏同时出现构建／运行／提交记录文案，再切标签、关窗、1200x780 小视口逐一检查状态栏容器 | 通过 | PASS: status bar stays pinned with the unified bottom panel |
| 标签数随仓库状态变化 | 非仓库工作区下 `main_layout_test` 的 output 分支仍断言“构建”标签出现（`has_log=false` 路径） | 通过 | main_layout PASS |
| 工作区状态往返 | `tests/workspace_state_test.c` 新增 `bottomTab` 往返与越界回默认断言 | 通过 | workspace_state PASS |
| F5/F9 后自动切标签 | `tests/workspace_tabs_test.c`（真实 `build_run_action`/`FC_ACTION_COMPILE` 路径，需本机 cmake） | 通过 | 断言 `bottom_visible && bottom_tab == 1/0` 全过 |
| Windows 交叉编译 | `make CROSS=win build/win/main.o build/win/workspace_state.o`（llvm-mingw） | 通过 | 编译无警告无错误 |
| Win7／Win10／Win11 实机 GUI | 未在本机验证 | 未测试 | 需在目标 Windows 上点击验证，见遗留问题 |
| macOS 实机 GUI 交互 | 未启动 GUI 逐项点击 | 未测试 | 由用户实测；headless 仅覆盖布局与状态机 |
| 打包产物可用性 | 解压 `dist/fangcun-macos.zip` 至 `/tmp/fc_pkg_mac`，以 `FC_SMOKE_WORKSPACE` 启动 5 秒后终止 | 通过（仅启动冒烟） | 进程存活、字体按包内相对路径加载成功、`config/ui-settings.json` 自动生成；两二进制均含 `bottom-tabs` 节点 id 且不含已删除的 `editor-output`（`strings` 核对） |

## 遗留问题与下一步

- 待测包已就位：`dist/fangcun-win.zip`（`make package-win`，llvm-mingw 交叉构建，Agent 后端 `self`，README 标注 `caf64d2-dirty`）与 `dist/fangcun-macos.zip`（本机 `adam` 后端构建，未签名）。macOS 包目前按 `make` 产物手工整理（binary + assets/fonts + 空 config + README），Makefile 尚无 `package-mac` 目标——这是 0046 的遗留项，需要固化时另立任务。
- 底部窗口的**高度**按比例持久化（`layout.bottom`），单文件模式下该比例同样是会话内共享；跨项目差异保留，未做“每语言/每模式”分别记忆。
- 提交记录标签目前只列 hash／标题／作者，点击提交查看差异尚未实现；侧栏 Git 面板的 Diff 预览仍只跟随暂存区选择。
- 交互入口仍有重叠未收敛：Git 操作同时存在于工具菜单、侧栏面板与状态栏分支文本，本次只统一了底部空间，未动这些入口。
- 待用户在 macOS 与 Windows 实机确认：标签切换、拖动高度后重启是否恢复、提交记录标签在“非仓库→仓库（git init 后）”切换时标签栏是否即时补上第三项。
- 2026-12-25：已提交为 a2e3bd9 feat(ui) 并推送 origin/gitee/gitcode（caf64d2..a2e3bd9），GUI 实测结论待回填。

## 外部参考（如适用）

- 不适用，未引入外部内容。
