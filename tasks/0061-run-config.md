# 任务：运行配置补全（编译参数 / 链接库 / 运行环境）

状态：完成（代码与验证；提交待用户确认）

## 目标、范围与验收条件

- 目标：补齐小熊猫功能表 A 类五项——#19 编译参数自定义、#20 链接库配置、#21 运行环境变量、#22 工作目录配置、#23 命令行参数。单文件与项目两种模式均可配置，设置界面新增「运行」页并持久化到 ui-settings.json。
- 范围：设置结构体与 JSON 读写、进程层环境变量注入（跨平台）、单文件与项目构建/运行命令构造、选项对话框新页签、相应单元测试。不含：启动打开上次项目（#1，B 类）、调试器、自动保存。
- 验收条件：
  - 单文件 C 与 C++：附加编译参数、链接库生效（编译命令含附加项）；命令行参数、工作目录、环境变量在运行进程生效。
  - 项目模式：附加参数经 CMake 缓存变量生效；运行参数/工作目录/环境变量生效。
  - 设置往返：ui-settings.json 保存→加载字段一致；旧配置（无 run 块）加载不报错。
  - 环境变量格式 NAME=value，分号分隔；空值＝继承当前环境。
  - `make`（macOS）与 `make CROSS=win` 均编译通过。

## 实施记录

- 2026-12-24：设计定稿——进程层 `fc_process_run`/`fc_process_run_live` 增加 `env` 参数（NULL＝继承）；新增 `fc_build_config` 结构贯通 single_file 与 project；选项页新增「运行」页（index 3，模型页顺移至 4）。
- 2026-12-24：验证期修复进程层缺陷——`execve` 不搜索 PATH，注入环境后直接 execve 编译器名会失败并回退到继承环境的 execvp，注入丢失；改为按注入后的 PATH 逐目录重试（src/process.c 子进程分支）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h` | 新增 v13 运行配置字段与文案键 | 已验证 |
| `src/ui_settings.c` | 默认值、JSON 读写、中英文案 | 已验证 |
| `src/process.h` / `src/process.c` | 环境变量注入（execve / CreateProcessW 环境块） | 已验证 |
| `src/single_file.h` / `.c` / `single_file_win.inc` | fc_build_config 贯通单文件编译与运行 | 已验证 |
| `src/project.h` / `src/project.c` | 项目模式附加参数与运行配置 | 已验证 |
| `src/main.c` | 选项「运行」页与调用点接线 | 已验证 |
| `tests/ui_settings_test.c` | run 块往返用例 | 已验证 |
| `tests/process_env_test.c` | 环境变量注入冒烟 | 已验证 |
| `tests/single_file_test.c` | 附加参数/库/运行参数/目录/环境端到端 | 已验证 |
| `tests/project_test.c` | 项目模式附加参数经 CMake 生效 | 已验证 |
| `tests/log_test.c` | 调用点补 NULL env 参数 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 单文件附加编译参数/链接库生效 | macOS，single_file_test 新增用例：`-DFC_CFG_ON=1` 编译通过且运行输出 `flag=1`；`-lno_such_fc_lib` 使链接失败且错误含库名 | 通过 | `PASS: ... 0061 run config flags/libs/args/cwd/env` |
| 单文件运行参数/工作目录/环境变量生效 | 同上：`run_args="one two"` → `argc=3`；`run_cwd` → 输出含该目录；`run_env` → `env=injected` | 通过 | 同上 |
| 项目模式附加参数生效 | macOS，project_test 新增用例：非法 `-D` 标志使 `fc_project_build` 返回 FC_COMPILE_FAILED（参数经 CMake 缓存变量到达编译器） | 通过 | `PASS: project create/build/run ... broken source` |
| 设置往返与旧配置兼容 | macOS，ui_settings_test（临时 HOME）：run 块六字段保存→加载一致；无 run 块加载不报错 | 通过 | `PASS: install-dir json path, ... json roundtrip/tolerance` |
| 环境变量注入语义 | macOS，process_env_test：注入到达子进程、同名替换、空串继承 | 通过 | `process env PASS` |
| 回归 | log_test、workspace_tabs_test 全套重编译运行 | 通过 | `log_test ok`、`PASS: new/switch/reopen/close tabs ...` |
| 双平台编译 | `make`（macOS）与 `make CROSS=win`（llvm-mingw） | 通过 | 两目标均链接出 fangcun / fangcun.exe |

## 遗留问题与下一步

- 项目模式的运行参数/工作目录/环境变量与单文件共用 `fc_process_run` 注入路径，由 process_env_test 与单文件端到端用例覆盖；项目模式未单独重复验证环境变量的子进程观察点。
- 提交仅本地；未推送远端，待用户确认。

## 外部参考（如适用）

- 无外部内容引入；行为参考小熊猫C++ 设置界面（仅行为对照，不复制代码）。
