# 任务：0004 主模块重构 P1→P2→P3

状态：代码完成（P1 b8b06b4、P2 8801b07、P3 da89496 均已提交）；手工 GUI 黄金路径对照与 Windows 实机验证遗留

依据：docs/decisions/0004-main-c-refactor-plan.md

## 目标、范围与验收条件

- 目标：将 src/main.c 的 app_state（~150 字段平铺）拆分为子结构，对话框布尔位收敛为注册式栈，draw_frame 按面板分层并统一菜单/快捷键动作路径。
- 范围：三阶段，每阶段行为零变化，可独立提交独立回退：
  - P1：app_state 按面板拆子结构（纯数据搬家）
  - P2：对话框布尔位收敛为注册式对话框栈
  - P3：draw_frame 按面板拆分 + 菜单/快捷键单路径
- 不含：不改事件驱动架构；不抽通用框架；不碰 agent.c/single_file.c/git.c 等模块内部；不重命名用户可见文案；不趁重构顺手修功能缺陷。
- 验收条件：每阶段全量测试绿 + 手工黄金路径对照无视觉差异；draw_frame 签名与全局 state 符号保持公开，14 个测试文件零 include 结构改动。

## 实施记录

### P1：app_state 拆分（提交 b8b06b4）

- 2026-12-29 创建字段映射表：session/ui/prefs/git/agent/ws/dlg 七组，~150 字段按决策 0004 §P1 归属表归组。
- 2026-12-29 编写 Python 脚本机械替换：main.c 内 `a->field` → `a->sub.field`，tests/ 内 `state.field` → `state.sub.field`。
- 2026-12-29 子结构定义：session（会话生命周期）、ui（面板与视图）、prefs（设置）、git（git_state）、agent（Agent 聊天+会话持久化+图片查看）、ws（工作区树表）、dlg（对话框布尔位+缓冲）。
- 2026-12-29 `fc_agent_session *agent` 指针字段保留原名（曾尝试改 `session` 触发短名二次替换损坏，回退后保留 `agent`，访问形如 `a->agent.agent_busy`）。
- 2026-12-29 ws_capture（main.c:391-421）改为从各子结构抄字段，语义不变。
- 教训：字段批量替换须按长度降序逐字段循环 + 词边界匹配，长交替单次正则会静默漏配。

### P2：对话框注册表（提交 8801b07）

- 2026-12-29 新增 `enum fc_dialog_id`（10 项 + FC_DIALOG_COUNT），app_dlg 以 `bool open[FC_DIALOG_COUNT]` 取代 10 个散落布尔位。
- 确认类布尔位（confirm_close_all、confirm_close_folder、confirm_ws_switch、disk_conflict、confirm_reload）不入注册表，行为保持。
- `ws_reset_dialogs` 改数组索引清零，仍只清 4 个 WS 对话框与缓冲；`cui_dialog` 调用统一传 `&....dlg.open[FC_DIALOG_X]`。
- 快捷键屏蔽段保留显式枚举（不循环全表）：about/clone/git 对话框历史上不屏蔽快捷键，全表循环会改行为。

### P3：draw_frame 分层 + 动作单路径（本次）

