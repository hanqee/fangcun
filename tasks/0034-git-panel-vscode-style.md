# 任务：修复 Git 状态解析漏行并按 VSCode 风格重做提交面板

状态：已完成（macOS 截图与回归测试验证，待用户实测）

## 目标、范围与验收条件

- 目标：用户截图显示仓库明明有改动与未追踪文件，提交面板却显示"无更改"。要求：修复检测；面板至少包含提交注释框与提交按钮，并以列表显示"暂存的更改"、"更改"、"未追踪的文件"，每行右侧提供暂存/取消暂存操作按钮，效果对齐 VSCode 源代码管理视图。
- 范围：`src/git.c/h`（porcelain 解析与单文件暂存接口）、`src/main.c`（提交面板重绘、左槽高度修复）、`src/ui_settings.h/c`（新文案）、`tests/git_status_parse_test.c`（新增）、`tests/panel_close_id_test.c`（场景更新）。
- 验收条件：
  - 有工作区改动、暂存新增、未追踪文件时，面板按分节列出每个文件及其 XY 状态；
  - 每行可点击预览差异（暂存行走 `--cached` 差异），右侧按钮可单文件暂存/取消暂存，节头有 全部暂存/全部取消暂存；
  - 提交框与提交按钮始终可见；
  - `make` 与全部既有测试通过，新增解析回归测试通过。

## 实施记录

- 2026-12-21：
  - 根因一（"无更改"）：`fc_git_refresh` 的 porcelain 文件循环漏写 `line = cursor;`，每轮都重复解析 `## main` 分支行并跳过，`file_count` 恒为 0；提交记录循环写法正确，所以日志面板一直正常。补上该行即修复。
  - 根因二（只显示一行）：`content-v` 垂直分隔条把 `bottom_ratio` 当作**第一 pane**（上侧工作区）占比，初值 0.32 实际把左槽压到约 226px，滚动视口只剩一行高。改为 0.68（顶部注释同步说明语义），左槽滚动区实测从 91px 增至 346px。
  - `src/git.c/h`：新增 `fc_git_add_path`（`add -- path`）、`fc_git_unstage_path` / `fc_git_unstage_all`（`reset -q HEAD [-- path]`）、`fc_git_diff_staged`（`diff --cached -- path`）。
  - `src/main.c`：提交面板改为三节列表（暂存的更改／更改／未追踪的文件），节头带计数徽章与整节操作；文件行 = 状态徽章 + 可点文件名（加载对应差异）+ 单文件暂存/取消暂存按钮，行内 `cui_push_id(path)` 保证同图标按钮 id 唯一（遵守 0031 约定）；差异预览卡、提交框、提交按钮始终渲染。新增 `git_in_section` 分节判定（`??`→未追踪，X 位非空→暂存，Y 位非空→更改），`git_load_diff` 按 `git_diff_staged` 选择暂存/工作区差异。
  - `src/ui_settings.h/c`：新增 `UI_GIT_SECTION_STAGED`、`UI_GIT_SECTION_UNTRACKED`、`UI_GIT_STAGE`、`UI_GIT_UNSTAGE`、`UI_GIT_UNSTAGE_ALL` 中英文案。
  - `tests/git_status_parse_test.c`：临时目录建真实仓库，构造 " M"/"??"/"A "/"AM" 四类状态断言解析，并往返验证 单文件取消暂存→再暂存→全部取消暂存；无 git 环境时 SKIP。
  - `tests/panel_close_id_test.c`：场景更新为左槽提交面板。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/git.c` / `src/git.h` | porcelain 解析修复＋单文件暂存/差异接口 | 已验证 |
| `src/main.c` | 三节提交面板、差异预览接线、`bottom_ratio` 0.68 | 已验证 |
| `src/ui_settings.h` / `src/ui_settings.c` | 新节标题与操作文案 | 已验证 |
| `tests/git_status_parse_test.c` | 解析与暂存往返回归 | 已验证 |
| `tests/panel_close_id_test.c` | 新布局 id 唯一性 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| porcelain 分节解析 | `git_status_parse_test`（macOS，真实 git） | 通过 | PASS：4 文件状态各归其节，暂存往返正确 |
| 面板外观（分节＋按钮＋提交框） | macOS Intel，`FC_SMOKE_WORKSPACE=<repo> CUI_SCREENSHOT=/tmp/fc_git_vscode4.png ./build/fangcun` | 通过 | 截图：更改 6 行、未追踪 2 行、行尾 + 按钮、提交框与提交按钮可见 |
| 左槽视口高度 | 无头渲染 dump（`/tmp/fc_git_dump.c`） | 通过 | git-changes 滚动节点 h：91→346 |
| 同帧按钮 id 唯一 | `panel_close_id_test` | 通过 | PASS |
| 既有回归 | `make`；`main_layout`、`menu_dialog_close`、`workspace_tabs`（干净目录）、`ui_settings`（新 HOME 目录作 argv） | 通过 | 全部 PASS |
| 用户实测暂存/提交 | 待用户在运行中的 IDE 验证 | 未执行 | — |
| Windows 目标机 | 无环境 | 未执行 | 逻辑无平台分支 |

## 遗留问题与下一步

- "AM"（暂存后又改）文件同时出现在 暂存 与 更改 两节，与 VSCode 行为一致，但差异预览按节区分，用户可能困惑，待反馈。
- 提交按钮仍要求先暂存（无暂存内容时提示"没有可提交的内容"），未做 VSCode 的自动暂存开关。
- 分节列表未做折叠/展开与文件名省略号截断，超长路径目前依赖 tooltip。

## 外部参考（如适用）

- 交互与信息架构参考 VSCode 源代码管理面板（仅模式参考，无素材搬运，遵守 AGENTS.md 第四节）。

## 提交记录

- 2026-12-21：`6fdaa5f fix(git)`（解析修复＋新接口＋解析回归测试）、`2d66cf2 feat(ide)`（左槽布局＋分节面板＋bottom_ratio 修正＋任务记录 0033/0034）。三远程 origin／gitee／gitcode 均已推送 `main` 至 `2d66cf2`，无未提交项。

