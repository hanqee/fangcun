# 任务：工具链页改为目录自动探测与 Git 留空自动

状态：已完成（Windows 实机验证除外）

## 目标、范围与验收条件

- 目标：选项→工具链页以“自动探测”为中心。用户只需指定编译器安装目录（如 `C:\mingw64`），方寸C 自动探测其中的 gcc、g++、make 等程序并只读展示；Git 路径默认留空＝自动（环境变量 PATH → 磁盘常见安装目录），用户手动填写才固化，应用时不再把探测结果回填进配置。
- 范围：
  - `toolchain` 模块：套件增加 make 探测；常见目录补充 Git for Windows 标准安装位置。
  - `project` 构建：把探测到的 make 以 `-DCMAKE_MAKE_PROGRAM` 传给 CMake（Makefiles 系生成器）。
  - 设置：新增“编译器目录”（compiler_root）持久化；移除套件下拉与手动 cc/cxx 输入入口（旧配置中的 cc/cxx 在应用时清除，恢复自动）。
  - 选项页 UI 与中英文文案。
  - 不包含：gdb 调试器探测、Ninja 支持、多套件并行选择。
- 验收条件：
  - 指定含 gcc/g++/make 的目录后，重新检测能在页面看到探测结果，单文件编译走探测到的编译器。
  - 项目模式 CMake 配置在编译器目录不在 PATH 时也能找到 make（MinGW Makefiles）。
  - Git 输入框留空时按 配置→FC_GIT→PATH→磁盘常见目录 解析；填写后固化优先。
  - 设置保存/加载（含旧版本迁移）往返一致；headless 测试通过。

## 实施记录

- 2026-12-24：确认现状：探测已覆盖 PATH/常见目录/compilers//搜索目录，但 make 未探测；Git 输入框会被探测值回填固化；套件下拉三态理解成本高。按讨论定稿改法。
- 2026-12-24：`fc_suite` 增加 `make` 字段，`add_suite` 末尾 `find_make()` 依据 cc 目录探测 mingw32-make/make/gmake 并核验存在；`platform_dirs` Windows 段补 `C:\Program Files (x86)\Git\cmd` 等 Git 标准位置。
- 2026-12-24：`fc_project_build` 增加 `make` 参数；当生成器含 "Makefiles" 且 make 非空时以 `-DCMAKE_MAKE_PROGRAM=<path>` 追加到 configure 命令行。
- 2026-12-24：`fc_ui_settings` 增加 `compiler_root`；JSON 读写新增 `compilerRoot` 键，缺键时 `json_string` 保默认。移除套件下拉与手动 cc/cxx 输入的行；应用时把 `cc_path`/`cxx_path` 清空回自动。
- 2026-12-24：`rescan_toolchains()` 探测根顺序改为 compiler_root → 内置 compilers → 旧搜索目录；`open_options()` 载入 compiler_root、Git 仅取配置值不回填；工具链页新增“编译器目录”行（浏览＋重新检测）与只读“探测结果”（每套两行：版本·target，gcc/g++/make 目录，缺失标注）。Git 输入框 placeholder 改为“留空＝自动”。
- 2026-12-24：更新受影响测试与 i18n（zh/en 表各删 7 项、增 4 项，索引对齐）；顺带修复 0061 遗留的 `git_status_parse_test.c` 两处 `fc_process_run` 缺 env 参数（补 NULL）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/toolchain.h` / `src/toolchain.c` | 套件 make 字段与探测；Git 常见目录 | 已验证（macOS/交叉编译） |
| `src/project.h` / `src/project.c` | fc_project_build 传入 make | 已验证 |
| `src/ui_settings.h` / `src/ui_settings.c` | compiler_root 持久化与文案 | 已验证 |
| `src/main.c` | 工具链页 UI 重做与应用逻辑 | 已验证（headless） |
| `tests/*` | 相应测试更新 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| make 探测 | `tests/toolchain_test.c`（macOS clang，默认 cc 旁有 make；假 root 放可执行 fake make） | 通过 | `PASS: toolchain detection ...`、`PASS: extra root beats PATH ...`；断言 `scan.suites[0].make[0]` 及 root 前缀匹配 |
| 额外根多目标 | `FC_TOOLCHAIN_TEST_ROOT=/Users/hanqee/toolchain/llvm-mingw` 跑 toolchain_test | 通过 | `extra root ... contributed 6 suite(s), 6 distinct target(s)`（含各 w64 target） |
| CMAKE_MAKE_PROGRAM 传递 | `tests/project_test.c`（带 make 形参的 rebuild 用例） | 通过 | `PASS: project create/build/run app+lib C/C++, rebuild, ...` |
| 设置往返（含 compiler_root） | `tests/ui_settings_test.c`（新增 compilerRoot 往返＋缺键保默认；HOME=临时目录） | 通过 | `PASS: ... json roundtrip/tolerance ...` |
| 工具链页 UI | `tests/dialog_layout_test.c`＋`workspace_tabs_test.c` 渲染冒烟（headless，4 窗口×2 缩放，CMake 长 banner 弹层） | 通过 | `PASS: six dialog pages ... long-label popup stay bounded, footer visible, body scrolls only when needed` |
| Git 留空自动 | `git_tool()` 走查：preferences.git_path→FC_GIT→toolchains.git→"git"，open_options 不再回填；main.c 逻辑经上述布局/渲染测试覆盖 | 通过（代码级） | Windows 常见目录已进 platform_dirs；实机行为待用户验证 |
| 全量回归 | `make -j4`（macOS）＋`make CROSS=win`（llvm-mingw）＋10 个含 main.c 的 headless 测试＋single_file/log/process_env/git_status | 通过 | 两次构建无错误；`build/run_tests.sh` 10 项全 OK；其余测试各自 `PASS` |

## 遗留问题与下一步

- Windows 实机验证（C:\mingw64 目录、Git 标准安装路径）待用户在 Win10/Win11 上执行。

## 外部参考（如适用）

- 无新增外部内容。