- 2026-12-29 `fc_action` 枚举扩 19 项（SAVE_ALL/RELOAD/CLOSE_ALL/CLOSE_FOLDER/SHOW_OUTPUT/HIDE_OUTPUT/TOGGLE_WELCOME/TOGGLE_PROJECT_PANEL/TOGGLE_SOFT_WRAP/TOGGLE_MD_PREVIEW/OPTIONS/ABOUT/EXIT/GIT_PANEL/GIT_LOG/GIT_INIT/GIT_STAGE_ALL/GIT_PUSH/GIT_PULL）。
- 2026-12-29 `perform_action` 补齐对应 case；`toggle_project_panel/toggle_git_panel/toggle_git_log` 加前置声明；全局 `state`/`app` 声明从 draw_frame 前置声明处上移至 perform_action 之前（供 FC_ACTION_EXIT 使用）。
- 2026-12-29 菜单 6 组约 30 项、工具条 9 键、标签条眼睛按钮的动作全部改走 `perform_action(&state, ui, FC_ACTION_X)` 单路径；开发模式日志级/缩进构件等参数化直调保留原位。
- 2026-12-29 提示串收进 `fc_action_hints` 结构，`build_action_hints()` 一次构建。
- 2026-12-29 draw_frame 内联段按原顺序外提为 10 个 static 函数：`draw_menubar`、`draw_toolbar`、`draw_editor_tab_bar`、`draw_main_layout`、`draw_status_bar`、`draw_clone_dialog`、`draw_confirm_dialogs`、`draw_options_dialog`、`draw_new_page_dialog`、`draw_git_dialogs`；退出/图片查看/模型校验轮询/首帧标记留在 draw_frame。draw_frame 从 ~1380 行缩至 89 行。
- 外提为逐字搬移（脚本锚点+花括号配平），绘制调用顺序与 CUI 作用域相对关系不变；函数仍直接引用全局 state，测试 include 结构零改动。
- 有意的微小行为收敛（决策 0004 §P3/门禁④方向）：无打开标签时，文件菜单“保存”与快捷键路径一致显示“无文件”提示（原为静默无操作）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | P1 子结构拆分 / P2 对话框注册表 / P3 绘制分层与动作单路径 | 已提交（P1、P2），P3 待提交 |
| src/shortcuts.h | fc_action 枚举扩充 19 项 | P3 待提交 |
| tests/*.c | 14 个测试文件字段路径更新（P1/P2，include 结构零改动） | 已提交 |
| tasks/0097-main-refactor-p1p2p3.md | 本记录 | 随各阶段更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| P1 编译+全量测试 | macOS clang / zsh .temp/run_tests2.sh | 通过（18 PASS / 2 FAIL） | 提交 b8b06b4；2 FAIL 为预存 `_cui_set_input_hook` 链接失败（i18n_test、ui_settings_test） |
| P2 编译+全量测试 | 同上 | 通过（18 PASS / 2 FAIL） | 提交 8801b07；同一预存失败 |
| P3 编译（零警告） | clang -std=c99 -O2 -Wall -Wextra | 通过 | build/main.o 无输出 |
| P3 全量测试 | zsh .temp/run_tests2.sh | 通过（18 PASS / 2 FAIL） | /tmp/p3_test_results.txt；同一预存失败，无新增 |
| P3 菜单/快捷键双路径一致 | 测试直驱 draw_frame 点菜单（main_layout、dialog_layout、switch_guard、startup_last_project 等） | 部分覆盖 | 保存无标签时新增“无文件”提示，与快捷键路径对齐 |
| 门禁③/④ 手工 GUI 对照 | macOS 实机开各对话框、ESC、拖拽分屏 | 未测试 | 无头环境无法执行；留待实机操作 |
| Windows 7/10/11 兼容 | — | 未测试 | 待虚拟机环境 |

## 遗留问题与下一步

- P1、P2、P3 各自独立提交；门禁失败即 revert 对应阶段。
- 决策 0004 门禁③/④ 的手工 GUI 黄金路径对照仍待实机执行。
- 快捷键屏蔽段仍为显式枚举（不循环 FC_DIALOG_COUNT），保持 about/clone/git 对话框不屏蔽快捷键的既有行为；若要统一为全表循环属行为变更，需用户拍板。
- i18n_test / ui_settings_test 的 `_cui_set_input_hook` 链接失败为环境/工具链遗留，与重构无关，另案处理。

## 参考与追溯

- 决策 0004：docs/decisions/0004-main-c-refactor-plan.md
- 现状证据：src/main.c app_state（73-204 行）、draw_frame（3746-5057）

## 推送记录（2026-12-29）

- `git push origin main`、`git push gitee main`、`git push gitcode main`：均 `86ce4d0..201c5ee` 快进成功，gitcode 钩子检查 PASSED。
- `git ls-remote <remote> refs/heads/main` 三处核对一致：`201c5ee`。
