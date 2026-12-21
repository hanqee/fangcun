# 任务：compilers 目录约定与自动侦测

状态：已完成（macOS 开发机验证；Windows 实机未测）

## 目标、范围与验收条件

- 目标：约定打包目录名 `compilers/`（放于 IDE 主目录下），用户或打包方把任意工具链（解压后的 MinGW-w64、llvm-mingw 等）丢进去即可被自动侦测，无需配置；侦测优先级高于系统 PATH。
- 范围：新增 `fc_toolchain_bundled_root()` 解析 `<程序目录>/compilers`；`fc_toolchain_detect_ex()` 把 extra roots 排在 PATH/平台目录之前扫描；`rescan_toolchains()` 注入内置根；新增测试。不含：设置界面改动、打包脚本、Windows 实机验证。
- 验收条件：
  - 侦测函数返回的 suites 中，额外根（含 `compilers/` 约定的根）贡献的套件排在系统 PATH 结果之前；
  - 脱离 PATH 的额外根（临时目录 + 假 gcc 脚本）能被侦测并出现在结果里；
  - 打包约定：工具链放 `<IDE 目录>/compilers/<任意名>/bin/`，侦测生效（依赖既有 `add_root_dirs()` 展开逻辑，不改动展开逻辑本身）；
  - macOS 开发机上无 `compilers/` 目录时无副作用、编译测试通过。

## 实施记录

- 2026-12-21：`fc_toolchain_bundled_root()` 复用 executable_dir 语义（Win `GetModuleFileNameW` / macOS `_NSGetExecutablePath`）拼 `compilers`；`fc_toolchain_detect_ex()` 调整扫描顺序为 extra roots → PATH/平台目录；`rescan_toolchains()` 把内置根置于用户 `toolchain_dirs` 之前。
- 2026-12-21 验证：过程中发现并修复一个既有缺陷——`collect_dirs()` 开头 `*count = 0` 会清空调用方先放入的额外根，导致重排后额外根实际被丢弃；已移除该重置（唯一调用方 `fc_toolchain_detect_ex` 本身将 count 初始化为 0，`add_dir` 负责去重）。
- 2026-12-21 验证：macOS 上 `clang` 编译 `tests/toolchain_test.c`（含新增内置根解析断言、空 PATH 下额外根优先断言）全部通过；`FC_TOOLCHAIN_TEST_ROOT` 指向含假 clang 与交叉 gcc 的临时根时，原有用例仍通过（2 套件、2 个目标）；`make` 构建 IDE 本体无警告。
- 遗留：Windows 7/10/11 实机验证未做（无环境），`GetModuleFileNameW` 路径解析与打包目录约定待实机确认；GUI 层面的启动自动扫描未做交互验证（单元测试已覆盖侦测逻辑）。
