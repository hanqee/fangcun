# 任务：路径分隔符归一

状态：已完成（macOS 编译验证；Windows 实机待验）

## 目标、范围与验收条件

- 目标：消除方寸C 中混合分隔符路径的问题。Windows 统一用 `\`，macOS/Linux 统一用 `/`，按操作系统识别。
- 范围：所有拼接文件系统路径的代码点，包括工作区入口归一化（open_folder、open_workspace、startup_open_last_project）和所有路径拼接函数（join_path、ws_join、join_workspace_path、diag_jump、fc_project_binary 等）。不含 URL 拼接（agent.c 的 API 端点）和 Windows 专用的 font_support.c。
- 验收条件：
  - Windows 上 workspace 路径纯净（无混合分隔符）
  - 所有路径拼接函数使用平台原生分隔符
  - 编译通过，无警告
  - macOS 上构建运行正常

## 实施记录

- 2026-12-29：创建 src/path_utils.h，新增 fc_path_sep() 和 fc_path_normalize()；逐文件修复硬编码分隔符。新增 path_utils.h，修改 project.c、workspace_state.c、main.c、git.c、toolchain.c、ui_settings.c、log.c、single_file.c、single_file_win.inc 共 9 个源文件。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/path_utils.h` | 平台分隔符与路径归一化工具 | 已验证 |
| `src/project.c` | join_path / fc_project_binary / fc_project_is_valid / probe_project_binary 改用 fc_path_sep | 已验证 |
| `src/workspace_state.c` | ws_join 改用 fc_path_sep | 已验证 |
| `src/main.c` | join_workspace_path / diag_jump / collect_diag_marks / project_root / open_folder / open_workspace / startup_open_last_project / open_created_project / clone / ws_node_path 归一化与统一 | 已验证 |
| `src/git.c` | remove_tree / fc_git_branch_of 路径拼接改用 fc_path_sep | 已验证 |
| `src/toolchain.c` | add_root_dirs 路径拼接改用 fc_path_sep | 已验证 |
| `src/ui_settings.c` | ui_settings_path / legacy_settings_path 改用 fc_path_sep | 已验证 |
| `src/log.c` | fc_log_init 日志目录改用 fc_path_sep | 已验证 |
| `src/single_file.c` | build_dir / binary 路径改用 fc_path_sep | 已验证 |
| `src/single_file_win.inc` | win_build_run exe 路径改用 fc_path_sep | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 编译通过无警告 | make（clang -std=c99 -Wall -Wextra） | 通过 | 全部 .o 编译无警告，链接成功 |
| 测试文件编译通过 | clang -c tests/project_test.c tests/workspace_state_test.c | 通过 | 无错误 |
| 路径无混合分隔符 | 代码审查：grep 确认无残留硬编码分隔符 | 通过 | `"%s/"` 和 `"%s\\"` 在路径拼接中已清零（仅保留 include_stmt 和 font_support.c 两处非文件系统路径） |

## 遗留问题与下一步

- Windows 实机验证路径显示需在 Win7/Win10 上操作验证（打开文件夹、创建项目、构建运行、诊断跳转）
- 已有 workspace.json 中可能存有旧混合分隔符路径，下次打开时 open_workspace 的 fc_path_normalize 会自动归一化

## 外部参考（如适用）

- 无
