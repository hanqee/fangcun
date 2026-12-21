# 任务：CMake 多文件项目模式（设计 + 实施）

状态：后端与 UI 已实现并通过 macOS 自动化验证；Windows 真机验证待用户执行（见遗留）

## 目标、范围与验收条件

- 目标：为标准可执行项目与库项目两类 CMake 模式产出设计分解（`docs/decisions/0002-cmake-project-mode.md`，已批准，九个决策点全部按推荐执行），并按下述五阶段实现：进程模块提取、模板生成 + 新建向导、项目检测 + 打开 + 构建、可执行运行 + F5 语义 + 状态栏、设置扩展。
- 范围：新建/打开/构建/运行 CMake 项目；单文件流程行为不变。不含调试器、多目标选择、CMakePresets、错误输出可点击跳转。
- 验收条件：按 AGENTS.md 最小验证矩阵——可执行/库 × C/C++ 全部「新建→配置→构建→（运行）」；错误路径（无 CMake、语法错误、冲突目录、非法名称、空格/中文路径）；单文件回归；两平台编译。

## 实施记录

- 2026-12-21（设计）：核实 CUI 表单控件可用性与 CMake 官方版本规则（3.16 基线）；设计分解成稿并获批准。
- 2026-12-21（阶段 1）：提取 `src/process.c/.h`（`fc_process_run` 统一 POSIX/Windows 子进程捕获，`tool_missing` 出参统一工具缺失判定）；单文件回归通过；两平台编译干净。
- 2026-12-21（阶段 2-4 后端）：新增 `src/project.c/.h`——名称校验（ASCII、首字符字母/下划线、`[A-Za-z0-9_-]`、≤63、拒绝 Windows 保留名）、目标目录排他创建、递归建目录、逐文件排他写入 + 失败保留清单（`report`）、CMake 配置（`-S`/`-B`、可选 `-DCMAKE_C/CXX_COMPILER`、默认生成器 Win=MinGW / Unix Makefiles）+ `--build -j`、产物运行（cwd=项目根）；`FC_CMAKE_MISSING` 结果码全链路（枚举、`fc_result_name`、双语文案）。
- 修复实现期发现的两处正确性问题：库名含 `-` 时派生合法 C 标识符与宏（`my-lib`→`my_lib`/`MY_LIB`）；静态库模板不再给 Windows dllimport（否则静态链接必失败），仅 SHARED 输出 dllexport/dllimport + `target_compile_definitions`。
- `fc_wide` 从 process.c 移为共享导出（project.c 与 single_file_win.inc 复用，消除重复定义）。
- 2026-12-21（阶段 2-4 UI，`src/main.c`）：文件菜单「新建项目…」单对话框向导（`cui_segmented` 类型/语言、库名单选、名称实时校验（`.hint`/`.error`）、位置输入 + 浏览、动态预览 = 目标路径 + `fc_project_preview` 文件清单、创建按钮按校验/冲突禁用）；`cui_dialog` 打开期间全局快捷键暂停。「打开文件夹」经 `fc_project_is_valid` 探测项目模式：侧栏、构建菜单（「构建项目」）、F5（=保存全部→配置→构建→可执行则运行；库仅构建并提示示例产物位置）、输出面板（项目级 configure+build 输出 / 运行输出）与状态栏（项目名 + 配置/构建/运行退出码）全部切换。创建成功切工作区并打开入口文件（库项目因编辑器仅支持 .c/.cpp，入口为实现文件 + usage 示例，头文件经工作区树查看——对设计第二节的一处偏差，原因是现有编辑器扩展名白名单）。
- 2026-12-21（阶段 5）：设置升级行式 `fangcun-ui-v3`（旧单行 v2 可读入并升级；新增 `cmake_path`、`generator` 字段，支持含空格的生成器名与路径；禁止换行注入）；工具链对话框（原「编译器设置」改「工具链设置」）增加 CMake 路径 + 生成器输入。
- 决策记录：放宽 `fc_project_build` 对 cmake/cc/cxx 路径含空格的拒绝（argv 直连无 shell，POSIX 正确；Windows 侧由 `fc_quote` 引号处理，逻辑正确但未实机验证——已列入 Win 真机清单）。

