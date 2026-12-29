# 方寸C（Fangcun C）

方寸C 是一款开发中的本地 C/C++ IDE，以 C 语言实现、[CUI](https://github.com/yappologistic/CUI) 作为桌面界面库，面向学习、刷题（信奥/机房场景）与轻量工程开发。产品原则、平台优先级（Windows 7 优先，顺带 Win10/11，兼跨其他平台）与验证要求见 [AGENTS.md](AGENTS.md)。

**当前状态**：功能原型。核心链路（编辑 → 编译/构建 → 运行）与 Git、Agent 面板已在 macOS 上日常使用；Windows 构建为 macOS 交叉编译产物，**尚未在 Windows 7/10/11 实机验证**，不能据此宣称兼容。调试器与集成终端尚未实现。

## 当前功能

### 编辑与界面

- 多标签编辑器（文档标签条与编辑器融合），支持 C/C++ 语法高亮与 Markdown 编辑＋实时分栏预览（链接点击、任务复选框写回）；其他文本文件可打开编辑，不作为重点。
- 中文/全角字符在编辑器内按双宽对齐；行号默认显示；右键上下文菜单（撤销/重做/剪切/复制/粘贴/全选）。
- IDEA 风格欢迎页：新建/打开入口与最近项目列表，可配置启动时自动重开上次项目；保存仅支持原路径（无 Save As）。
- 界面文字缩放 70%–150%（可恢复 100%，本次启动有效）；固定布局：左侧窄栏（项目/Git/Agent 等图标）、工作区目录树（显隐、拖宽、树表＋拖拽移动文件）、右侧 Agent 面板、横跨内容区的统一底部面板（构建输出／运行输出／提交记录，显隐、标签与高度按项目记在 `<项目根>/.fangcun/workspace.json`）。
- 简体中文／English 双语界面（约 380 键全表），浅色／深色／跟随系统主题；设置以 JSON 存于 `<安装目录>/config/ui-settings.json`，旧版 txt 设置首次启动自动迁移备份。界面与编辑器默认使用随程序分发的 Sarasa Fixed SC 字体（缺字体时报错退出，不静默改用系统字体）。
- 常用快捷键（macOS 为 Command，Windows 为 Ctrl）：新建 C/C++、打开文件/文件夹、保存、关闭标签、构建并运行（F5）、显示/隐藏输出、文字缩放、Ctrl+Tab / Ctrl+PageDown/PageUp 切换标签。

### 工程模式与构建运行

- **单文件程序**：新建或打开 `.c`/`.cpp` 直接编译运行，不要求项目结构；C 用 C 编译器（C11），C++ 用 C++ 编译器（C++17），产物写入系统临时目录的 `fangcun-*`，不污染源码目录；编译失败绝不运行旧产物。
- **CMake 项目**：新建向导生成标准可执行项目与库项目（公开头文件与实现分离，含 `.gitignore`），配置、构建、运行贯通；库项目只构建不运行。
- 工具链自动侦测：扫描系统 PATH、平台常用目录与 `<IDE 目录>/compilers/`（丢入解压后的 MinGW-w64 / llvm-mingw 等即可生效，优先级高于 PATH），在选项界面可手动指定。
- 运行配置（单文件与项目均可，持久化到 ui-settings.json）：附加编译/链接参数、运行命令行参数、工作目录、环境变量注入。
- 编译与运行在后台线程执行，UI 不冻结：输出流式可见、运行中可向子进程 stdin 写入（`scanf`/`cin` 类程序可交互）、可停止、运行超时 300 秒可见化；构建输出中的 `file:line:col` 诊断行可点击跳转到对应源码位置。输出各限约 32 KiB。请只运行可信代码。

### Git 集成

- 调用系统 `git`（路径可配置，自动探测失败时回退 FC_GIT 环境变量／PATH／常用目录），不打包 Git 二进制。
- Git 仓库工作区：状态列表、暂存/取消暂存、提交、差异查看、推送/拉取、带进度与可取消的克隆（`git clone`）、提交记录标签页。

### Agent 面板（AI 对话）

- BYOK 模式：在“选项 → 模型”页自带 API key（明文存于本机 config），保存前校验可用性；支持多模型管理、流式对话、头像、图片附件与上下文窗口截断。
- 工具审批与补丁“先提议后写盘”；会话持久化与恢复。
- 双后端：macOS 默认 Adam（`third_party/adam`，MIT vendor）；自研 `src/agent.c` 保留为回退。Windows 交叉构建固定自研后端（Adam 的 curl＋mbedTLS 交叉构建门禁未过）。

## 构建与运行

macOS（Apple Command Line Tools，默认 Adam 后端）：

```sh
make
./build/fangcun
```

Windows 交叉构建（llvm-mingw，自研 Agent 后端）与便携包：

```sh
make CROSS=win          # 产物 build/win/fangcun.exe（本机工具链路径见 Makefile，需按环境调整）
make package-win        # 输出 dist/fangcun-win.zip（覆盖旧包）
```

便携包布局、UCRT 运行库依赖等说明见 [packaging/win/README.txt](packaging/win/README.txt)。Windows 原生（`OS=Windows_NT` 分支）构建路径存在但**未实测**。界面冒烟可用环境变量 `FC_SMOKE_PAGE`（见 `src/main.c`）。

## 测试

`tests/` 下有 35 个无头测试（编辑、布局、i18n、设置迁移、工具链侦测、Git 解析、进程管道、诊断解析、工作区状态、Agent 等），手动编译运行，例如：

```sh
clang -std=c99 -O2 -Wall -Wextra tests/single_file_test.c src/single_file.c src/process.c src/log.c src/toolchain.c -o build/single_file_test
```

完整链路按 AGENTS.md 的最小验证矩阵（项目类型 × C/C++ × 失败路径）验证；Windows 与 Win7 各项在实机验证前一律记“未测试”。

## 目录结构

```
src/           IDE 源码（main.c 为应用层；single_file / project / process / toolchain / git / agent / i18n / ui_settings / workspace_* 等模块）
third_party/   vendored 依赖：cui（v1.5.0 amalgamation＋本地补丁，见其 README）、adam、cjson
tests/         无头测试
tasks/         任务记录（目标、产物、验证证据；编号约定见 tasks/README.md）
docs/          验收清单与决策文档（docs/decisions/）
research/      外部调研记录
packaging/     Windows 便携包说明
assets/        字体许可说明（字体二进制在 SarasaFixedSC-TTF-1.0.44/，make 只复制 Regular 一款）
```

## 尚未实现 / 已知限制

- 调试器（GDB MI 路线已定案，见决策 0005 与任务 0079，未实施）、集成终端、“在终端窗口运行”模式。
- Windows 全链路实机验证（含 Win7 兼容性、标题栏与菜单栏合并、macOS 全局菜单）；Win11 双击闪退已定位为栈溢出并修复，待实机复测。
- 输出面板自动滚动仅在文本区持有焦点时生效（受 CUI 上游 API 限制）；项目模式的 CMake 构建步骤开始后取消在该步结束时才生效。
- 应用退出时不等待运行中的任务：Windows 由 Job Object 兜底杀子进程，POSIX 子进程可能短暂存活。
- 超大文件、无障碍支持不在当前范围。

## 发行包

- 打包输出固定仓库内 `dist/`（不进 Git）：轻量包 `make package-win [WINARCH=i686]`，完整版 `tools/package_win_full.sh`；文件名 `fangcun-win-<x64|x86>-<light|full>-<VERSION>.zip`，与决策 0005 §十三发布矩阵一一对应。
- 版本唯一真源是根目录 `VERSION` 文件；功能规划全部完成前一律为 alpha 版本（当前 `v0.1.1-alpha`）。
- `dist/` 内产物即 GitHub/Gitee/GitCode 三远端发行版上传的同一组文件，tag 与版本一致。

## 相关文档

- [AGENTS.md](AGENTS.md)：产品原则、技术约束、验证要求、提交约定。
- [docs/decisions/](docs/decisions/)：技术选型决策（C＋CUI＋Windows 优先、CMake 项目模式、Adam 迁移、main.c 重构、工具链双形态、实施路线图）。
- [tasks/](tasks/)：逐任务的目标、产物与验证证据。
- [docs/interaction-review-2026-12.md](docs/interaction-review-2026-12.md)：交互与界面全面审查报告。

## 许可与远程仓库

- 本项目以 AGPL-3.0 发布（见 [LICENSE](LICENSE)）。vendored 第三方许可随各自目录：CUI v1.5.0（含方寸本地补丁，见 `third_party/cui/`）、Adam 0.7.0 及 sqlite-vector/sqlite-memory 子模块（MIT）、cJSON（MIT）；分发的 Sarasa Fixed SC 字体为 OFL 1.1（许可证文本随包）。
- 完整第三方组件清单、完整版工具链载荷许可与 GPL/AGPL 源码获取及书面要约见 [assets/licenses/THIRD-PARTY-NOTICES.md](assets/licenses/THIRD-PARTY-NOTICES.md)。
- 代码同步托管于 GitHub（`hanqee/fangcun`）、Gitee 与 GitCode（`azureroots/fangcun`）三远程；推送须逐远端核对，任一远端成功不代表三平台同步完成。
