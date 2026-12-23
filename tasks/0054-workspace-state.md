# 任务：项目工作区布局状态持久化

状态：部分完成（macOS 全部通过；Windows 真机与弹窗交互未测试）

## 目标、范围与验收条件

- 目标：项目关闭后再次打开时，恢复该项目的分屏比例、面板开关、打开的标签页与目录树展开状态（IDEA `workspace.xml` 思路，存于 `<项目根>/.fangcun/workspace.json`）。
- 范围：
  - 新增 `src/workspace_state.{c,h}`：窄状态结构 + cJSON 读写 + 原子落盘 + 校验兜底；
  - `src/main.c`：抽出 `apply_workspace()` 统一两个打开入口；切换/关闭项目/退出/tab 变化时保存；打开时恢复；
  - 已有 Git 仓库首次写入时弹窗确认是否把 `.fangcun/` 加入 `.gitignore`（不静默改用户文件，选择记住不再问）；
  - 新建项目模板 `.gitignore` 增加 `.fangcun/`；
  - `git.c` 增加 `fc_git_check_ignored()`（`git check-ignore`）。
- 不包含：光标行/滚动位置、窗口几何持久化、单文件（无工作区）模式持久化——留待后续。
- 验收条件：
  1. 单元测试：save/load 往返一致；缺文件/损坏 JSON 回退默认；ratio 越界整项回默认；含 `..` 逃逸的相对路径被拒；tab 超上限截断；`.gitignore` 追加逻辑（缺失创建、无换行补齐）；
  2. Headless 集成测试：打开项目→开 tab→切走→切回，tab/比例/面板恢复；脏 tab 切换时保留；`.fangcun/workspace.json` 在切换与关闭时被写入旧项目；
  3. `make` 与 `make CROSS=win` 通过；现有 `workspace_tabs_test`、`ui_settings_test`、`main_layout_test` 回归通过；
  4. Windows 真机（含空格/非 ASCII 路径）与弹窗交互：未执行则标注待验证。

## 实施记录