## 产物清单

- `src/project.h` / `src/project.c`（新增）：项目模式后端（校验/预览/创建/构建/运行/产物探测）
- `src/process.h` / `src/process.c`（新增，阶段 1）：共享子进程执行 + Windows `fc_wide` 导出
- `src/single_file.c` / `single_file_win.inc` / `single_file.h`：改用 `fc_process_run`；`FC_CMAKE_MISSING`
- `src/ui_settings.h` / `ui_settings.c`：v3 行式设置 + CMake/生成器字段 + 22 个新文案键（向导、工具链、项目状态栏）
- `src/main.c`：向导、项目模式检测与 F5 语义、项目级输出面板/状态栏、工具链对话框
- `tests/project_test.c`（新增）：2×2 矩阵 + 共享库 + `-` 名称 + 增量重建 + 冲突 + 非法名 + 无 CMake + 语法错误 + 既有非标准布局 + 空格/中文路径
- `tests/workspace_tabs_test.c`：追加向导端到端（创建→工作区切换→标签页→项目 F5 编译运行→冲突保留对话框→库项目仅构建）
- `tests/ui_settings_test.c`：改为 v3 语义（v2 升级、空格、截断/坏版本回退）；原文件中 v1 时期遗留的过时断言一并修正
- `Makefile`：project.o 依赖与链接；main.o 头依赖
- `fangcun-windows.zip` / `build/win/`：含项目模式的 Windows 交叉构建产物

## 验证记录（macOS x86_64，Apple clang，cmake 可用）

- `tests/single_file_test.c`：通过（C/C++ 全流程、语法/链接错误、旧产物不复活、缺编译器、非零退出、冲突、UTF-8/空格路径）
- `tests/project_test.c`：通过（app/lib × C/C++ + SHARED + `my-lib` 命名 + 自定义布局既有项目 + 空格/中文父路径；构建运行输出含预期文本；`fc_project_preview`/`fc_project_target_exists`/`fc_project_binary_exists` 断言）
- `tests/workspace_tabs_test.c`：通过（含项目向导与项目 F5 端到端：configure/build/run 退出码 0、运行输出含 `Hello, Fangcun!`、库项目 run_exit=-1 + 仅构建提示）
- `tests/ui_settings_test.c`：通过（v3 往返含空格、v2 升级、v1/坏版本拒绝）
- `tests/shortcuts_test.c`、`font_support_test`、`cjk_editor_width_test`：通过
- `make` 与 `make CROSS=win`（llvm-mingw）：零警告零错误
- 启动冒烟：`CUI_SCREENSHOT` 生成 2400×1560 浅色主题帧，应用带全部新代码正常启动渲染

## 提交记录

- 2026-12-21 按模块分组提交本地（未推送）：`15f4c2d` feat(process) 抽取进程模块；`fc5aecc` feat(project) 项目后端与测试；本任务的 UI 部分（向导、项目模式界面、设置 v3）与 0023（见 `tasks/0023-menu-toolchain.md`）同文件不可拆分，合入 `36387c9` feat(ide)；文档随 `docs` 提交。
- 剩余未提交：`SarasaFixedSC-TTF-1.0.44/` 下 9 个字重 TTF（不属于本任务，归属待用户确认）。

## 遗留与受影响场景

- 向导对话框与项目模式界面未做人工点击验证（无输入注入手段）——macOS 人工冒烟 + Windows 真机清单待用户执行；自动化已覆盖除控件渲染外的全部逻辑路径
- Windows 侧未验证项：MinGW Makefiles 生成器实际配置构建、`cui_quote` 对含空格 CMake 路径、dllimport 模板在 MSVC/MinGW 的实际链接（交叉编译仅验证过编译链接通过）
- 项目目录名不是合法标识符时（如含空格的既有项目）F5 仅构建不运行（UI_PROJECT_NOT_TARGET 提示），属设计决策点 9 的边界
- 单文件 F5 行为与此前版本一致，未受影响

- 关联：设计 `docs/decisions/0002-cmake-project-mode.md`；`tasks/0021-win10-acceptance.md`（Win 真机清单，需并入项目模式条目）
