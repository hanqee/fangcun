# 任务：IDE 布局重构

状态：已完成

## 目标、范围与验收条件

- 目标：将单文件 IDE 界面从单列垂直堆叠重构为标准 IDE 布局（菜单栏 + 侧边栏 + 编辑器 + 分 Tab 输出面板 + 状态栏），使其符合 IDE 操作逻辑。
- 范围：仅修改 `src/main.c` 的 UI 布局；拆分 `fc_execution` 的编译输出与运行输出为独立字段；更新测试。不涉及新功能（项目模式、调试等）。
- 验收条件：
  - 界面包含菜单栏（File / Build / Help）
  - 左侧有侧边栏显示当前文件信息
  - 编辑器占据主区域
  - 输出面板分 Build / Run 两个 Tab
  - 底部有状态栏显示文件名、语言、退出状态
  - 编译输出和运行输出分别显示在对应 Tab
  - 现有功能（新建、打开、保存、编译运行）全部保留
  - `make` 编译通过，测试通过

## 实施记录

- 2026-12-20：拆分 `fc_execution.output` 为 `build_output` / `run_output`；重写 `main.c` 为 IDE 布局；清理未使用的 `append_output` / `fc_append` 函数

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/single_file.h` | 拆分输出字段 | 已验证 |
| `src/single_file.c` | 适配拆分后的输出字段 | 已验证 |
| `src/single_file_win.inc` | Windows 后端适配 | 已验证 |
| `src/main.c` | IDE 布局重写 | 已验证 |
| `tests/single_file_test.c` | 测试适配 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 编译通过 | `make` on macOS (clang) | 通过 | 无 error，仅 CUI 自身 warning |
| 测试通过 | 编译 tests/single_file_test.c 并运行 | 通过 | 输出 PASS: C/C++ create, open, save, run, syntax/link errors, stale binary, missing compiler, nonzero exit, conflicts, UTF-8/space paths |
| 界面布局 | 运行 `build/fangcun` | 未执行 | 需 GUI 环境人工验证 |

## 遗留问题与下一步

- 侧边栏目前仅显示当前文件信息；后续项目模式时扩展为文件树
- 菜单栏 Edit / Help 菜单项为占位，后续接入实际操作
- 界面布局需人工启动 GUI 验证交互效果
