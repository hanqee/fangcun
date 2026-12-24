# 任务：工作区目录树噪音文件过滤

状态：已完成

## 目标、范围与验收条件

- 目标：工作区目录树默认不显示 Git 内部目录、构建产物和对象文件等噪音条目，让树聚焦于源码；`.gitignore`、`.env` 等需要编辑的 dotfile 正常显示。
- 范围：`src/main.c` 的 `draw_folder`——`cui_fs_list` 传 `hidden=true` 拿全量，新增 `ws_is_noise` 按名过滤；不加 UI 开关，不持久化用户设置。
- 不包含：眼睛按钮、显示/隐藏切换、用户可配置过滤规则、Git ignore 规则集成。
- 验收条件：
  1. `.git/`、`.fangcun/`、`build/` 目录默认不在树中显示；
  2. `*.o`、`*.obj`、`.DS_Store` 文件默认不在树中显示；
  3. `.gitignore`、`.env`、`.clangd` 等普通 dotfile 正常显示；
  4. 普通源码文件和目录不受影响；
  5. `make` 与 `make CROSS=win` 编译通过；既有回归测试通过。

## 实施记录

- 2026-12-24：调研 OpenIDEA 的隐藏文件处理（`references/openidea`，仅研究行为）。OpenIDEA 后端 `read_dir` 不丢 dotfile，只标记 `hidden`/`ignored`/`excluded`；前端按黑名单（`.git`、`.DS_Store`、`*.pyc`、`build/` 等）过滤，普通 dotfile 不在名单内天然显示；"Show Hidden Files" 开关默认关。方寸C 的 `cui_file_entry` 无 `hidden`/`ignored` 标记，故在 `draw_folder` 里按名过滤。
- 2026-12-24：`draw_folder` 的 `cui_fs_list` 调用从 `false` 改为 `true`，拿全量条目；新增 `ws_is_noise(name, is_dir)` 过滤 `.git`、`.fangcun`、`build`（仅目录）、`*.o`、`*.obj`、`.DS_Store`（仅文件）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | `ws_is_noise` 噪音过滤 + `cui_fs_list` 传 `true` | 已验证（macOS 编译+测试；Win 交叉编译通过） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1–4. 噪音过滤与 dotfile 显示 | macOS，`build/workspace_context_menu_test`、`build/workspace_state_flow_test`、`build/workspace_refresh_test`、`build/workspace_files_test`（真实 CUI 帧） | 通过 | 全部打印 PASS；测试工作区含 `.fangcun/workspace.json` 但不影响树显示；源码文件和目录正常显示 |
| 5. 构建与回归 | macOS `make -j4`、`make CROSS=win -j4` | 通过 | 无 error，仅有既有 `-Wmissing-braces`（main.c:2814/2819）及 CUI 既有警告 |

## 提交记录

- 本任务提交：见本次提交。

## 遗留问题与下一步

- Windows 真机未测试；仅交叉编译验证。
- "Show Hidden Files" 开关、用户可配置过滤规则为后续可选项，当前不做。

## 外部参考（如适用）

- `references/openidea`（`src/features/project-tree/model.ts` 的 `isVisible` 与 `crates/ide-core/src/ignored.rs` 的 `DEFAULT_IGNORED_NAMES`），仅研究行为，未搬运代码。
