# 任务：固定区域 IDEA 式主界面（第一阶段）

状态：部分完成（自动化与静态渲染通过；目标 Windows 真机交互待验证）

## 目标、范围与验收条件

- 目标：在现有方寸主界面增加窄项目入口栏，梳理工作区树、编辑主区域与按需显示的构建／运行输出面板。
- 范围：CUI 主界面固定布局，保留菜单、工具栏、项目/单文件语义、标签、输出与快捷键；不做自由停靠、原生标题栏合并或无功能的右侧入口。
- 验收：项目入口可隐藏／恢复工作区树，隐藏时编辑区取得剩余宽度；树宽可调整，面板显隐不改变标签或输出状态；小窗口和字号变化不使入口或编辑器不可用；相关测试、macOS 构建和实际渲染检查有记录。

## 实施记录

- 2026-12-21：核对 `src/main.c` 两层分栏、已有工作区树／输出面板及未提交的工具链／对话框修复差异；本任务只在布局区域局部修改，保留上述差异。
- 主内容区增 48pt 项目入口栏；面板关闭时跳过左右 split，编辑工作区直接填满剩余空间；面板打开时复用原 split 和树，保留宽度比例。面板标题处提供关闭按钮，视图菜单提供显隐入口，菜单与图标提示同步中英文。分栏渲染过程以开始时显隐快照决定是否关闭布局栈，避免单帧点击关闭造成堆栈不匹配。输出面板和标签逻辑未改。
- `tests/main_layout_test.c` 复用真实 CUI 帧，注入点击入口图标并测量开合前后标签位置、默认及小窗口 150% 字号、输出显示/隐藏的面板坐标；仅将测试二进制写入 build。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 主界面固定布局、项目入口与面板显隐 | 本机构建及几何测试通过 |
| `src/ui_settings.h`、`src/ui_settings.c` | 项目面板显隐的中英文文案 | 本机构建通过 |
| `tests/main_layout_test.c` | 入口点击、布局宽度、小窗口／字号和输出回归 | 通过 |
| `README.md` | 主界面操作说明 | 已读回 |
| `tasks/0026-fixed-ide-layout.md` | 任务及验证记录 | 已读回 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 入口点击、空间扩展、底部输出和极端字号 | macOS，`tests/main_layout_test.c` 真实 CUI 帧 + 输入注入，1200×780、678×540、932×581，100%／150% | 通过 | `build/main_layout_test` 输出 PASS；显隐后编辑标签横坐标变化 >150pt，关闭不清空当前标签／输出 |
| 原有标签及项目动作 | macOS，`tests/workspace_tabs_test.c`，全新临时测试目录 | 通过 | `build/workspace_tabs-qa` 输出 PASS（含 F5/F9、未保存关闭、项目新建） |
| 中英文文案与设置格式 | macOS，`tests/ui_settings_test.c` | 通过 | `build/ui_settings-stage1` 输出 PASS，文案表枚举完整、旧格式升级用例通过 |
| 对话框与菜单回归 | macOS，`tests/dialog_layout_test.c`、`tests/menu_dialog_close_test.c` | 通过 | `build/dialog_layout-stage1` 48 组合 PASS；`build/menu_dialog_stage1` PASS；CUI 上游既有 3 条编译 warning |
| 双平台构建 | macOS clang / llvm-mingw `make -j4`、`make CROSS=win -j4` | 通过（编译链接） | `build/fangcun`、`build/win/fangcun.exe` 已生成；Windows 未运行 |
| 主窗口初始静态渲染 | macOS，`CUI_SCREENSHOT`，3 帧 | 通过（静态截图） | 会话 scratch 的 `fangcun-stage1-final.png` 已生成并检查；不能代替鼠标人工验收 |
| Windows 真机与 DPI | Windows 7/10/11 | 未执行 | 当前 macOS 环境无目标系统真机交互结果 |

## 提交记录

- 2026-12-21：`f672dff` `feat(ide): 增加固定项目入口与可收起面板`——仅提交 `src/main.c` 的本任务布局差异、`src/ui_settings.h/c` 文案及 `tests/main_layout_test.c`；`src/main.c` 其余对话框布局差异未暂存，保留在工作区。
- 本记录与 `README.md` 使用说明另作文档提交；不包含 `tasks/0024-new-page-options.md`、`tests/dialog_layout_test.c`、`third_party/cui/cui.c` 及字体文件的既有未提交内容。未推送。

## 遗留问题与下一步

- Windows 真机／DPI、不同系统主题下的真实鼠标调整宽度及面板关闭按钮需现场验收；不把交叉编译和 CUI 静态截图当真机结果。
- 布局显隐与宽度仅在本次启动有效；自由拖拽停靠、原生标题栏合并和右侧工具窗口均不在第一阶段。
- 首次用旧 `/tmp/fc-regress` 目录执行标签回归时，因之前同名项目存在导致“新建成功”断言失败；换全新临时目录后通过，不将路径冲突误判为本次布局回归。

## 外部参考

- IDEA 截图仅作信息架构参考；不复制品牌、图标、主题或源码。

## 第二阶段：IDEA 式三栏 + 底部工具窗口（2026-12-21 续写）

