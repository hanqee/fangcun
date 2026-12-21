# 任务：菜单重构（对齐小熊猫 C++）+ 工具链自动侦测

状态：进行中（macOS 全量验证通过；Win10 真机清单已更新待执行；未提交）

## 目标、范围与验收条件

- 目标 1：顶层菜单按小熊猫 C++ 惯例重组（文件 / 执行 / 视图 / 窗口 / 工具 / 帮助；无对应功能的菜单不造空壳）；所有设置收进「工具 → 选项」；新增「编译」（仅构建不运行，F9，与小熊猫一致）、「全部保存」「关闭全部标签页」「退出」。
- 目标 2：编译器自动侦测——扫描 PATH 与常见安装位置，`--version` 验证后生成套件列表，选项对话框用下拉选择（自动 / 检测到的套件 / 手动输入），CMake 路径同机制提供「自动」选项。
- 范围：macOS 开发验证 + Windows 交叉编译；不改单文件/项目后端的既有结果语义（新增 compile-only 路径为纯增量）。
- 验收：菜单结构对照小熊猫源码核实的 12 顶层菜单中的 6 个映射；compile-only 后端两语言编译通过且不运行；工具链侦测在本机（有 clang/cmake）返回非空；全部既有测试回归通过。
- 外部参考：小熊猫 C++（RedPanda-CPP，GitHub/Gitee，commit 90ce496d，GPL-3）**仅参考交互结构**（顶层菜单清单、F9=编译/F11=运行/F5=调试 快捷键、PATH 侦测思路），未复制任何代码。研究问题：主窗口菜单栏结构、编译器自动侦测机制。已核实：menuFile/menuExecute 等 12 个顶层菜单来自 `RedPandaIDE/mainwindow.ui`；`findSets()` 扫描自带工具链目录 + PATH 全部分支。

## 实施记录

