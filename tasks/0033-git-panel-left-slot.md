# 任务：Git 提交面板移入左侧工具窗口槽位，与项目面板互斥切换

状态：已完成（macOS 截图与回归测试验证，待用户实测）

## 目标、范围与验收条件

- 目标：此前 Git 提交面板（更改＋提交区）显示在编辑区右侧，挤压编辑器（用户截图反馈"糟糕的情况"）。要求：点击侧栏分叉图标后，Git 提交面板占据原项目面板的左侧槽位，编辑区固定不动；文件夹图标与分叉图标分别显示/隐藏各自面板，行为对齐 IDEA 左侧工具窗口。
- 范围：`src/main.c`（切换逻辑、面板头部、主布局、截图冒烟钩子）、`src/ui_settings.h/c`（新增隐藏提交面板文案）、`tests/panel_close_id_test.c` 场景更新。
- 验收条件：
  - 点分叉图标：Git 提交面板出现在左侧槽位，项目面板隐藏，编辑区宽度不变；
  - 点文件夹图标：项目面板回到左槽，Git 提交面板隐藏；再次点分叉图标关闭提交面板时自动恢复项目面板；
  - 提交记录（底部）面板不受影响，X/刷新按钮 id 仍互不相同（0031 约定）；
  - `make` 与全部既有测试通过。

## 实施记录

- 2026-12-21：
  - `toggle_git_panel` 改为互斥切换：打开提交面板时关闭项目面板；关闭提交面板时恢复项目面板；`toggle_project_panel` 打开项目面板时关闭提交面板。
  - 主布局：删除右侧 `cui_split "right"` 分支与 `right_ratio` 字段；左槽按 `git_panel_visible && is_repo` 决定渲染 `draw_git_changes_panel` 还是 `draw_project_panel`，共用 `sidebar_ratio` 分隔条；提交记录底部布局不变。
  - 提交面板头部新增 X 按钮（tooltip 新键 `UI_HIDE_GIT_PANEL`，中英文案"隐藏提交面板"/"Hide commit panel"），与项目面板 X、提交记录 X 文案互不相同，遵守 0031 的 tooltip→id 约定。
  - 侧栏文件夹图标的 selected/tooltip 逻辑随互斥简化。
  - 新增 `FC_SMOKE_WORKSPACE` 截图冒烟钩子：设了该环境变量时跳过欢迎页直接打开目录并展开两个 Git 面板，供 `CUI_SCREENSHOT` 验证主窗口布局。
  - `tests/panel_close_id_test.c` 场景改为新布局（提交面板在左槽＋提交记录在底部），断言不变。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 互斥切换、左槽渲染、面板 X、冒烟钩子 | 已验证 |
| `src/ui_settings.h` / `src/ui_settings.c` | 新增 `UI_HIDE_GIT_PANEL` 中英文案 | 已验证 |
| `tests/panel_close_id_test.c` | 更新为新布局场景 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 左槽布局外观 | macOS Intel，`FC_SMOKE_WORKSPACE=<repo> CUI_SCREENSHOT=/tmp/fc_git_left.png CUI_SCREENSHOT_FRAMES=3 ./build/fangcun` | 通过 | 截图：提交面板在左、编辑区固定、提交记录在底部 |
| 同帧按钮 id 唯一 | `panel_close_id_test`（重编译内嵌新 main.c） | 通过 | PASS |
| 既有回归 | `make`；`main_layout`、`dialog_layout`、`menu_dialog_close`、`workspace_tabs`（干净目录）、`ui_settings`（新 HOME） | 通过 | 全部 PASS；workspace_tabs 首跑失败系仓库目录残留旧夹具 projapp/，清理后通过 |
| 用户实测点击切换 | 待用户在运行中的 IDE 验证 | 未执行 | — |
| Windows 目标机 | 无环境 | 未执行 | 纯布局与状态逻辑，无平台分支 |

## 遗留问题与下一步

- 关闭提交面板固定恢复项目面板；若今后支持多面板同槽堆叠（dockspace），该策略需重审。
- 提交记录仍在底部整宽显示，与 IDEA 的 Commit 窗口内嵌 Log 不同，待用户反馈决定是否合并。

## 外部参考（如适用）

- 布局交互参考 IDEA 左侧工具窗口（仅模式参考，无素材搬运，遵守 AGENTS.md 第四节）。
