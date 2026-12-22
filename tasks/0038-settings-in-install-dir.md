# 任务：设置与用户数据迁移到安装目录

状态：已完成

## 目标、范围与验收条件

- 目标：方寸 IDE 的配置数据与用户数据不再写入系统用户主目录（`%APPDATA%\fangcun`、`$HOME/.fangcun`），统一保存到程序安装目录（运行时可执行文件所在目录）下；配置数据放 `config/` 子目录，未来用户数据放 `user/` 子目录。
- 范围：修改 `ui_settings_path()` 的路径解析；抽取可执行文件目录公共函数；旧设置文件首次启动时迁移到新位置；同步更新单测与 README。不涉及单文件编译产物（仍在系统临时目录）与项目构建目录（仍在项目内）。
- 验收条件：
  - `ui_settings_path()` 返回 `<安装目录>/config/ui-settings.txt`，并确保 `config/` 目录存在。
  - 首次启动时若新文件不存在而旧位置（`%APPDATA%\fangcun\ui-settings.txt` 或 `$HOME/.fangcun/ui-settings.txt`）存在，加载旧文件并写入新位置，不丢失工具链路径等配置。
  - `ui_settings_test` 通过；`make` 通过。

## 实施记录

- 2026-12-22：将 `fc_install_dir()` 抽到 toolchain.c（Windows 用 `GetModuleFileNameW`，macOS 用 `_NSGetExecutablePath`），`fc_toolchain_bundled_root()` 与 font_support.c 的 `executable_dir()` 改为复用它；`ui_settings_path()` 改为安装目录下 `config/ui-settings.txt`；新增 `ui_load_settings_migrating()`，新文件缺失时加载旧路径文件并回写新位置；main.c 启动改用迁移加载；单测新增安装目录路径断言与迁移用例；README 更新设置文件位置说明。
- 取舍：安装目录自带尾部分隔符，拼接子目录时不再额外加分隔符（测试中曾因多写一个 `/` 断言失败，已修正）。旧文件迁移采用"读旧写新"而非移动文件，旧文件保留不删，避免迁移失败丢配置。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/toolchain.c` | 新增 `fc_install_dir()`，`fc_toolchain_bundled_root()` 复用 | 已生成 |
| `src/toolchain.h` | 声明 `fc_install_dir()` | 已生成 |
| `src/ui_settings.c` | 设置路径改为安装目录 `config/`，新增迁移加载 | 已生成 |
| `src/ui_settings.h` | 声明迁移加载函数 | 已生成 |
| `src/font_support.c` | 复用 `fc_install_dir()`，删除重复实现 | 已生成 |
| `src/main.c` | 启动时走迁移加载 | 已生成 |
| `tests/ui_settings_test.c` | 路径断言改为安装目录，新增迁移用例 | 已生成 |
| `README.md` | 更新设置文件位置说明 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 设置路径解析 | `ui_settings_test`（macOS，clang） | 通过 | 测试输出 PASS |
| 旧文件迁移 | `ui_settings_test` 迁移用例 | 通过 | 见测试 |
| 整体构建 | `make`（macOS） | 通过 | 构建产物 |

## 遗留问题与下一步

- 若安装目录只读（如 Windows Program Files 且无写权限），保存设置会失败并打印错误；发行时应安装到用户可写目录，或在只读场景下降级提示。
- `user/` 目录暂无数据可存（最近项目列表属于配置，随设置文件存放），待出现真正的用户数据时再创建。

## 提交与推送

- `7cd01bb` refactor(toolchain): 抽取 fc_install_dir 供安装目录解析复用（toolchain.c/h、font_support.c、Makefile）
- `76f16b0` feat(settings): 设置文件迁移到安装目录 config 并自动迁移旧配置（ui_settings.c/h、main.c、ui_settings_test.c）
- `4a54c65` docs: 说明设置文件新位置并记录迁移任务（README.md、tasks/0038）
- 三远端推送均成功（fast-forward `6c19f2e..4a54c65`）：origin(GitHub)、gitee、gitcode，目标分支 main，最终哈希 4a54c65。

## 外部参考（如适用）

- 无。
