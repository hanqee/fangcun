# 任务：启动时打开上次项目

状态：部分完成（macOS 编译、测试与截图冒烟通过；Windows 交叉编译通过，真机未测试）

## 目标、范围与验收条件

- 目标：补齐 30 项功能对照中的 #1“启动时打开上次项目”。选项里已有的 `open_last_project` 字段与最近项目列表、每项目工作区状态恢复链路正式生效：开启时启动直接打开最近的文件夹并恢复布局与标签页；不可用时回退欢迎页。
- 范围：
  - `src/main.c`：新增 `path_is_dir()` 与 `startup_open_last_project()`；`fangcun_main()` 在 `FC_SMOKE_WORKSPACE` 之外优先尝试自动打开上次项目，否则进入欢迎窗口；外观页新增“启动时打开上次项目”开关。
  - `src/ui_settings.h` / `src/ui_settings.c`：更新 `open_last_project` 字段注释；新增分段标题文案键 `UI_SECTION_STARTUP`（“启动” / “Startup”）。
  - 测试：新增 `tests/startup_last_project_test.c`，覆盖开关判定、路径失效回退、自动打开后恢复工作区状态，以及选项对话框中开关渲染、点击切换与持久化。
- 不包含：清理或修复最近项目列表中已失效的路径、修改欢迎页最近项目交互；不改动 `open_last_project` 默认值（保持开启）；不涉及无工作区时的单文件恢复（单文件不在最近项目列表内）。
- 验收条件：
  1. 选项对话框“外观”页显示“启动时打开上次项目”开关（中英文均有文案），点击切换立即更新偏好并写入 `ui-settings.json` 的 `openLastProject`。
  2. 开关开启、最近项目列表首项为现存目录时，启动跳过欢迎窗口直接打开该目录，并恢复其 `.fangcun/workspace.json` 记录的标签页与布局比例、面板状态。
  3. 开关关闭、最近项目为空、首项不存在或首项是普通文件时，`startup_open_last_project()` 返回 false 且不产生副作用，启动回退欢迎页。
  4. `make` 编译通过；新增测试与相关回归测试通过；Windows 真机未验证需标注。

## 实施记录

