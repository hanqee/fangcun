# 决策 0005：main.c 应用层重构方案（app_state 拆分／对话框栈／绘制分层）

状态：**方案待评审，未实施**。本文件是重构计划而非已完成记录；实施前须按第五节门禁逐项验证，任何门禁失败即停止并保留现状。

## 背景与问题

`src/main.c` 5057 行，承担菜单、工具条、布局、全部面板绘制、对话框、快捷键分发与全局状态。实测证据：

- `draw_frame`（main.c:3746-5057）单函数约 1300 行，同时做快捷键轮询（3762-3767）、菜单构建与动作分发（3770-3877）、工具条（3878-3910）、布局树（3913-3995 起）。
- `app_state`（main.c:71-191）约 150 个字段平铺：UI 状态、会话状态、对话框开关、Git 状态、向导表单、Agent 聊天状态混在一起。
- 十来个布尔对话框位（`clone_dialog_open`、`about_open`、`options_dialog_open`、`ws_new_file_open/folder/rename`、`ws_delete_open`、`git_commit_dialog_open`、`git_init_dialog_open`、`image_view_open` 等）分散各处；快捷键屏蔽条件（3762-3767）需手工逐个抄入，新增对话框忘记同步即产生快捷键穿透 bug。
- 菜单项直接调函数（3772 等），快捷键走 `perform_action` switch（1960-1980），同一动作双路径。
- CUI 框架避让代码渗入业务层（如 1990-1994 右键菜单 id 作用域 workaround）。

模块切分（agent.c、git.c、toolchain.c、single_file.c、workspace_files.c 等）职责清晰，工程纪律（tests/、tasks/、决策文档）良好；问题集中在**应用层未再分层**。按现状继续加功能，改动边际成本会先于性能上升。

## 决定（方案边界）

分三个阶段实施，**每阶段行为零变化**，可独立提交、独立回退：

1. **P1 app_state 按面板拆子结构**（纯数据搬家，不动逻辑）。
2. **P2 对话框布尔位收敛为注册式对话框栈**（含快捷键屏蔽自动遍历）。
3. **P3 draw_frame 按面板拆分 + 菜单/快捷键单路径**。

明确不做：不改成事件驱动架构；不抽通用框架；不碰 agent.c、single_file.c、git.c 等模块内部逻辑；不重命名任何用户可见文案；不趁重构"顺手修"功能缺陷（另立任务）。

## P1：app_state 拆分

`app_state` 改为嵌套子结构，字段归属：

| 子结构 | 字段（现字段名） | 依据 |
| --- | --- | --- |
| `session` | tabs/count/active/pending_close/next_id/workspace/folders/folder_count/message/has_result_message/last_message_key/last_result/project_mode/project_exec | 会话生命周期 |
| `ui` | sidebar_ratio/bottom_ratio/agent_ratio/md_ratio/bottom_visible/bottom_tab/project_panel_visible/git_panel_visible/agent_panel_visible/welcome_page/text_zoom_step/wrap_view/editor_line/editor_column | 面板与视图 |
| `prefs` | preferences/preferences_path/preferences_ready | 已有独立模块 ui_settings.c |
| `git` | git_state（fc_git_state 已独立） | git.c 已有边界 |
| `agent` | agent_blocks/block_count/agent_sid/agent_store/agent_busy/agent_model_sel/agent_mode/attach 系列/sess 系列/image_view_* | agent.c 已有边界 |
| `ws` | ws_nodes/ws_meta/ws_node_count/ws_tree_root/ws_cursor/ws_tree_ready/ws_tree_stale/ws_tree_full_reset/ws_tree_gen/ws_tree_note/ws_tree_ws/ws_tree_tab_path/ws_root_collapsed/ws_ignore_asked/ws_ignore_ask/ws_restoring | workspace_*.c 已有边界 |
| `dlg` | 全部对话框布尔位与随附缓冲 | P2 接管，P1 仅先归拢 |

访问方式不变（`a->ui.bottom_visible` 替代 `a->bottom_visible`），全部调用点机械替换。`ws_capture`（391-421）改为从各子结构抄字段，语义不变。

风险与对策：`app_state` 字段在 main.c 内引用点约数百处，替换用编译器报错驱动逐文件改，不手改；拆分后编译通过即视为 P1 完成，无行为验证项（纯数据搬家）。

## P2：对话框栈

现状问题：`ws_reset_dialogs`（565）手工枚举清零；快捷键屏蔽（3762-3767）手工枚举对话框位；`ws_draw_dialogs`（1900-1906）手工枚举绘制。

方案（最小实现，不引入通用框架）：

- `enum fc_dialog_id { FC_DIALOG_ABOUT, FC_DIALOG_OPTIONS, FC_DIALOG_NEW_PAGE, FC_DIALOG_WS_NAME_FILE, FC_DIALOG_WS_NAME_FOLDER, FC_DIALOG_WS_RENAME, FC_DIALOG_WS_DELETE, FC_DIALOG_GIT_COMMIT, FC_DIALOG_GIT_INIT, FC_DIALOG_CLONE, FC_DIALOG_IMAGE_VIEW, FC_DIALOG_COUNT }`。
- `ui_dialog_stack`：`bool open[FC_DIALOG_COUNT]` + 各对话框私有数据结构（git_commit_msg、clone_url 等字段从 app_state 移入对应对话框结构体，`ws_name_*` 三个对话框共用一套输入结构）。
- API：`fc_dialog_open/close/is_open/clear_all`；`ws_reset_dialogs` 改为 `fc_dialog_clear_all()`；快捷键屏蔽条件改为 `for (i < FC_DIALOG_COUNT) if (open[i]) return`（或等价聚合函数 `fc_dialog_any_open()`）；绘制遍历注册表，每项 `draw_fn(cui_ctx*, app_state*)`。

