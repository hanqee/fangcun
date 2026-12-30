# 任务：欢迎页设置入口绕过 open_options 致应用/确定失效

状态：已完成（验收条件经 macOS 无头回归验证，Windows 未测试）

## 目标、范围与验收条件

- 目标：修复缺陷——在欢迎页（独立欢迎窗口）的"自定义"页打开"设置"窗口后，改完点"应用"无效果、点"确定"既不生效也不关窗。
- 根因：欢迎页的四处入口（主题行齿轮、编辑器方案齿轮、按键映射"配置..."、"所有设置..."）直接置 `dlg.open[FC_DIALOG_OPTIONS] = true`，绕过 `open_options`，0083 S1 的整表草稿 `dlg.draft` 未做快照；此时草稿仍是全零值，`ui_validate_settings` 因 `tab_size = 0` 等越界恒失败，`options_apply` 只挂一条状态栏提示即返回，而欢迎窗没有状态栏，用户看不到任何反馈。
- 范围：`src/main.c` 的 `draw_welcome_customize`/`draw_welcome_page` 四处入口改走 `open_options`；新增无头回归 `tests/welcome_options_entry_test.c`。
- 不改：选项对话框的草稿管线本身（`options_apply`/`options_commit`/`options_cancel`）、欢迎页"自定义"页的版式与即时生效语义（0104 冻结口径）。
- 验收条件：
  1. 从欢迎页任一设置入口打开选项窗时，`dlg.draft` 等于当前 `prefs.preferences` 快照。
  2. 改主题后点"应用"：`prefs` 回写、落盘一次、选项窗保持打开。
  3. 点"确定"：提交成功且关闭选项窗。
  4. 全量无头回归不劣化。

## 实施记录

- 2026-12-30：四处 `a->dlg.open[FC_DIALOG_OPTIONS] = true;` 统一替换为 `open_options(a)`。`open_options` 在工具链未探测时会补一次 `rescan_toolchains`，欢迎阶段启动时已按同条件扫过（`fangcun_main` 内），故不新增阻塞点击。
- 2026-12-30：新增 `tests/welcome_options_entry_test.c`，以欢迎帧入口 `draw_welcome_frame` 驱动：点"所有设置..."→断言草稿快照有效→点"浅色"→点"应用"→断言 `prefs.theme` 与落盘 JSON、窗口仍开→点"确定"→断言关窗。
- 2026-12-30：反向验证——临时还原绕过写法后该测试在草稿断言处失败（`draft.tab_size` 为 0），确认测试确实覆盖本缺陷。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 欢迎页四处设置入口改走 `open_options` 正式入口 | 无头回归通过（macOS） |
| `tests/welcome_options_entry_test.c` | 欢迎页设置入口草稿快照与应用/确定语义的无头回归 | 已跑通（macOS） |
| `.temp/run_tests2.sh` | 新测试登记进 `NO_CUI` 分支 | 已改 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 草稿快照与打开语义 | macOS 无头帧测试 `welcome_options_entry_test`（1100×720 欢迎视口） | 通过 | `tests/welcome_options_entry_test.c` |
| 应用回写并落盘 | 同上（`prefs.theme` 与 `ui_load_settings` 断言） | 通过 | 同上 |
| 确定生效且关窗 | 同上（`dlg.open[FC_DIALOG_OPTIONS]` 断言） | 通过 | 同上 |
| 绕过写法可被测试捕获 | 临时还原四处入口后重跑 | 失败（预期） | 断言 `draft.tab_size == prefs.tab_size` 于 91 行失败 |
| 全量回归不劣化 | `zsh .temp/run_tests2.sh`（macOS，31 用例） | 通过 | `pass=31 fail=0` |
| Windows 7/10/11 实机 | 无对应环境 | 未测试 | — |

## 遗留问题与下一步

- 选项对话框校验失败时只在状态栏提示，欢迎窗没有状态栏：本修复消除了最常见的触发路径，但"校验失败无反馈"这一类问题仍在，后续可考虑在欢迎窗内给轻量提示。
- 欢迎窗实机点击核对未做（macOS 本机仅无头验证）。

## 外部参考（如适用）

- 无新增外部内容引入；仅使用仓库内已固定的 CUI amalgamation。