- 2026-12-24：开始实施。核对现状：`ui_settings` 已持久化 `open_last_project`（默认 1）与 `recent_folders`，文案键 `UI_OPEN_LAST_PROJECT` 已存在于中英文表；但 `main.c` 未读取该字段，启动始终进入欢迎窗口，选项界面也没有该开关。决定以 `recent_folders[0]` 作为“上次项目”，仅校验其为现存目录，失效时回退欢迎页且不改动设置。
- 2026-12-24：实现完成。`src/main.c` 新增 `path_is_dir()`（Windows 走 `fc_wide` + `GetFileAttributesW`，其他平台走 `stat` + `S_ISDIR`）与 `startup_open_last_project()`（开关关闭/最近列表为空/首项为空或非目录时返回 false 且无副作用；有效时调用 `open_workspace()` 恢复 `.fangcun/workspace.json`）；`fangcun_main()` 在 `FC_SMOKE_WORKSPACE` 分支之后优先尝试 `startup_open_last_project()`，成功则跳过欢迎窗口，否则进入原欢迎窗口流程；选项对话框外观页在默认字号滑块之后新增“启动”分段标题与“启动时打开上次项目”开关（`cui_switch`，切换即 `persist_preferences`）。`src/ui_settings.h/c` 更新 `open_last_project` 注释并追加 `UI_SECTION_STARTUP`（“启动” / “Startup”）。未改动 `open_workspace` / `apply_workspace` 与欢迎页逻辑；只认最近首项，不回退到更旧条目。
- 2026-12-24：测试与冒烟完成。新增 `tests/startup_last_project_test.c`：预置含 `main.c` 标签、侧栏比例 0.33、项目面板可见的工作区状态；覆盖最近列表为空、开关关闭、路径不存在、首项为普通文件、失效首项后仍有有效旧项（不回退且最近列表不变）均返回 false；有效首项时自动打开并恢复工作区状态、清掉欢迎态；在选项外观页用真实 CUI 帧断言“启动”分段下存在开关，点击切换后偏好与 `ui-settings.json` 同步为 0 再切回 1。真实二进制截图冒烟：开启且首项有效时直接进入主界面并恢复 `main.c` 标签与 `src` 展开；首项缺失或关闭开关时回退欢迎页且最近列表原样保留。冒烟临时修改的 `build/config/ui-settings.json` 已用备份还原。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0057-startup-last-project.md` | 本任务记录 | 已验证（核对记录） |
| `src/main.c` | `path_is_dir()`、`startup_open_last_project()`、启动分流、外观页启动开关 | 已验证（macOS 编译+测试+截图；Win 交叉编译通过） |
| `src/ui_settings.h` | `open_last_project` 注释更新、`UI_SECTION_STARTUP` 文案键 | 已验证 |
| `src/ui_settings.c` | 中英文案“启动”/“Startup” | 已验证（ui_settings_test 通过） |
| `tests/startup_last_project_test.c` | 判定/回退/工作区恢复开关渲染与持久化测试 | 已验证（macOS） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1. 外观页开关渲染、点击切换与持久化 | macOS，`build/startup_last_project_test <临时目录>`（真实 CUI 帧与输入注入） | 通过 | 断言“启动”分段与“启动时打开上次项目”标签存在且同段（纵向距离 < 60）；点击后 `open_last_project` 由 1→0 并写入 JSON，再点回 1 并持久化；`ui_settings_test` 含中英文案目录校验通过 |
| 2. 自动打开并恢复工作区状态 | 同上；真实二进制截图冒烟 `CUI_SCREENSHOT=/tmp/fc_startup_smoke_auto.png CUI_SCREENSHOT_FRAMES=4 build/fangcun`（临时配置：`openLastProject: true`，最近首项为含 `src/main.c` 与 `.fangcun/workspace.json` 的工作区） | 通过 | 测试断言 `workspace` 匹配、欢迎态清除、`main.c` 标签恢复、`sidebar_ratio == 0.33`、`project_panel_visible`；截图显示直接进入主界面，含 `main.c` 标签、工作区 `src` 展开、侧栏约 1/3 宽 |
| 3. 关闭/空列表/缺失/非目录回退 | `build/startup_last_project_test`；真实二进制两次回退冒烟（首项不存在、开关关闭但首项有效，`/tmp/fc_startup_smoke_fallback.png`、`/tmp/fc_startup_smoke_off.png`） | 通过 | 测试断言各情形返回 false、`workspace` 为空、无标签、最近列表保持去重原序且失效首项未被改写；两张截图均显示欢迎页及原有最近项目条目 |
| 4. 构建与回归 | macOS `make -j4`；`make CROSS=win -j4`；`startup_last_project_test`、`ui_settings_test`（临时目录副本 + 临时 HOME）、`main_layout_test`、`panel_close_id_test`、`dialog_layout_test`、`md_preview_test`、`workspace_state_test`、`workspace_state_flow_test`、`workspace_tabs_test`、`workspace_refresh_test`、`project_test` | 通过 | 全部测试打印 PASS（exit 0）；`make` 与 `make CROSS=win` 仅保留既有 `-Wmissing-braces` 警告（main.c:2404/2409），无 error；冒烟后 `build/config/ui-settings.json` 与备份逐字节一致 |
| Windows 真机（Win7/10/11）启动自动打开与选项开关 | 无对应环境 | 未执行 | 交叉编译通过，真机待验证 |

## 遗留问题与下一步

- Windows 实机未测试；`path_is_dir()` 的 Windows 分支仅通过交叉编译，未在真机运行验证。
- 按范围约定：失效的首项路径不会从最近列表自动移除，启动直接回退欢迎页；不回退到更旧的最近项目。
- 无工作区时的单文件恢复不在本次范围内；单文件不在最近项目列表内。
- 实际生成的 `ui-settings.json` 仍将 `openLastProject` 存放在 `editor` 对象中（沿用既有键位），界面位置在“外观”页的“启动”分段。

## 外部参考（如适用）

- 无。
