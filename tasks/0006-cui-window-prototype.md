# 任务：C＋CUI 最小窗口原型

状态：部分完成（历史阶段记录；后续单文件实现见 `0009-single-file-loop.md`）

## 目标、范围与验收条件

- 目标：开始 Fangcun 的 C 语言桌面实现，构建可见标题、说明文字和点击后状态变化的最小窗口。
- 范围：固定 CUI v1.5.0 对应提交，编写最小 C 程序和构建配置；优先在当前 macOS 环境验证构建和交互。暂不实现编辑、C/C++ 编译运行、调试，也不宣称 Windows 兼容。
- 验收条件：依赖来源、提交、许可与构建方式可追溯；窗口含标题、文字和按钮，点击可改变状态；在能获得的环境中记录真实构建与运行结果，Windows 7/10/11 P01–P09 保持未执行。

## 实施记录

- 启动：已阅读仓库规则、决策文档和最小窗口清单。研究上游的具体问题是：v1.5.0 的窗口、文字、按钮 API 及平台/构建依赖如何用于最小原型；只为集成固定依赖，不参考其他 IDE 实现。
- 实施：核对上游标签对应提交；采用该版本发布的 `cui.c`/`cui.h` amalgamation 并校验 SHA-256，引入 MIT、字体 OFL、图标 ISC、Unicode 许可文本及第三方清单。以 C99 写窗口、说明文字、按钮及状态计数；用 Makefile 将源码与构建产物分开。未复制其他 IDE 的源码或素材。
- 验证：macOS x86_64、Apple clang 17.0.0，`make -j2` 退出 0；上游 amalgamation 有 3 条编译警告。软件渲染启动并使用 CUI 截图钩子保存 1800×1200 PNG 后退出 0；无法使用原生桌面控制，因此未实际点击按钮，不能判定 P03 通过。无 Windows 测试机，P01–P09 均未执行。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 最小窗口与按钮状态 | 已编译；点击待验证 |
| `Makefile`、`.gitignore` | 构建及产物隔离 | macOS 构建已验证；Windows 待验证 |
| `third_party/cui/` | 固定上游 amalgamation、许可及来源记录 | 哈希与文件已核对 |
| `README.md` | 构建方式及功能边界 | 已回读 |
| `tasks/0006-cui-window-prototype.md` | 任务与证据记录 | 已回读 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| CUI 依赖和许可 | 上游标签及 SHA-256；核对 `LICENSE*` 与 `THIRD_PARTY.md` | 通过（文件核对） | `v1.5.0` → `f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3`；`third_party/cui/README.md` 记录两项发布资源哈希 |
| macOS 构建 | Apple clang 17.0.0；`make -j2` | 通过 | 退出 0；`build/fangcun` 存在；上游 CUI 有 3 条警告 |
| macOS 软件渲染启动与截图 | `CUI_RENDERER=software CUI_SCREENSHOT=<临时路径> CUI_SCREENSHOT_FRAMES=2 ./build/fangcun` | 通过（自动截图与正常退出） | 退出 0；生成 1800×1200 PNG；标题、说明、按钮和计数需以截图视觉核对 |
| 按钮实际点击、状态前后变化 | 原生桌面交互 | 未执行 | 当前 CUA 运行时不可用；不能用静态截图或源码代替 P03 |
| Windows 7/10/11 P01–P09 | 目标系统实测 | 未执行 | 尚无目标系统环境；Windows 分支也未编译 |

## 遗留问题与下一步

- 最小窗口在 macOS 上已构建并自动截图，但按钮点击交互未实测；需在可操作桌面的环境中完成前后计数验证，及最小化/缩放/关闭等路径。
- Windows 7/10/11 的构建、发行依赖和 P01–P09 仍待合法测试环境逐系统执行；不要外推当前 macOS 结果。本记录是最小窗口阶段快照；其后单文件 C/C++ 原型实现及尚未完成的交互验收见 `tasks/0009-single-file-loop.md`，CMake 项目和调试仍未实现。
- 最终发行包需再次核对所包含的上游字体/Unicode 许可和运行依赖。

## 外部参考（如适用）

- 引入外部内容：<https://github.com/yappologistic/CUI>，发布版 `v1.5.0` / 提交 `f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3` 的 `cui.c`、`cui.h`，仅作为界面库，不以其他 IDE 为基础。上游 MIT 许可和第三方清单及相关字体/Unicode 许可文本存于 `third_party/cui/`；具体哈希见其中 `README.md`。上游 Getting Started 和 Tutorial 仅用于确认 API/构建用法。