- 目标：按用户确认的 IDEA 布局改造主界面——左侧项目面板、中间编辑区、右侧工具面板（Git 更改），底部状态栏上方为全宽工具窗口（Git 提交记录）；三块面板相互独立、可分别开关。
- 关键变更（`src/main.c`）：
  - `app_state` 新增 `right_ratio`、`bottom_ratio` 两个会话级分栏比例；`main()` 初始化为 0.26 / 0.32。
  - 内容列改为「纵向 split（content-v）包住工作区行 + 底方面板」；工作区行内为「左侧 main split（项目面板｜编辑区）＋ 右侧 right split（Git 更改）」，每个 split 均补齐 `cui_split_begin / next / end`，不再依赖未闭合的布局栈。
  - Git 三个工具窗口解耦：`toggle_git_panel` / `toggle_git_log` 不再强制联动左侧项目面板；更改面板从左侧栏移入右栏，log 面板高度改为随底部分栏比例填充。
  - 布局构建前统一快照 `show_project_panel / show_right_panel / show_bottom_panel`，避免单帧点击造成布局栈与实际状态不一致。
- 实施中修掉的两个真实缺陷：右侧 split 曾误放在工作区行外（成为内容列兄弟节点）；`content-v` 漏写 `.vertical = true` 导致纵向分栏实际在切宽度。
- 验证（macOS，无头几何断言 + 既有测试回归）：
  - 临时几何程序（复用真实 CUI 帧与 `draw_frame`）：默认「左栏 x=48 w=253｜编辑区 x=302 w=898」；隐藏左栏后编辑区 x=48 w=1152；右栏 x=679 w=220 位于编辑区右侧；底方面板 y=225 h=555 位于工作区之下且未超出视口——PASS。
  - `tests/main_layout_test.c`、`dialog_layout_test.c`、`menu_dialog_close_test.c`、`workspace_tabs_test.c` 全部 PASS。
  - `make` 编译链接通过（仅两处既有 `-Wmissing-braces` 警告，位于 Git 面板代码，非本次引入）；`CUI_SCREENSHOT` 默认布局截图已生成（`/tmp/fc_idea_layout.png`）。
- 未验证：目标 Windows 真机交互；右侧面板与底方面板的真实鼠标拖拽调整比例；Git 面板内容在右栏的实际渲染（几何断言仅覆盖容器，内容沿用 0029 已实现绘制代码）。
- 本阶段与 0029（Git 集成）在 `src/main.c` 的未提交差异相互交织，提交时需按 AGENTS.md 第五节逐项核对归属，不得一次性捎带。

## 第三阶段：IDEA 式欢迎页 + 最近项目持久化（2026-12-21 续写）

- 目标：启动时显示 IDEA/OpenIDEA 风格欢迎页（品牌列 + 内容区），最近打开的文件夹持久化到设置文件，最多 8 条、去重、最新在前，重启后仍在。
- 关键变更：
  - `src/ui_settings.h/c`：设置文件升级到 `fangcun-ui-v7`——v6 起 cmake 之后为 git 路径行、v5 起工具链目录行，v7 追加最近文件夹行；`ui_load_settings` 按 v4/v5/v6/v7 分别解析（v4 无 git/目录行，v5 无 git 行，v6 无最近行，向后升级空字段）；新增 `ui_note_recent_folder()`（去重置顶、满员淘汰最旧、最新在最前）。
  - `src/main.c`：`app_state` 新增 `welcome_page`、`welcome_query`；`draw_welcome_page()` 品牌列（210px 通栏）+ 内容区（空态：标题/说明/三个大按钮；列表态：搜索框 + 新建/打开按钮 + 每行「名称 + 移除 + 全宽打开」）；搜索按路径与目录名过滤；`open_folder/open_workspace/open_path` 成功时记最近文件夹并持久化；视图菜单新增「欢迎页」开关；`main()` 首启进入欢迎页。
  - 外部参考：OpenIDEA（l0ng-ai/openidea）的 `WelcomeView.tsx` / `ProjectsPage.tsx` 仅作信息架构与交互参考（搜索、最近列表、空态引导），未复制任何源码、样式或品牌素材。
- 实施中修掉的真实缺陷：`ui_note_recent_folder` 初版三处顺序约定不一致（去重置顶但新增追加末尾、淘汰丢错项），统一为「最新在索引 0」；`ui_load_settings` 一度丢失 v4 分支与 v5 目录行读取，回归修复。
- 验证（macOS，无头几何断言 + 单测）：
  - `tests/ui_settings_test.c` 扩充 v7 往返（git 路径 + 最近文件夹）、v6 升级（git 行、目录行、最近为空）、满员淘汰与去重置顶——PASS。
  - 临时几何程序：空态品牌列 210px 通栏、内容区占满剩余宽度；列表态搜索行、每文件夹一行、搜索过滤生效（`alpha` → 1 行）；退出欢迎页恢复编辑区布局——PASS。
  - `main_layout`、`dialog_layout`、`menu_dialog_close`、`workspace_tabs` 回归全部 PASS（欢迎页改动后重跑）。
- 未验证：Windows 真机；欢迎页按钮在真实 CUI 事件循环中的点击路径（几何断言覆盖绘制，未模拟点击）；最近文件夹在真实重启后的端到端读取（单测覆盖文件格式，主程序集成路径未在真机重启验证）。
