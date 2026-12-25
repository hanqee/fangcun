# 任务：修复侧栏 Git 图标消失（配置污染兜底）

状态：已完成（待用户重启应用复验图标显示）

## 目标、范围与验收条件

- 背景：用户报左侧边栏两个 Git 图标（分支／历史）消失，无法打开 Git 提交面板与提交记录。
- 根因：`ui_settings_test` 被重新编译到 `build/` 根目录运行（违反任务 0060 的独立目录约定），把夹具值（`git_path=/git`、`cc=/cc`、`searchDirs=d0/d1`、字体 `My Font`、模型 `Test` 等）写进真实应用配置 `build/config/ui-settings.json`。`git_tool` 无条件优先使用配置路径，`/git` 不存在 → `fc_git_refresh` 探测失败 → `git_state.is_repo` 恒假 → 侧栏两个 Git 图标按设计隐藏。
- 范围：`git_tool` 对失效配置路径的回退兜底；`main_layout_test` 补两个 Git 图标的回归断言；清走污染源二进制。不改 Git 提交面板、提交记录标签及其他 Git 功能逻辑。
- 验收条件：
  - 配置 `git_path` 指向不存在的文件时，`git_tool` 依次回退 `FC_GIT`、工具链探测结果、`"git"`。
  - 配置 `git_path` 有效或为裸命令名时行为不变。
  - `main_layout_test` 断言 `is_repo` 为真时侧栏出现分支与历史两个图标。
  - `make`、`make CROSS=win` 零新增告警；既有测试不回归。

## 实施记录

- 2026-12-25：定位过程：绘制逻辑（`draw_project_entry` 中两个按钮）未被删除；日志显示 12-24 15:52 会话 Git 探测成功（`/usr/bin/git`），无「repo detection failed」记录；`build/config/ui-settings.json`（12-25 15:14 被运行中的应用再存盘）内为 0060 已知的夹具值指纹（`/git`、`d0/d1`、`My Font`、`Test`），确认配置再次被 `build/ui_settings_test`（12-24 23:02 编到 build 根）污染。
- 2026-12-25：`src/main.c` 新增 `git_path_usable`（Windows 走 `GetFileAttributesW`，其他平台 `stat`+`access(X_OK)`；裸命令名交给 PATH 解析），`git_tool` 仅在配置路径可用时才优先它，否则回退环境／探测结果。
- 2026-12-25：删除污染源 `build/ui_settings_test` 二进制；该测试须继续在 `build/tstate/uisettings/` 独立目录构建运行（源码头注释已有约定）。
- 2026-12-25：`tests/main_layout_test.c` 左侧工具条段补断言：置 `git_state.is_repo=true` 后分支与历史图标同在工具条内、位于文件夹图标下方 Agent 图标上方。

## 产物清单

- `src/main.c`：`git_path_usable` 与 `git_tool` 回退逻辑。
- `tests/main_layout_test.c`：侧栏 Git 图标回归断言。
- 删除：`build/ui_settings_test`（污染源，可按需重建）。

## 验证记录

- 命令：`make`、`make CROSS=win` 均通过、零新增告警；`tests/main_layout_test.c` 与 `tests/statusbar_gitlog_test.c` 重编后运行 PASS（测试内嵌 cui.c，链接不含 build/cui.o）。
- `main_layout_test` 新增段验证：非仓库时侧栏无 Git 图标；`is_repo=true` 时分支、历史两图标依序出现在文件夹与 Agent 图标之间。
- 环境：macOS x86_64；Windows 分支为交叉编译通过，运行未测试。
- 兜底逻辑（`git_path_usable` 对 `/git` 判不可用回退探测值）依赖启动工具链探测，重启应用后在真机确认图标恢复。

## 遗留问题与下一步

- 用户需重启方寸C（并加载新构建的二进制）后确认图标恢复；兜底后即使配置仍含 `/git` 也能显示。Windows 侧用 `make package-win` 产物 `dist/fangcun-win.zip`（2026-12-25 15:31，exe 含本修复）实机测试。
- `build/config/ui-settings.json` 中 `cc=/cc`、`cxx=/cxx`、`cmake=/cmake`、字体 `My Font`、模型 `Test`、`searchDirs=d0/d1` 仍为夹具残留，属其他工具链/显示/智能体配置，未在本次范围内处置，需用户在选项界面重配或清空回退自动探测。
- 测试运行约定仅靠源码头注释约束，后续可考虑在构建脚本层面禁止把该测试编到应用目录。
