# 0029：Git 集成

## 目标

为方寸 IDE 添加 Git 版本控制支持，不打包 Git 客户端二进制文件，通过调用系统 `git` 命令实现。

## 验收条件

- 打开 Git 仓库文件夹时，侧边栏显示 Git 图标（分支 + 历史）
- 点击分支图标切换到"更改"面板：文件列表 + 暂存全部 + 提交信息 + 提交按钮 + Diff 预览
- 点击历史图标切换到"提交记录"面板：最近 20 条提交
- 工具菜单包含 Git 子菜单：初始化仓库、暂存全部、推送、拉取
- 状态栏显示当前分支名（有未提交更改时带 `*`）
- 选项对话框可配置 Git 路径
- 未安装 Git 时不崩溃，面板显示提示信息

## 变更文件

| 文件 | 用途 |
|------|------|
| `src/git.h` | Git 操作接口：状态/提交/历史/Diff/Push/Pull |
| `src/git.c` | Git 操作实现：通过 `fc_process_run` 调用系统 git，解析 porcelain/oneline 输出 |
| `src/toolchain.h` | `fc_toolchains` 增加 `git`/`git_version` 字段 |
| `src/toolchain.c` | 扫描目录时检测 git 可执行文件 |
| `src/ui_settings.h` | `ui_settings` 增加 `git_path`；新增 17 个 Git 相关文本键 |
| `src/ui_settings.c` | v6 格式读写 git_path；Git 文本字符串（中/英） |
| `src/main.c` | Git 侧边栏图标、面板切换、提交对话框、状态栏分支指示、菜单项 |
| `Makefile` | 编译 `git.c` |

## 实现摘要

- **工具发现**：复用现有 toolchain 检测流程，git 路径解析顺序为用户配置 → `FC_GIT` 环境变量 → 检测到的路径 → `"git"`
- **Git 操作层**：`git.c` 封装 init/add/commit/diff/push/pull，全部通过 `fc_process_run` 的 argv 数组传参，不拼接 shell 字符串
- **UI 集成**：项目面板内切换——侧边栏 Git 分支图标切换到"更改"面板，历史图标切换到"提交记录"面板，与文件树互斥显示
- **设置持久化**：设置文件升级到 v6 格式，在 CMake 路径后增加 Git 路径行

## 验证

- macOS 编译通过，无警告
- 未在 Windows 上验证（未测试）
- 未实际运行 GUI 验证交互（编译通过，UI 逻辑待手动验证）
