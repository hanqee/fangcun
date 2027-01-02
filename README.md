# 方寸C（Fangcun C）

方寸C 是一款开发中的本地 C/C++ IDE，以 C 语言实现、[CUI](https://github.com/yappologistic/CUI) 作为桌面界面库，面向学习、刷题（信奥/机房场景）与轻量工程开发。产品原则、平台优先级（Windows 7 优先，顺带 Win10/11，兼跨其他平台）与验证要求见 [AGENTS.md](AGENTS.md)。

**当前状态**：`v0.1.1-alpha`。核心链路（编辑 → 编译/构建 → 运行）与 Git、Agent 面板已在 macOS 上日常使用；调试器（GDB/MI）的 IDE 侧四层（解析/会话/渲染/UI）已全部实现并由无头测试覆盖，但**尚未接入真实 gdb 联调**（macOS 无 gdb），自编零 Python gdb 已双架构构建、尚未并入发行载荷。集成终端 v1（libvterm 仿真＋真 PTY）已在 macOS 实现并通过无头测试，Windows 为管道行模式、运行时未测（见决策 0008）。跨平台自绘标题栏已落地（Windows 自绘标题条与 macOS 自绘顶栏，决策 0010），Linux 阶段暂缓。Windows 构建为 macOS 交叉编译产物（msvcrt 直链，导入表零 UCRT 依赖），**尚未在 Windows 7/10/11 实机验证**，不能据此宣称兼容。

## 当前功能

### 欢迎页与启动

- IDEA 风格欢迎页 1:1 复刻（1100×720 独立窗口，仅借鉴布局与交互模式）：左侧导航（项目／自定义／插件／学习）；项目页含新建项目、打开、克隆仓库三张卡片与最近项目列表（搜索、从列表移除）；「自定义」内嵌快速设置页（主题、语言、IDE 字号等选择即生效）；插件／学习为「即将推出」占位。
- 两阶段窗口生命周期（仿 IDEA）：启动先停在欢迎窗，新建／打开／克隆或最近项目真正确定工作区后才创建主窗；「关闭文件夹」销毁主窗回到欢迎窗。可配置启动时自动重开上次项目。
- 新建页：C/C++ 单文件（未命名标签，保存时再选位置，按语言给出默认名与过滤器）、CMake 标准可执行项目与库项目（静态/共享，公开头文件与实现分离，含模板预览与 `.gitignore`）。

### 界面与编辑

- 简体中文／English 双语界面（496 键全表，键只追加）；浅色／深色／跟随系统主题；选项窗深色配色已统一。
- 跨平台自绘标题栏（决策 0010）：Windows 自绘标题条——左端为 IDEA 式品牌区（LOGO 占位＋品牌文字「方寸C/C++／Fangcun C/C++」＋≡ 折叠菜单），其后仅在有工作区时以灰色小字显示工作区目录名，右端为六图标组与 — □ ✕ 窗口控制钮；macOS 自绘单行顶栏（fullSizeContentView），菜单桥接系统菜单栏（IDEA 式，窗口内菜单行隐藏）；Linux 阶段暂缓（本机无 SDL2 头，Makefile 不支持 Linux 构建）。
- 设置以 JSON 存于 `<安装目录>/config/ui-settings.json`（旧版 txt 设置首次启动自动迁移备份）；界面与编辑器默认使用随程序分发的 Sarasa Fixed SC 字体（缺字体时报错退出，不静默改用系统字体）。
- IDEA 风格选项窗：左侧页面树＋页面搜索＋前进/后退与面包屑导航；页面含外观／编辑器／工具链／运行／Git／模型／高级，草稿模型（确定应用／取消放弃）。
- 固定布局：左侧窄栏（项目/Git/Agent 图标）、工作区目录树（显隐、拖宽、排序与构建产物过滤、拖拽移动文件、右键菜单）、右侧 Agent 面板、统一底部面板（构建／运行／调试／提交记录四标签，显隐与状态按项目记在 `<项目根>/.fangcun/workspace.json`）。
- 菜单栏（文件／编辑／视图／执行／Git／工具／帮助）支持 Alt/F10 键盘导航与助记符；macOS 主窗菜单桥接为系统菜单栏（IDEA 式，窗口内菜单行隐藏，0129）；文件菜单「最近打开」子菜单支持鼠标悬停与键盘双通道展开（CUI 本地补丁）。
- 多标签编辑器（文档标签条与编辑器融合）：C/C++ 语法高亮、Markdown 编辑＋实时分栏预览（链接点击、任务复选框写回）；其他文本文件可打开编辑，不作为重点。中文/全角字符双宽对齐；行号常显；行号槽显示诊断圆点，点击可切换断点红点；右键上下文菜单（撤销/重做/剪切/复制/粘贴/全选）；粘贴保持缩进。
- 保存：有路径标签原路径保存，无路径标签按语言弹保存对话框；磁盘内容在载入后被外部程序或 Agent 改动时弹窗交用户裁决。
- 界面文字缩放 10–24pt（快捷键可复位，持久化保存）。
- 常用快捷键（macOS 为 Command，Windows 为 Ctrl）：新建 C/C++、打开文件/文件夹、保存、关闭标签；F9 仅编译、F5 构建并运行；显示/隐藏输出面板；文字缩放；Ctrl+Tab / Ctrl+Shift+Tab / Ctrl+PageDown/PageUp 切换标签；F8 继续调试 / F10 步过 / F11 步入 / Shift+F5 停止调试。
- 输出面板自动滚动可开关，流式输出期间贴尾，不再受焦点位置限制（CUI 本地补丁 `cui_textarea_scroll`）。

### 工程模式与构建运行

- **单文件程序**：新建或打开 `.c/.cpp`（含大写扩展名变体）直接编译运行，不要求项目结构；C 用 C 编译器（C11），C++ 用 C++ 编译器（C++17），产物写入系统临时目录的 `fangcun-*`，不污染源码目录；编译失败绝不运行旧产物；运行结束自动清理临时目录（F9 仅编译保留产物）。
- **CMake 项目**：新建向导生成标准可执行项目与库项目，配置、构建、运行贯通；库项目只构建不运行；支持多配置生成器的产物目录。
- **构建档**：全局「默认／调试（-g）」两档（选项窗运行页）。调试档 `-g` 硬保证、用户未显式给 `-O*` 时追加 `-O0`；项目模式每次 configure 显式下发 `CMAKE_BUILD_TYPE`（默认档传空值清缓存残留）；产物路径不变。
- **运行配置**（单文件与项目均可，持久化到 ui-settings.json）：附加编译/链接参数、运行命令行参数、工作目录、环境变量注入；带引号参数等非法输入显式拒绝并提示，不静默跳过。
- 编译与运行在后台线程执行，UI 不冻结：输出流式可见、运行中可向子进程 stdin 写入（`scanf`/`cin` 类程序可交互）、可停止（项目构建取消即时终止当前 cmake 步骤）、运行超时 300 秒可见化；构建输出中的 `file:line:col` 诊断行可点击跳转。输出各限约 32 KiB。请只运行可信代码。
- 工具链自动侦测：内置目录 `<IDE 目录>/compilers/`（优先）→ 系统 PATH → 平台常用目录，选项页可手动指定。完整版内置套件在选项页以卡片展示就绪状态与捆绑载荷清单（只读探测）。
- 关闭或切换工作区时，在途构建/运行/调试作业自动置停。

### 调试（GDB/MI，零 Python 路线）

- 四层链路已实现（决策 0005 §十）：MI2 文本解析层（`mi_parse`）→ gdb 会话状态机（`debugger`，断点表/停止原因/帧列表/varobj）→ STL 渲染层（`stl_render`）→ 调试 UI（`debug_ui`，常驻 worker 线程泵送＋快照发布，UI 线程不触碰会话）。
- 断点：未启动会话即可点行号槽预置，会话就绪自动下推、双表合并去重；继续／步过／步入／停止；调用栈点击切帧；断点打到无调试信息的产物时状态行持续提示（红点保留用户意图，不静默失效）。
- 变量树：`vector`/`string`、`map`/`set`（红黑树中序）、`unordered` 家族（哈希桶链）、`deque`（分段映射）等 libstdc++ 常用容器友好展开，未识别类型回落原始成员视图；容器布局按公开结构语义独立推导，未复制 gdb printer 代码。
- 调试档联动：启动调试按产物「血统」三态处理——调试档产物直接起会话；默认档/未知血统弹三选确认（重新构建并调试／仍用当前产物／取消）；单文件无产物免确认直达调试构建并自动起会话。
- **验证边界**：以上为假 gdb（罐头 MI 文本）驱动的无头测试覆盖；真实 gdb 会话未联调（macOS 无 gdb）。完整版载荷暂不含 gdb——自编 `--without-python` gdb 15.2 已双架构交叉构建并通过「导入表/strings 无 libpython」双哨兵，待并入发行载荷并实机验证。

### 集成终端 v1

- 底部面板集成终端：libvterm 仿真内核＋真 PTY（macOS/Linux），输入输出全双工；Windows 为匿名管道行模式（见下方限制）。
- 多终端标签（`session.tabs`）与清除屏幕按钮；输出历史为环形缓冲，清屏时重置。

### Git 集成

- 调用系统 `git`（路径可配置，探测失败时回退 FC_GIT 环境变量／PATH／常用目录），不打包 Git 二进制。
- Git 仓库工作区：状态列表、暂存/取消暂存、差异查看、提交记录标签页。
- 提交／推送／拉取为后台作业（0113）：进度窗、可取消、失败保留窗口并展示完整输出（git 真实错误可见）；成功自动刷新状态与差异。克隆（`git clone`）带进度与取消（既有）。
- 打开仓库时可选择把 `.fangcun/` 写入 `.gitignore`；递归删除不跟随符号链接。

### Agent 面板（AI 对话）

- BYOK 模式：在「选项 → 模型」页自带 API key，保存前校验可用性；支持多模型管理、流式对话、头像、图片附件与上下文窗口截断；无 key 的模型降级占位；会话持久化与恢复。
- apiKey 落盘安全（0118）：Windows 经 DPAPI（CurrentUser）加密存储，POSIX 明文＋0600 权限收紧；旧明文首启自动迁移（Windows），解密失败（换用户/换机器）置空留痕、不废整份设置文件。
- 工具审批与补丁「先提议后写盘」；补丁应用原子化，失败如实回报。
- 双后端：macOS 默认 Adam（`third_party/adam`，MIT vendor）；自研 `src/agent.c` 保留为回退。Windows 交叉构建固定自研后端（Adam 的 curl＋mbedTLS 交叉构建门禁未过）。

## 构建与运行

macOS（Apple Command Line Tools，默认 Adam 后端）：

```sh
make
./build/fangcun
```

Windows 交叉构建（llvm-mingw，自研 Agent 后端；llvm-mingw 路径见 Makefile，需按环境调整）与打包：

```sh
make CROSS=win               # x64，产物 build/win/fangcun.exe
make CROSS=win WINARCH=i686  # x86，产物 build/win-i686/fangcun.exe
make package-win             # 轻量包 dist/fangcun-win-<arch>-light-<VERSION>.zip
tools/package_win_full.sh    # 完整版双包（载荷目录默认 ~/fangcun-payload/out）
```

交叉产物按 msvcrt 直链配方构建（导入表级验证：仅依赖 Win7 自带系统 DLL、零 `api-ms-win-crt`），运行行为未实测。便携包布局见 [packaging/win/README.txt](packaging/win/README.txt)（完整版见同目录 README-full.txt）。Windows 原生（`OS=Windows_NT` 分支）构建路径存在但**未实测**。界面冒烟可用环境变量 `FC_SMOKE_PAGE`／`FC_SMOKE_WORKSPACE`（见 `src/main.c`）。

## 测试

`tests/` 下 56 个无头测试（编辑、布局、i18n、设置迁移、工具链侦测、Git 解析与作业、进程管道、诊断解析、工作区状态、MI 解析／调试会话／调试 UI／STL 渲染、载荷校验、Agent、终端等），手动编译运行，各测试按自身依赖链接所需模块（如 single_file_test 需另链 toolchain／toolkit／i18n 与 `-liconv`），例如：

```sh
clang -std=c99 -O2 -Wall -Wextra tests/mi_parse_test.c src/mi_parse.c -o build/mi_parse_test
```

日常开发另有本地回归脚本驱动 38 项全量套件（`.temp/run_tests2.sh`，不入库）。完整链路按 AGENTS.md 的最小验证矩阵（项目类型 × C/C++ × 失败路径）验证；Windows 与 Win7 各项在实机验证前一律记“未测试”。

## 目录结构

```
src/           IDE 源码（main.c 为应用层；single_file / project / process / toolchain / toolkit、
               mi_parse / debugger / stl_render / debug_ui、git、agent / agent_adam、i18n*、
               ui_settings、edition / sha256、workspace_*、shortcuts、log、terminal、
               fc_chrome（跨平台标题栏，含 win32／macOS 实现）等模块）
third_party/   vendored 依赖：cui（v1.5.0 amalgamation＋本地补丁台账见其 README）、adam、cjson、
               libvterm（v0.3.3，MIT，终端仿真）
tests/         无头测试
tasks/         任务记录（目标、产物、验证证据；编号约定见 tasks/README.md）
docs/          验收清单与决策文档（docs/decisions/ 0001–0010）
research/      外部调研记录
packaging/     Windows 便携包说明
tools/         打包与工具链脚本（package_win_full.sh、fetch-bundle.sh、build_gdb.sh、toolchains.lock.json）
assets/        字体与第三方许可说明（字体二进制在 SarasaFixedSC-TTF-1.0.44/，make 只复制 Regular 一款）
```

## 尚未实现 / 已知限制

- 调试：真实 gdb 会话未联调；自编零 Python gdb 15.2 已完成双架构构建，但尚未并入发行载荷——当前完整版 `edition.json` 如实标注 gdb 缺位，调试入口会提示需配置 gdb。
- 集成终端 v1（Windows 限制）：Windows 为匿名管道行模式，**不保证 vim/top 等全屏 TUI**，运行时行为待实机验证（隐藏控制台/ConPTY 升级路线见决策 0008）。「在终端窗口运行」模式未实现。
- Windows 全链路实机验证（Win7 兼容、msvcrt 产物启动、自绘标题条实机观感；载荷启动校验、Git 异步作业、子菜单键盘导航、DPAPI、Win7 调试等统一挂 VM 批次）。Win11 双击闪退已定位为栈溢出并修复、Windows 项目运行的双管道竞态已修复，均待实机复测。macOS 系统菜单栏已实现，语言切换与函数键的遗留实测项见任务 0129。
- 已保存文件无「另存为」（仅原路径保存；无路径标签首次保存时弹对话框选位置）。
- 应用退出时不等待运行中的任务：Windows 由 Job Object 兜底杀子进程，POSIX 子进程可能短暂存活。
- Git 推送/拉取超时 30 秒（异步化后已具取消兜底，放宽属后续项）。
- 超大文件、无障碍支持不在当前范围。

## 发行包

- 打包输出固定仓库内 `dist/`（不进 Git）：轻量包 `make package-win [WINARCH=i686]`，完整版 `tools/package_win_full.sh`；文件名 `fangcun-win-<x64|x86>-<light|full>-<VERSION>.zip`，与决策 0005 §十三发布矩阵一一对应。
- 完整版双包各约 160 MiB（解压约 550 MB）：`fangcun.exe`＋Sarasa 字体＋`compilers/` 内置工具链套件（gcc 14.2 / g++ / cmake / ninja / mingw32-make，msvcrt 基底）＋`edition.json`＋`payload.sha256` 载荷清单（8 千余文件逐文件哈希；启动期后台核对，失败一次性提示且不静默回退系统同名工具，0112）。轻量包不含工具链。
- 版本唯一真源是根目录 `VERSION` 文件；功能规划全部完成前一律为 alpha 版本（当前 `v0.1.1-alpha`）。
- `dist/` 内产物即 GitHub/Gitee/GitCode 三远端发行版上传的同一组文件，tag 与版本一致。

## 相关文档

- [AGENTS.md](AGENTS.md)：产品原则、技术约束、验证要求、提交约定。
- [docs/decisions/](docs/decisions/)：技术选型决策（C＋CUI＋Windows 优先、CMake 项目模式、i18n 资源束、main.c 重构、Adam 迁移、工具链双形态与发行、实施路线图、IDEA 风格设置窗、集成终端、统一窗口外壳与跨平台自绘标题栏）。
- [tasks/](tasks/)：逐任务的目标、产物与验证证据。
- [docs/releases/v0.1.1-alpha.md](docs/releases/v0.1.1-alpha.md)：当前版本的发行说明。
- [docs/interaction-review-2026-12.md](docs/interaction-review-2026-12.md)：交互与界面全面审查报告。

## 许可与远程仓库

- 本项目以 AGPL-3.0 发布（见 [LICENSE](LICENSE)）。vendored 第三方许可随各自目录：CUI v1.5.0（含方寸本地补丁，台账见 `third_party/cui/README.md`）、Adam 0.7.0 及 sqlite-vector/sqlite-memory 子模块（MIT）、cJSON（MIT）、libvterm v0.3.3（MIT）；分发的 Sarasa Fixed SC 字体为 OFL 1.1（许可证文本随包）。
- 完整第三方组件清单、完整版工具链载荷许可与 GPL/AGPL 源码获取及书面要约见 [assets/licenses/THIRD-PARTY-NOTICES.md](assets/licenses/THIRD-PARTY-NOTICES.md)。
- 代码同步托管于 GitHub（`hanqee/fangcun`）、Gitee 与 GitCode（`azureroots/fangcun`）三远程；推送须逐远端核对，任一远端成功不代表三平台同步完成。