行为变化点（须逐项核对）：对话框打开期间 ESC/快捷键屏蔽语义、开新对话框自动关旧对话框的既有行为（如打开选项时关闭工作区对话框）逐一在迁移时保留；`ws_name_epoch` 聚焦重置机制保留。

## P3：绘制与动作单路径

- `draw_frame` 瘦身为：轮询快捷键 → `perform_action` → `draw_menubar` → `draw_toolbar` → `draw_main_layout`（布局树 + cui_split 调用点原样保留）→ 遍历对话框注册表。目标 200 行以内。
- 各面板绘制已是独立函数（draw_welcome_page、draw_project_panel、draw_git_changes_panel、draw_agent_panel、draw_bottom_panel、draw_md_preview 等），P3 只把 draw_frame 内联的菜单、工具条、标签条、布局树段提成函数，不动面板内部。
- 菜单项与快捷键统一走 `perform_action`：为现有菜单动作补齐 `fc_action` 枚举项，菜单项改为 `if (cui_menu_item(...)) perform_action(a, ui, FC_ACTION_X)`；无枚举对应的（about、options、git 系列）保留直调，但集中到 `perform_action` 的直通分支，避免两处散落。

## 测试影响（硬性约束）

`tests/main_layout_test.c`、`dialog_layout_test.c`、`editor_context_menu_test.c`、`md_preview_test.c`、`panel_close_id_test.c`、`startup_last_project_test.c`、`statusbar_gitlog_test.c`、`workspace_*`（6 个）等约 14 个文件以 `#define CUI_NO_APP` + `#include "../src/main.c"` 直接驱动 `draw_frame` 与 `state`。

- P1 拆子结构后：这些测试的 `state.xxx` 引用机械替换，可脚本辅助。
- P2/P3 后：`draw_frame` 签名与全局 `state` 符号保持不变，测试无需改 include 结构；仅字段路径更新。
- 每阶段跑全量 `make test`（或 tests/ 既有入口），基线绿才进入下一阶段。

## 验证门禁

- **门禁①（重构前基线）**：记录当前 `make test` 全量结果；macOS 上手工过一遍黄金路径（新建单文件 → 编译 → 运行；打开文件夹 → 侧栏树 → 打开标签 → 保存；Git 仓库内暂存提交；Agent 发一条消息）。截图留档。
- **门禁②（P1 后）**：全量测试绿；手工路径与基线逐项对照，无视觉差异。
- **门禁③（P2 后）**：全量测试绿；逐一打开全部 11 类对话框验证：打开/取消/ESC 屏蔽/关闭工作区时自动关闭（对照 ws_reset_dialogs 旧语义）；开发者模式连点关于弹窗计数不受影响。
- **门禁④（P3 后）**：全量测试绿；菜单与快捷键双路径抽测 8 个动作（新建、打开、保存、编译、构建/运行、缩放、切换标签、显示输出）确认行为一致；布局拖拽分屏与基线一致。
- 重构不触碰编译/运行链路，AGENTS.md 最小验证矩阵不新增适用项；但每阶段门禁④级别的手工回归不可省略，不得以"纯重构"为由只跑测试。

## 提交划分（约定式提交，本地提交不推送）

- `refactor(main): app_state 按面板拆分为子结构`（P1 代码 + 测试适配）
- `refactor(ui): 对话框布尔位收敛为注册式对话框栈`（P2）
- `refactor(main): draw_frame 按面板分层并统一菜单与快捷键动作路径`（P3）
- 各阶段对应文档（本文件状态改为"已实施"）随该阶段提交。

每组提交前按 AGENTS.md 第五节核对暂存范围；实施开始时在 `tasks/` 建任务记录，续写阶段摘要与门禁证据。

## 风险

- **测试 include 结构耦合**：P3 若调整 draw_frame 签名会波及 14 个测试文件。约束：draw_frame 签名与全局 state 保持公开，测试零 include 结构改动。
- **CUI workaround 依赖**：1990-1994 等框架避让代码依赖绘制调用顺序，P3 分层时不得改变 cui_code_editor 与菜单的作用域相对关系（0077 任务记录有详细约束），分层只外提、不重排调用顺序。
- **回归面大**：三阶段合计触碰 main.c 大部分行，但每阶段独立可回退；任何门禁失败即 revert 该阶段，不叠加修复。

## 参考与追溯

- 现状证据：`src/main.c`（app_state 71-191、draw_frame 3746-5057、perform_action 1960-1980、ws_draw_dialogs 1900-1906、ws_reset_dialogs 565）。
- 测试耦合证据：`tests/main_layout_test.c` 头部 include 模式。
- 相关决策：0001（C＋CUI 方向）、0002（Agent 迁移，本重构不动 agent.c）、0005（工具链内置与完整版／轻量版：其 P0 与本方案 P1 并行，P1 的 `app_state` 拆分需为 `kit` 预留子结构，避免二次拆）。