- 2026-12-21：完成源码调研（见背景），方案获用户同意（菜单映射表 + 侦测设计 + F5 保留为构建并运行、新增 F9=编译）。
- 2026-12-21（实施）：
  - 快捷键：`src/shortcuts.c` 绑定表新增 `{ FC_ACTION_COMPILE, 0, CUI_KEY_F9 }`；`src/shortcuts.h` 枚举新增 FC_ACTION_COMPILE。
  - 单文件后端 compile-only：`fc_build_run` 拆为内部 `build_run_internal(doc, cc, cxx, out, do_run)`，新增 `fc_compile`（POSIX 与 `single_file_win.inc` 两分支都在编译成功后按 do_run 决定是否进入运行阶段）。
  - 工具链侦测模块 `src/toolchain.c/h`：收集 PATH（去重、仅绝对路径、Windows 用 `;` 分隔）+ 平台常见目录（Win：C:\mingw64、C:\msys64\mingw64\ucrt64、TDM、Strawberry、cygwin64、LLVM、CMake；macOS：/usr/bin、/usr/local/bin、/opt/homebrew/bin、CommandLineTools）；每目录按 gcc→clang→cc 顺序探测 C 编译器，存在性检查后跑 `--version`（3s 超时）验证并取首行为版本串；**家族由版本横幅判定**（macOS /usr/bin/gcc 是 clang 垫片，归入 Clang）而非可执行名；同目录同家族同版本去重；同目录配对 g++/clang++/c++ 为 cxx；cmake 同机制单结果。
  - main.c：新增 `compiler_cc/cxx`（设置 > FC_CC/FC_CXX 环境变量 > 检测首套件 > 单文件回退 "cc"/"c++"、项目传 NULL 走 CMake 默认）与 `cmake_tool` 加入检测层；`run_project` 拆出 `build_project`（F9=仅构建）；`compile_file`（F9 单文件=编译链接不执行）；`close_all_tabs`/`request_close_all` + 确认对话框；菜单栏重组为 文件/执行/视图/窗口/工具/帮助；「设置」顶层菜单删除，全部收进「工具 → 选项」对话框（语言/主题即时生效 + 套件下拉 + 重新检测 + CMake 下拉 + 生成器）；启动时设置全空才做一次侦测，否则留给选项对话框/重新检测；工具栏新增编译按钮（CUI_ICON_CHECK，F9）。
  - 决策偏离记录（相对已批方案的细化）：① 顶层「执行」菜单未设独立「运行」项——单文件模式无"只跑不编"的后端，AGENTS 禁止造空壳菜单；待有产物缓存后另议。② 输出面板开关只在「执行」菜单（+工具栏/Ctrl+J），「视图」仅缩放。③ 「关闭标签页/关闭全部」同时出现在 文件 与 窗口（文件生命周期 vs 标签管理两个视角，参照 VSCode 惯例）。
  - 侦测扫描触发：启动时 cc/cxx/cmake 三者全空才扫（典型首启）；部分配置用户在选项对话框首次打开或点「重新检测」时扫（同步，每次 `--version` 3s 上限，未装工具时秒回）。

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| `src/toolchain.h` / `src/toolchain.c` | 新增：套件/CMake 侦测模块 | 新增，已验证（macOS） |
| `src/single_file.c` / `single_file.h` / `single_file_win.inc` | fc_compile 拆分（do_run 参数） | 修改，POSIX 实测；Win 仅交叉编译 |
| `src/shortcuts.c` / `src/shortcuts.h` | F9 绑定 + 枚举 | 修改，测试通过 |
| `src/main.c` | 菜单重组、选项对话框、F9 接线、编译路径解析 | 修改，渲染冒烟 + 逻辑测试通过 |
| `src/ui_settings.h` / `src/ui_settings.c` | 枚举重命名（UI_BUILD_MENU→UI_EXECUTE_MENU、UI_SETTINGS→UI_TOOLS_MENU、UI_COMPILER_SETTINGS→UI_OPTIONS）+ 新增 15 词条 + 错误文案改指「工具 → 选项」；**文件格式 v3 未变** | 修改，测试通过 |
| `tests/toolchain_test.c` | 新增：侦测返回非空、家族/存在性/版本断言、重扫替换 | 通过 |
| `tests/shortcuts_test.c` | +F9 用例 | 通过 |
| `tests/single_file_test.c` | +fc_compile 成功/失败用例（run_exit 保持 -1） | 通过 |
| `tests/workspace_tabs_test.c` | +F9 单文件/项目、sync_dialog_choices 三态、close_all 确认门、选项对话框渲染冒烟（隐藏窗口 9 帧 × 3 选择态） | 通过 |
| `tests/ui_settings_test.c` | 文案断言同步（新错误文案 + 新菜单词条） | 通过 |
| `Makefile` | toolchain.o 规则/依赖/链接 | 通过（双平台） |
| `docs/win10-acceptance-checklist.md` | D7/D9 措辞更新 + 新增 C+2 节（E1–E9） | 待用户真机执行 |
| `docs/decisions/0002-cmake-project-mode.md` | 「构建菜单」→「执行菜单」措辞同步 | 完成 |

## 提交记录

- 2026-12-21 按模块分组提交本地（未推送）：`cf59b00` feat(single_file) 仅编译路径；`5a21500` feat(shortcuts) F9；`f459974` feat(toolchain) 侦测模块与测试；本任务 UI（菜单重组、选项对话框、F9 接线、工具链解析层）与 0022 的向导/项目界面同文件不可拆分，合入 `36387c9` feat(ide)；文档随 `docs` 提交。
- 剩余未提交：`SarasaFixedSC-TTF-1.0.44/` 下 9 个字重 TTF（不属于本任务，归属待用户确认）。

## 验证与遗留

- macOS（Intel x86_64，Apple clang 17）：`make` 与 `make CROSS=win`（llvm-mingw）均零告警零错误；`CUI_SCREENSHOT=/tmp/fcmenu.png ./build/fangcun` 启动冒烟通过（启动侦测执行、渲染、正常退出 exit 0）。
- 回归（全部 PASS）：single_file（含新 compile-only 用例）、toolchain（新）、project、ui_settings、shortcuts（F9）、workspace_tabs（含渲染冒烟）、cjk、font。
- 未验证：Windows 真机（清单 C+2 节 E1–E9 和受影响的 D7/D9 待用户执行；`single_file_win.inc` 的 do_run 分支仅交叉编译过，无运行证据）；选项对话框的鼠标交互在 macOS 仅自动渲染冒烟 + 逻辑测试，未经人工点击核对。
- 遗留：本次任务与 0022（CMake 项目模式）改动均未提交；「运行（不重新构建）」菜单待产物缓存设计后另立项。
