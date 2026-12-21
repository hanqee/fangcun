# 决策 0002：CMake 多文件项目模式（设计分解，待批准）

状态：已批准并实施（2026-12-21）。九个决策点全部按推荐执行。实施与验证证据见 `tasks/0022-cmake-project-mode-plan.md`。实施中的一处偏差：库项目创建后开入标签页的入口文件是实现文件 + usage 示例（头文件因编辑器 v1 仅支持 .c/.cpp 扩展名，经工作区树查看）。

## 背景与决定

按 AGENTS.md 第一、二节的产品原则，方寸需要支持三类工程：单文件程序（已实现）、标准可执行项目、库项目。后两类默认使用 CMake。本文给出新建向导、模板内容、构建运行后端与验收矩阵的完整设计。引用的外部事实见文末追溯节。

**范围**：新建/打开/构建/运行上述两类 CMake 项目；单文件流程保持不变。**不含**：调试器、交互终端、多目标选择、CMakePresets、包管理.FetchContent、MSVC 专属设置（MinGW 优先）、项目内单元测试集成。

## 一、模板内容

### 标准可执行项目（以 `demo` 为例）

```
demo/
├── CMakeLists.txt
├── src/main.c          # C++ 项目为 src/main.cpp
└── .gitignore          # 内容仅 "build/"
```

