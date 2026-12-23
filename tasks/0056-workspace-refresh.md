# 任务：工作区面板新增刷新按钮

状态：部分完成（macOS 编译、测试与截图冒烟通过；Windows 交叉编译通过，真机未测试）

## 目标、范围与验收条件

- 目标：工作区（EXPLORER）面板标题栏除关闭按钮外提供刷新按钮；点击后刷新目录树：清理失效的目录展开状态并回收 `MAX_FOLDERS` 槽位，目录树滚动回到顶部，目录内容由下一帧立即模式枚举从磁盘重新读取。
- 范围：
  - `src/main.c`：新增 `folder_state_valid()` / `prune_workspace_folders()` / `refresh_workspace()`；`draw_project_panel` 标题栏加刷新图标按钮（仅已打开文件夹时显示）。
  - `src/ui_settings.h` / `src/ui_settings.c`：新增文案键 `UI_REFRESH_WORKSPACE`（中英）。
  - 测试：扩展 `tests/panel_close_id_test.c` 校验刷新按钮 CUI id 唯一性及空工作区不显示；新增 `tests/workspace_refresh_test.c` 覆盖清理、槽位回收、滚动回顶与点击接线。
- 不包含：右键菜单、新建/重命名/删除、过滤、折叠全部等面板能力；不重检 Git（Git 面板自带刷新按钮）；不重检 `project_mode`（根目录新增 `CMakeLists.txt` 仍需重开工作区生效）。
- 验收条件：
  1. 打开工作区后标题栏在 X 左侧出现刷新按钮；未打开文件夹时只显示关闭按钮；
  2. 刷新清理已不存在、非目录或（非 Windows）越出工作区的目录状态条目，保留有效条目的原顺序与展开/折叠状态；
  3. 128 个槽位占满后刷新可回收失效槽位，新目录重新可注册展开；
  4. 刷新后 `workspace-tree` 滚动目标位置归零；
  5. 刷新按钮与同帧底部提交记录面板刷新按钮的 CUI id 互不相同；
  6. `make` 编译通过，相关回归测试通过；Windows 实机未验证需标注。

## 实施记录

