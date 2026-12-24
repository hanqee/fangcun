# 任务：运行期配置目录自愈与 Git 检测失败可见化

状态：完成（代码与验证；提交待用户确认）

## 目标、范围与验收条件

- 背景：用户报「日志里提示 Fangcun: could not save UI settings（两次）」与「左侧侧栏 Git 分叉图标和日志图标都不见了」。排查发现保存失败与本会话调试中 `rm -rf build/config` 有关：运行中的实例 `preferences_path` 仍指向已删除目录，每次 persist 均失败；这暴露了保存路径不自愈的真实缺陷。Git 图标在最新构建（13:48，含 13:34 图标修复）中逻辑正确，消失只能来自 `git_state.is_repo` 为假，而失败原先无任何日志可查。
- 范围：`src/ui_settings.c` 保存前确保父目录存在；`src/git.c` 仓库探测失败时输出警告日志。其余不动。
- 验收条件：
  - 删除配置目录后调用 `ui_save_settings` 能重建目录并保存成功。
  - `ui_settings_test`、`single_file_test` 等既有测试不回归。
  - `make` 与 `make CROSS=win` 双平台编译通过。

## 实施记录

- 2026-12-24：`ui_save_settings` 在写临时文件前对路径父目录调用 `ensure_dir`（目录运行期被外部删除时自愈重建），并补 `static` 前向声明。
- 2026-12-24：`fc_git_refresh` 仓库探测失败（rev-parse 非零/缺失/进程错误）时 `FC_LOGW("git", ...)` 记录目录、git 工具与退出码，便于定位侧栏图标消失原因。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.c` | 保存前 ensure_dir 自愈 + 前向声明 | 已验证 |
| `src/git.c` | 仓库探测失败警告日志（该文件同时含 0061 的 fc_process_run env 接线，与运行配置组同提交） | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 配置目录删除后保存自愈 | macOS：rm -rf build/config 后以默认设置调用 ui_save_settings | 通过 | `SAVE OK`，目录重建 |
| 回归 | macOS：ui_settings_test、single_file_test（含 0061 端到端用例） | 通过 | 两个 `PASS` |
| 双平台编译 | `make` 与 `make CROSS=win`（llvm-mingw） | 通过 | fangcun / fangcun.exe 均链接成功 |

## 遗留问题与下一步

- 用户侧栏图标消失的确切原因待其重跑后从日志确认：新日志会在 git 探测失败时给出警告行；若仍无警告且图标仍缺，则问题在绘制层，需另查。
- 用户原 `build/config/ui-settings.json` 在本会话调试中被误删（rm -rf build/config），已如实告知；现存文件为默认设置。
- 提交仅本地；未推送远端，待用户确认。

## 外部参考（如适用）

- 无外部内容引入。