C 版 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.16)
project(demo C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(demo src/main.c)
```

C++ 版差异：`project(demo CXX)`、`set(CMAKE_CXX_STANDARD 17)`、`src/main.cpp`。标准选择与单文件后端一致（c11 / c++17）。

### 库项目（以 `mylib` 为例）

```
mylib/
├── CMakeLists.txt
├── include/mylib/mylib.h      # 公开头文件（C++ 为 .hpp）
├── src/mylib.c                # 内部实现
├── examples/usage.c           # 最小使用示例（见决策点 1）
└── .gitignore
```

```cmake
cmake_minimum_required(VERSION 3.16)
project(mylib C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(mylib STATIC src/mylib.c)        # 创建时按选择写 STATIC 或 SHARED
target_include_directories(mylib PUBLIC include)

add_executable(mylib_example examples/usage.c)
target_link_libraries(mylib_example PRIVATE mylib)
```

`examples/usage.c` 是真实内容（引用公开头、链接库、main 打印结果），目的是让 AGENTS.md 库项目验收项「最小使用示例引用公开头文件及链接库」可一键验证；不是为目录好看而生的空壳。

**版本基线 3.16 的理由（官方文档核实）**：CMake 4.0 起 `cmake_minimum_required` 低于 3.5 直接报错；3.31 起低于 3.10 给弃用警告。3.16 在两者之上，且是 Ubuntu 20.04 等常见发行版的默认版本。**构建目录约定**：`<项目>/build/`，`.gitignore` 只忽略该目录（不无差别忽略）；产物在 `build/<name>[.exe]`。不生成 CMakePresets.json（v1 减少失败面，留作后续）。

## 二、新建向导

单对话框（字段少，不做多步向导）：

| 字段 | 控件 | 说明 |
| --- | --- | --- |
| 项目类型 | `cui_segmented`：标准可执行项目 / 库项目 | |
| 语言 | `cui_segmented`：C / C++ | 与类型组合成 4 种模板，全部实测 |
| 项目名称 | `cui_input`，实时校验 | 校验规则见下 |
| 位置 | `cui_input` + 「浏览…」按钮（folder dialog） | 默认上次位置 |
| 库类型 | `cui_radio_group`：静态库 / 动态库 | 仅库项目显示 |
| 预览区 | 完整目标路径 + 将创建的文件清单 | 随输入实时刷新 |

- **名称校验**：首字符字母或下划线，其余 `[A-Za-z0-9_-]`，长度 ≤ 64；拒绝 Windows 保留设备名（CON/PRN/AUX/NUL/COM1-9/LPT1-9，不区分大小写）。名称同时用作目录名、CMake `project()` 名与目标名，v1 取保守集合；非 ASCII 名称（含中文）暂不支持，输入框下方说明原因而非静默失败（见决策点 2）。
- **冲突检查**：要求父目录存在且 `<父>/<名称>` 不存在；逐文件排他创建（复用单文件后端的 `O_EXCL`/`CREATE_NEW` 思路）。创建中途失败：**保留**已写入文件并在结果里列出完整清单，IDE 不自动删除（见决策点 8）。
- **创建完成后**：打开该项目（工作区切换），`src/main.c` 或 `include/<name>/<name>.h` 与实现文件开入标签页，聚焦编辑器。
- 入口：文件菜单新增「新建项目…」；现有「新建 C / 新建 C++」（单文件）保持不变，单文件不强制走项目流程。

## 三、打开与项目检测

- 「打开文件夹」（现有功能）：根目录存在 `CMakeLists.txt` ⇒ 项目模式。
- 项目模式下的界面变化：侧边栏标题显示项目名；「执行」菜单构建项变为「构建项目」（配置+构建，2026-12-21 任务 0023 后 F9 亦为仅构建）；工具栏 F5 语义 = **保存全部活动文件 → 配置（增量）→ 构建 →（可执行项目且构建成功）运行**。
- **F5 单一语义**：工作区是项目时一律走项目流程，不按活动文件是否属于项目做混合判断（见决策点 3）。工作区非项目（普通文件夹/无）时 F5 保持单文件行为。
- 根目录无 `CMakeLists.txt` 而子目录有的（非标准布局）：v1 不识别，记为限制；打开后仍可手动编辑构建文件，但 IDE 不代跑。

## 四、构建运行后端

### 模块拆分

```
src/process.c/.h      # 从 single_file.c 提取的进程执行（spawn_capture / win_spawn
                      #   合并为 fc_process_run(argv, cwd, 输出, 超时, &exit_code)）
src/single_file.c     # 单文件逻辑改调 fc_process_run；结果码语义不变
src/project.c/.h      # fc_project_is_valid(dir)、fc_project_create(...)（模板写入）、
                      #   fc_project_build(...)、fc_project_run(...)
```

提取进程模块会动已验证代码：完成后必须跑 `tests/single_file_test.c` 回归（macOS 自动；Windows 待 0021 之后的真机轮次）。

### CMake 调用

- **工具路径**：设置对话框在 C/C++ 编译器旁边增加 **CMake 路径** 与 **生成器** 两个字段；优先级同现有编译器逻辑（设置 > 环境变量 FC_CMAKE > PATH 中的 `cmake`）。找不到 CMake ⇒ 明确报「未找到 CMake」（新增结果码文案），不回退。
- **配置**：`cmake -S <项目> -B <项目>/build`；当用户设置了编译器路径时附加 `-DCMAKE_C_COMPILER=<cc> -DCMAKE_CXX_COMPILER=<cxx>`（统一工具链体验；清空设置则完全交由 CMake 自动检测，见决策点 5）。
- **生成器**：默认 Windows `MinGW Makefiles`、macOS `Unix Makefiles`（Makefile 系几乎总可用；Ninja 未必安装）。设置留空 = 按此平台默认，可手填覆盖（见决策点 4）。
- **构建**：`cmake --build <项目>/build -j`；增量（首次自动配置）。
- **运行**：可执行项目产物 `build/<name>[.exe]`，工作目录 = 项目根，stdin 指向空设备、10 秒超时、输出捕获与展示同单文件（同一 `fc_process_run`）。库项目 F5 = 仅构建，不运行；构建输出中给出示例产物路径，示例运行留作手动（v1 限制）。多目标项目（用户自加 target）：v1 只构建全部，运行取项目同名目标（见决策点 9）。
- **编译错误定位**：v1 在「构建」输出面板原样显示 CMake/编译器输出（其中含 `文件:行:列: error:` 文本）；解析成可点击跳转记为后续任务。

## 五、验收矩阵

 按 AGENTS.md 最小验证矩阵要求，C 与 C++ 分列；全部「通过／失败／未执行」并附证据。

| 类别 | 条目 |
| --- | --- |
| 标准可执行 | 新建（向导 4 组合各一次）→ 配置 → 构建 → 运行，输出与退出码正确；源码产物不落源码目录外规则同单文件（产物在 `build/`） |
| 库 | 新建 → 配置 → 构建；示例目标链接成功并手动运行一次有输出 |
| 既有项目 | 手工构造的非 IDE 默认布局 CMake 项目（含子目录源码）能打开并构建 |
| 错误路径 | 无 CMake；无编译器；源码语法错误（输出含文件路径）；链接错误；目标目录已存在（拒绝且不覆盖）；非法项目名（实时提示）；空格路径；中文路径（目录与文件可中文，项目**名**仍限 ASCII） |
| 回归 | 单文件 C/C++ 全流程（共享进程模块被改动，必须回归） |
| 平台 | macOS 开发机自动+手动；Windows 真机按 0021 模式出清单由用户执行 |

## 六、实施阶段

1. 提取 `src/process.c` + 单文件回归
2. 模板生成 + 新建向导（含预览与冲突检查，纯创建不构建）
3. 项目检测 + 打开 + 构建（配置/构建接入输出面板）
4. 可执行运行 + F5 语义 + 状态栏
5. 设置对话框扩展（CMake 路径/生成器）+ 两平台冒烟 + 验收执行

每阶段附任务记录更新；macOS 可先行开发验证，Windows 验证并入后续真机轮次。

## 待用户确认的决策点

1. 库模板包含 `examples/usage.c`（推荐：包含，理由见上文）？还是最简仅三件套？
2. 项目名限 ASCII `[A-Za-z0-9_-]`、首字符字母/下划线（推荐：是；中文目录路径本身仍支持）？
3. 工作区是项目时 F5 一律走项目流程（推荐：是，语义最可预期）？
4. 默认生成器 Windows＝MinGW Makefiles、macOS＝Unix Makefiles，设置可覆盖（推荐：是）？
5. 用户设置了编译器路径时以 `-D` 传给 CMake（推荐：是，保证两模式工具链一致）？
6. 库项目 F5 仅构建、示例手动运行（推荐：是，v1 从简）？
7. 目标目录已存在一律拒绝，即使为空（推荐：是）？
8. 创建中途失败保留已写文件、报告清单、不自动删除（推荐：是，安全优先）？
9. 多目标项目运行同名目标，其余目标只构建（推荐：是，v1 从简）？

## 参考与追溯

- 依据：[`AGENTS.md`](../../AGENTS.md) 第一、二、三节；决策 [0001](0001-c-cui-windows.md)。未引用任何外部 IDE 源码；设计从 AGENTS.md 产品原则与 CMake 官方文档推导。
- 已核实外部事实（2026-12-21，官方文档）：`cmake_minimum_required` 低于 3.5 在 CMake 4.0+ 报错、低于 3.10 在 3.31+ 弃用警告（[官方命令文档](https://cmake.org/cmake/help/latest/command/cmake_minimum_required.html)）。
- 未核实、仅作环境提示：「新版 CMake 官方安装包不再支持 Windows 7」未在官方发布说明中找到明确表述；不影响本设计（不捆绑 CMake），Win7 用户的 CMake 版本可用性留待 Win7 验收环境实测记录。
- 任务记录：[`tasks/0022-cmake-project-mode-plan.md`](../../tasks/0022-cmake-project-mode-plan.md)。
