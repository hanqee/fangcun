# 任务：修复提交记录面板关闭按钮误隐藏项目面板

状态：已完成（macOS 验证）

## 目标、范围与验收条件

- 目标：主界面中点击「提交记录」面板右上角 X，应只关闭提交记录面板；实际同时隐藏了项目面板。
- 范围：`src/main.c` 两个 Git 面板头部按钮、`src/ui_settings.h/c` 新增区分文案、新回归测试。
- 根因：CUI 的 `cui_icon_button_ex` 用 tooltip 文本参与按钮 id 推导（third_party/cui/cui.c `cui_icon_button_ex`）。提交记录面板的 X 沿用了与项目面板 X 相同的 `UI_HIDE_PROJECT_PANEL` 文案，同帧两按钮 id 相同，被 CUI 视为同一控件，一次点击两个处理器都返回 clicked。同帧并存的两个「重新检测」刷新按钮（更改面板与提交记录面板）也是同一 id，点击会连动刷新两次。
- 验收条件：
  - 点提交记录面板 X 只关提交记录；点项目面板 X 只关项目面板；
  - 同帧内所有 X 图标按钮与两个刷新按钮的 CUI id 互不相同（无头回归测试断言）；
  - `make` 与既有测试通过。

## 实施记录

- 2026-12-21：新增文案键 `UI_HIDE_LOG_PANEL`（隐藏提交记录）与 `UI_REFRESH_LOG`（刷新提交记录），提交记录面板头部的 X 与刷新按钮改用各自 tooltip，id 随之区分。新测试 `tests/panel_close_id_test.c`：渲染项目面板＋更改面板＋提交记录面板同帧，收集所有 X 图标按钮（父节点 id）与刷新按钮 id，断言两两不同。已验证该测试对修复前代码断言失败（`ids[a] != ids[b]`），对修复后通过。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 提交记录面板头部按钮改用独立 tooltip | 已验证 |
| `src/ui_settings.h` / `src/ui_settings.c` | 新增 2 个中英文案键 | 已验证 |
| `tests/panel_close_id_test.c` | 同帧图标按钮 id 唯一性回归测试 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 根因复现与修复判定 | macOS，`tests/panel_close_id_test.c` 分别对修复前（HEAD 版 main.c）与修复后编译运行 | 通过 | 修复前 `Assertion failed: (ids[a] != ids[b])`，修复后 PASS |
| 构建与既有测试 | macOS Intel，`make`；`ui_settings`、`dialog_layout`、`main_layout` | 通过 | 零错误；三测试 PASS |
| 用户实测点击行为 | 待用户在运行中的 IDE 复点验证 | 未执行 | — |
| Windows 目标机 | 无环境 | 未执行 | 纯文案与 id 逻辑，无平台分支 |

## 遗留问题与下一步

- CUI 以 tooltip 参与 id 推导是隐式约定：今后同帧新增同图标按钮时必须给不同 tooltip 或不同文案，否则会出现同类连动缺陷；本次测试只覆盖 X 与刷新按钮。
- 更改面板与提交记录面板的刷新按钮动作相同（都是 `refresh_git`），id 区分后不再连动，但未改为共享一个动作入口。

## 外部参考（如适用）

- 无外部代码引入；根因来自对 `third_party/cui/cui.c`（已固定版本 1.5.0）内 `cui_icon_button_ex` 实现的阅读。
