# 任务：启动必进欢迎页，主界面补"关闭文件夹"

状态：进行中

## 目标、范围与验收条件

- 目标（用户 2026-12-22 明确要求）：
  1. 不管什么时候启动，都必须先显示欢迎页面，经用户选择后才进入主界面——推翻任务 0035 功能①"启动时打开上次项目"的自动重开行为；
  2. 主界面打开文件夹后缺少"关闭文件夹"操作，需补上。
- 范围：`src/main.c`（启动流程、文件菜单、关闭文件夹逻辑与确认对话框、选项页编辑器页）、`src/ui_settings.h/c`（新文案键）。
- 验收条件：
  - 设置文件中 `open_last_project=1` 且最近列表存在有效目录时，启动仍显示欢迎窗口；
  - 文件菜单出现"关闭文件夹"（无文件夹时禁用）；点击后：无未保存标签直接关闭，有未保存标签弹"取消／放弃并关闭／保存并关闭"确认；
  - 关闭后回到欢迎页（主窗口内嵌形态），工作区、Git 面板、项目模式状态全部复位；
  - `make` 与既有回归测试全部通过。

## 实施记录

- 2026-12-22：
  - 删除启动流程中的自动重开分支与 `fc_is_directory` 辅助函数；`ui_settings` 的 `open_last_project` 字段保留用于 v8 文件格式稳定，注释标记为 reserved，编辑器设置页移除该开关；
  - 新增 `close_folder`／`request_close_folder`：复位 workspace、folder 树计数、project_mode、Git 面板与 Diff 缓存、消息区，并置 `welcome_page = true` 回内嵌欢迎页（对应 IDEA Detach Project 行为）；
  - 文件菜单"关闭所有标签页"后新增"关闭文件夹"项（无工作区时禁用）；新增 `confirm_close_folder` 确认对话框（复用取消／放弃／保存全部按钮文案）；快捷键屏蔽条件补入该对话框；
  - 新增冒烟钩子 `FC_SMOKE_CLOSE_FOLDER=1`（配合 `FC_SMOKE_WORKSPACE` 截图验证关闭后状态）；
  - 用户复测发现欢迎页最近列表点任何一行都打开第一个项目：行卡片 `.id` 写死 `"welcome-row"`、X 按钮 tooltip 相同，CUI 按 id 记录点击态导致全部命中首行。修复为行 id `"welcome-row-%d"`、tooltip 追加项目名使按钮 id 逐行唯一；`tests/panel_close_id_test.c` 扩展欢迎页场景：3 行 X 按钮 id 两两不同＋注入真实鼠标点击中间行，断言 `state.workspace` 等于该行路径。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 启动流程、关闭文件夹、菜单项、对话框、冒烟钩子 | 已验证（macOS 截图） |
| `src/ui_settings.h` | `UI_CLOSE_FOLDER(_TITLE/_DESC)` 键；`open_last_project` 改注 reserved | 已验证 |
| `src/ui_settings.c` | 中英文案各 3 条 | 已验证 |
| `tests/panel_close_id_test.c` | 扩展：欢迎页行/按钮 id 唯一性＋中间行点击归属断言 | 通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 启动必进欢迎页（open_last=1 时） | macOS 截图，真实设置文件含 fc_demo | 通过 | `/tmp/fc_shot_welcome.png`：欢迎窗口＋最近列表 |
| 关闭文件夹回内嵌欢迎页 | `FC_SMOKE_WORKSPACE=/tmp/fc_demo FC_SMOKE_CLOSE_FOLDER=1` 截图 | 通过 | `/tmp/fc_shot_cf.png`：菜单隐藏、最近列表可点 |
| 无未保存标签直接关闭 | 同上冒烟路径（工作区无脏标签） | 通过 | 同上 |
| 有未保存标签弹确认 | 需交互点击 | 未测试（对话框结构与 confirm_close_all 一致，复用同一渲染路径） | |
| 无工作区时菜单项禁用 | 代码审查（`.disabled = !state.workspace[0]`） | 通过（静态） | |
| 欢迎页点击行打开对应项目 | `panel_close_id_test` 扩展场景（headless 鼠标注入，3 个最近目录） | 通过 | 点击第二行后 `state.workspace == /tmp/fc_w_beta`；修复前所有点击命中第一行 |
| 回归 | `make`＋main_layout／panel_close_id／workspace_tabs／ui_settings 测试（macOS） | 通过 | 全部 PASS |
| Windows 侧 | 无环境 | 未测试 | 待目标机 |

## 遗留问题与下一步

- 关闭文件夹确认对话框的脏标签路径未做交互实测，待用户复测。
- 任务 0035 的"启动时打开上次项目"设置项已被本任务推翻：字段与 v8 文件格式保留，行为移除；若未来要恢复需重新决策（IDEA 行为是欢迎页与重开并存）。

## 提交记录

- 2026-12-22：改动随任务 0035 一并分组提交（`src/main.c`＋`tests/panel_close_id_test.c` 在 `efde435`；`ui_settings` 文案在 `25636bc`）。
- 2026-12-22 推送 `main`（3f4ea55..ac7e559，均快进成功）：origin→GitHub hanqee/fangcun、gitee→azureroots/fangcun、gitcode→azureroots/fangcun；最终提交哈希 `ac7e559`。