- 2026-12-23：方案评审确定方案 A（项目内存布局）；确认现有 `open_folder`/`open_workspace` 切换时不关旧 tab，本次规则定为：切换前保存旧项目→关闭干净 tab→保留脏 tab→恢复新项目 tab（`open_path` 自带去重）。`.gitignore` 交互采用弹窗确认（用户批准）。
- 2026-12-23：实现完成。新增 `src/workspace_state.{c,h}`（fc_ws_state 窄结构、cJSON 往返、tmp+rename 原子写、宽字符文件 IO、ratio clamp、`..` 逃逸拒绝、tab/folder 上限截断、`.gitignore` 幂等追加）；`main.c` 抽出 `apply_workspace()` 统一两个打开入口，接线保存（切换/关项目/退出/open_path/remove_tab）与恢复（比例、面板、目录树、tabs、MD 预览、活动 tab 按路径映射）；`git.c` 增 `fc_git_check_ignored()`；`ui_settings` 增 4 个弹窗文案键（中英）；模板 `.gitignore` 增 `.fangcun/`；Makefile 补 `workspace_state.o`。
- 取舍：崩溃时仅事件点之间的比例变化不落盘；同路径重开（A→A）不重复落盘但结果一致；窗口几何、光标位置、单文件模式持久化不在本次范围。
- 2026-12-23：提交分三组并推送三远程（main，均到 `ac6c526`）：
  `cebefcb` feat(workspace) 实现与接线、`b5b4ece` test(workspace) 两个测试、
  `ac6c526` docs(tasks) 本记录；origin(GitHub)、gitee、gitcode 推送返回
  `c52292f..ac6c526 main -> main`，`git ls-remote` 核验一致。
  工作区遗留两处非本任务改动未提交：`.gitignore` 追加与
  `tasks/0039-byok-agent-core.md` 的 Git 锚点笔记（来源为本任务之外的
  并发会话，保留原样待用户处置）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/workspace_state.h` | `fc_ws_state` 结构与 save/load/路径换算/`.gitignore` 追加接口 | 已验证（macOS） |
| `src/workspace_state.c` | cJSON 序列化、原子写、校验兜底实现 | 已验证（macOS） |
| `src/main.c` | `apply_workspace()` 统一入口、保存/恢复接线、`.gitignore` 确认弹窗 | 已验证（macOS） |
| `src/git.c` / `src/git.h` | `fc_git_check_ignored()` | 已验证（macOS） |
| `src/ui_settings.h` / `src/ui_settings.c` | 弹窗文案键（中英） | 已验证（编译+渲染冒烟） |
| `src/project.c` | 模板 `.gitignore` 追加 `.fangcun/` | 已验证（project_test 回归） |
| `tests/workspace_state_test.c` | 模块单元测试 | 已验证（macOS） |
| `tests/workspace_state_flow_test.c` | 切换/恢复/弹窗门控集成测试（include main.c） | 已验证（macOS） |
| `Makefile` | workspace_state.o 构建规则 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 单元：往返/缺省/损坏/ratio 越界/`..` 拒绝/tab 截断/rel-abs/gitignore 追加 | macOS clang，`build/workspace_state_test`（无参） | 通过 | PASS 行含 defaults/roundtrip/corrupt/clamp/escape/tab-cap/rel-abs/gitignore-append |
| 集成：切换落盘、干净 tab 关闭+脏 tab 保留、比例/面板/目录树/MD 预览/活动 tab 恢复、tab 编辑即时落盘、复制目录后相对路径仍可恢复 | macOS，`build/workspace_state_flow_test <临时目录>` | 通过 | PASS 行含 save-on-switch/restore/prompt gating |
| `.gitignore` 弹窗门控（未忽略→询问；记住选择不弹；check-ignore 生效后不弹）+ 对话框渲染冒烟 | 同上（`git init` 临时仓库；git 不可用时打印 note） | 通过 | 同上 PASS 行 |
| 回归 | `workspace_tabs_test`、`main_layout_test`、`md_preview_test`、`panel_close_id_test`、`dialog_layout_test`、`project_test`、`menu_dialog_close_test`、`shortcuts_test`、`cjk_editor_width_test`、`editor_wrap_test`、`toolchain_test`、`git_status_parse_test`、`agent_test`、`agent_img_test`，macOS | 通过 | 各 `build/<name>.out` PASS 行 |
| 构建 | macOS `make`；llvm-mingw `make CROSS=win`（补 `<direct.h>` 后） | 通过 | `build/fangcun` 与 `build/win/fangcun.exe` 均产出，无 error |
| 真实启动冒烟 | macOS `FC_SMOKE_WORKSPACE=<目录> CUI_SCREENSHOT=... build/fangcun` | 通过 | 退出后目录内生成 `.fangcun/workspace.json`，含默认布局 |
| `log_test`/`ui_settings_test`/`single_file_test`/`font_support_test` | macOS 临时目录参数 | 失败（与本任务无关） | 同命令在 HEAD worktree 复现相同失败；font_support 传约定参数 `1` 即通过。环境性/既有问题 |
| Windows 真机：含空格与非 ASCII 路径、只读项目目录、弹窗交互 | 无对应环境 | 未执行 | 待 Win7/10/11 轮次验证；交叉编译已通过 |

## 遗留问题与下一步

- 光标行/滚动位置、窗口几何、单文件模式持久化未做。
- 崩溃场景下拖动中的比例变化不落盘（仅事件驱动保存），与 IDEA 持续自动保存有差距。
- `log_test`、`ui_settings_test`（迁移用例）、`single_file_test`（新存 I/O）在本机 HEAD 即失败，另立问题排查，非 0054 引入。

## 外部参考（如适用）

- 仅作研究：IDEA `.idea/workspace.xml` 的每项目状态思路（未引入其代码或素材）。