- 2026-12-23：确认现状与刷新语义。`draw_folder` 为立即模式、每帧重新枚举已展开目录，磁盘增删改本身会自动反映；刷新按钮的真实作用点是清理长期累积且仅在切工作区时清空的 `a->folders[]`（`MAX_FOLDERS=128`，占满后 `draw_folder` 显示“已达文件夹数量上限”并截断后续条目）、重置 `workspace-tree` 滚动位置。经用户批准执行。
- 2026-12-23：实现完成。`src/main.c` 新增 `folder_state_valid()`（非 Windows 走 `stat`+`realpath` 工作区归属校验，与 `draw_folder` 同规则；Windows 用 `GetFileAttributesW`+`FILE_ATTRIBUTE_DIRECTORY`）、`prune_workspace_folders()`（原地压缩数组，保留有效条目的顺序与 `open` 态）、`refresh_workspace()`（无工作区直接返回；剪枝后 `cui_scroll_to(ui, "workspace-tree", 0)`）；`draw_project_panel` 标题栏在 X 左侧加 `CUI_ICON_REFRESH_CW` 图标按钮，仅 `a->workspace[0]` 非空时显示。`ui_settings.h/c` 追加 `UI_REFRESH_WORKSPACE`（“刷新工作区” / “Refresh workspace”）。未改动 `draw_folder`、`folder_open`、`apply_workspace` 现有行为；不重检 Git 与 `project_mode`（范围外）。
- 2026-12-23：测试完成。`tests/workspace_refresh_test.c` 新增（包含真实 CUI 帧：剪枝保序/展开态、128 槽位回收后重新注册、按钮位于标题行“工作区”文字右侧、滚动目标 300 点击后归零、点击清掉失效条目且保留展开态、磁盘新增 `fresh.c` 刷新后出现在树中）；`tests/panel_close_id_test.c` 扩展项目面板与底部提交记录面板同帧刷新按钮 id 互异、工作区为空时仅剩提交记录刷新按钮。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0056-workspace-refresh.md` | 本任务记录 | 已验证（核对记录） |
| `src/main.c` | 目录状态剪枝、刷新逻辑、面板标题栏刷新按钮 | 已验证（macOS 编译+测试+截图；Win 交叉编译通过） |
| `src/ui_settings.h` | `UI_REFRESH_WORKSPACE` 文案键 | 已验证 |
| `src/ui_settings.c` | 中英文案“刷新工作区”/“Refresh workspace” | 已验证（ui_settings_test 通过） |
| `tests/panel_close_id_test.c` | 刷新按钮 id 唯一性与空工作区隐藏断言 | 已验证（macOS） |
| `tests/workspace_refresh_test.c` | 刷新剪枝/槽位回收/滚动回顶/点击接线测试 | 已验证（macOS） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1. 标题栏刷新按钮与空工作区隐藏 | macOS，`build/workspace_refresh_test <临时目录>`；`build/panel_close_id_test`；截图冒烟 `FC_SMOKE_WORKSPACE=<目录> CUI_SCREENSHOT=/tmp/fc_wsrefresh_smoke2.png build/fangcun` | 通过 | 冒烟截图左栏标题“EXPLORER”右侧依次为刷新与关闭图标；测试断言按钮在“工作区”文字右侧同一行且 x<300；空工作区帧中刷新图标仅剩底部提交记录 1 个 |
| 2. 失效条目清理与有效条目保留 | `build/workspace_refresh_test`（已删目录、工作区外目录、普通文件、指向工作区外的符号链接被剔除；`sub`(展开)/`other`(折叠) 顺序与状态保留） | 通过 | PASS 行语义一致，断言 `folder_count==2` 及顺序/`open` 值 |
| 3. 128 槽位回收 | 同上：填满 `MAX_FOLDERS` 后 `folder_open` 返回 NULL；剪枝后仅剩有效条目，`folder_open(other)` 重新成功 | 通过 | 断言 `folder_count==1`、新目录注册成功 |
| 4. 点击刷新滚动回顶 | 同上：`cui_scroll_to(ui,"workspace-tree",300)` 后模拟鼠标点击刷新按钮，断言 `ss->ty==0` | 通过 | 点击路径走真实 CUI 输入队列，非直接调用函数 |
| 5. 刷新按钮 CUI id 唯一 | macOS，`build/panel_close_id_test` | 通过 | 项目面板与底部提交记录面板同帧出现 2 个刷新图标，按钮 id 不同 |
| 6. 构建与回归 | macOS `make`；`make CROSS=win`；`main_layout_test`、`panel_close_id_test`、`md_preview_test`、`dialog_layout_test`、`workspace_tabs_test`、`workspace_state_flow_test`、`ui_settings_test`（临时 HOME）、`workspace_state_test`、`project_test`、`workspace_refresh_test` | 通过 | 各测试打印 PASS；`make` 与 `make CROSS=win` 仅保留既有 `-Wmissing-braces` 警告（main.c:2381/2386），无 error |
| Windows 真机（Win7/10/11）点击刷新与目录树表现 | 无对应环境 | 未执行 | 交叉编译通过，真机待验证 |

## 遗留问题与下一步

- Windows 实机未测试；`folder_state_valid()` 的 Windows 分支仅通过交叉编译，未在真机运行验证。
- 按范围约定：刷新不重检 Git 状态（Git 面板自带刷新按钮），也不重检 `project_mode`（根目录新增 `CMakeLists.txt` 需重开工作区才切到项目构建）。
- 刷新按钮仅回收失效的展开状态并复位滚动；有效目录的展开/折叠保持不变，不提供“全部折叠”。

## 外部参考（如适用）

- 无。
