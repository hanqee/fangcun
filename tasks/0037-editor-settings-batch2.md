# 任务：按 OpenIDEA 操作逻辑落地第二批编辑器功能（字体、缩进、换行、括号等）

状态：已完成（遗留项见文末）

## 目标、范围与验收条件

- 目标：补齐第二批清单（#8–#17）编辑器功能，交互逻辑对齐 OpenIDEA（`references/openidea`，仅研究行为，不搬运代码），功能范围对齐小熊猫C++：
  | # | 功能 | 结论 |
  | --- | --- | --- |
  | 8 | 字体选择 | 可实现：应用层枚举本机可用等宽字体（Sarasa/Consolas/Cascadia/Menlo/Courier New），加载后替换 `CUI_FONT_MONO` 并以 Sarasa 作中文回退 |
  | 9 | 独立字号 | 可实现：新增编辑器字号设置（默认 13），传入 `cui_code_editor .size`；`text_zoom` 保留为全局界面缩放（对应 IDEA "默认字体"与"编辑器字体"分工） |
  | 10 | 自动换行 | 需扩展 CUI：编辑器当前"Lines never wrap"，为 `cui_code_editor` 增加 `.wrap` 软换行（不改文档字节） |
  | 11 | 制表符宽度 | 可实现：CUI 本有 `.tab_size`，接设置 |
  | 12 | 空格缩进 | 可实现：CUI 本有 `.use_tabs`，接设置（OpenIDEA 文案为"使用 Tab 字符"取反） |
  | 13 | 括号匹配高亮 | CUI 已实现（caret 旁括号对画边框），补验证 |
  | 14 | 括号自动补全 | 需扩展 CUI：`.auto_close` 输入成对括号/引号、闭合键跳过、退格删对、选区包裹 |
  | 15 | 当前行高亮 | CUI 已实现（聚焦时常开，OpenIDEA 亦为恒开、非开关式设置），补验证，不加开关 |
  | 16 | 标签页宽度 | 研究结论：RedPanda-CPP 无"文件标签栏宽度"设置，清单该项疑为 #11"Tab Width"误译，并入 #11，不另实现；如用户另有指向再补 |
  | 17 | 语法高亮确认 | CUI 已内置 C/C++ 关键字/类型/预处理/注释着色，补无头测试与实机确认 |
- 范围：`third_party/cui/cui.c|h`（软换行、括号自动补全）、`src/ui_settings.h/c`（设置 v9）、`src/font_support.h/c`（字体家族）、`src/main.c`（编辑器接线、设置页分区、状态栏缩进 widget、视图菜单换行开关）、相关测试与文档。
- 不包含：代码折叠、自动补全引擎（任务 0035 已判定阻塞）、缩进转换动作、按文件记忆缩进、Ctrl+滚轮缩放。
- 验收条件：
  - 设置对话框"编辑器"页按字体 / Tab 和缩进 / 输入 / 显示分组，改动即生效并持久化；
  - 字体家族、字号改变后编辑器立即按新字体渲染，中文仍有回退字形；不可用家族回退内置 Sarasa；
  - Tab 宽度和"使用 Tab 字符"影响显示对齐、Tab 键插入与缩进块；
  - 自动换行开启后长行折行显示、光标上下移动按视觉行、不产生水平滚动条，文档字节不变；关闭恢复横向滚动；
  - 括号自动补全：输入 `([{` 与引号成对插入且光标居中、越过重复闭合符、成对退格删除、选区包裹；
  - 括号匹配高亮与当前行高亮在编辑器内可观察；
  - 状态栏缩进 widget 显示 "4 空格"/"Tab (4)"，点击弹出快捷菜单（OpenIDEA 逻辑）；
  - 设置 v9 读写、v8 升级、越界拒绝有测试；CUI 软换行与成对插入有测试；`make` 全量编译与既有测试全部通过。

## 研究结论（引用）

- OpenIDEA 设置结构（子代理报告，2026-12-22，`references/openidea`，仅作研究）：
  - 设置窗口 Editor 组分 General / Code Editing / Font / Color Scheme / Code Style 等页；每页内部为若干 section。
  - Font 页：系统字体枚举 + "仅显示等宽"（默认开）、字号 6–72 默认 13。
  - Code Style：Use tab character（`insertSpaces` 取反）、Tab size 1–16 默认 4；缩进转换是独立动作，不随设置触发。
  - Soft wrap 在 General 页（默认开）＋ View 菜单切换动作；无状态栏独立按钮。
  - 括号自动闭合在 General→Smart Keys"Insert paired brackets"（默认开）＋ "Jump outside closing bracket"；当前行高亮恒开非设置。
  - 状态栏缩进 widget 显示 "4 spaces"/"Tab (4)"，点击弹菜单（2/4/8 spaces、Tab、Configure Indents… 跳设置）。
- RedPanda-CPP 研究：`references/RedPanda-CPP` 无"标签页（文件标签栏）宽度"设置；`spTabWidth`(1–16, 默认 4) 即 #11 制表符宽度。

## 实施记录

- 2026-12-22：建记录；完成代码现状调研（CUI 编辑器能力矩阵）与 OpenIDEA / RedPanda 参考研究。
- 2026-12-22：`third_party/cui/cui.h`——`cui_code_editor_opts` 新增 `bool wrap; bool auto_close;` 并更新注释。
- 2026-12-22：`third_party/cui/cui.c` 软换行——`cui__ed_wrap_line / wrap_rows / wrap_seg_at_col / wrap_base_of_seg / wrap_byte_at / voff_line / wrap_update`（视觉行折叠与缓存，按字节差异失效重建；制表符按整行停靠位计算；折点归属上一行行尾）；绘制、命中、拖选、上下键（按视觉行保持行内列）、滚动跟随、内容高度与水平滚动禁用全部接通；非换行路径语义不变。
- 2026-12-22：`cui.c` 括号自动补全——`cui__ed_auto_pair / auto_closer`；`cui__ed_type` 实现成对插入、闭合键跳过、选区包裹（包裹后保持选中原内容而非括号）、仅 `lang_kind==1` 生效；`cui__edf_backspace` 空对整体删除。
- 2026-12-22：`src/ui_settings.h/c` 设置 v9——新增 `font_family / font_size(6..72,默认13) / tab_size(1..16,默认4) / use_tabs / soft_wrap / auto_close_brackets`；编辑器行扩为 9 整数 + 家族独立行（家族含空格）；v8 文件升级取 v9 默认；读写双侧越界拒绝；新增 13 个中英文案键（字体/Tab 和缩进/输入/显示分节等）。
- 2026-12-22：`src/font_support.h/c`——`fc_mono_fonts()` 按本机字体目录探测候选等宽家族（Windows: Consolas/Cascadia Mono/Courier New + 内置 Sarasa；macOS: Menlo(ttc)/Monaco/Courier New + 内置 Sarasa）；`fc_editor_font_apply()` 加载所选家族、以 Sarasa 作中文回退并设 `CUI_FONT_MONO`；空家族恢复内置。
- 2026-12-22：`src/main.c`——`app_state.wrap_view`（-1 跟随设置）；两处 `cui_code_editor` 传入 `font_size/tab_size/use_tabs/wrap/auto_close`；三处 `apply_text_scale` 后同步 `fc_editor_font_apply`；视图菜单新增"自动换行"勾选项；状态栏缩进 widget（"N 空格"/"Tab (N)"，弹菜单：2/4/8 空格、Tab 字符切换、缩进设置…跳设置页并持久化）；设置编辑器页重建为 字体/Tab 和缩进/输入/显示 四段（字体下拉含"内置 Sarasa"、字号滑条、Tab 宽滑条、各开关），改动即 `persist_preferences` 生效。
- 2026-12-22：测试——新建 `tests/editor_wrap_test.c`（折叠/行映射纯函数 + 真实隐藏 ctx 的键入/退格/包裹交互断言）；扩充 `tests/ui_settings_test.c`（v9 往返、含空格家族名、v8 升级、越界拒绝；v4 往返用例改为从默认值构造以匹配 v9 保存侧校验）。

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.c|h` | 软换行 `.wrap`、括号自动补全 `.auto_close` | 已完成（单测通过，实机待验证） |
| `src/ui_settings.h/c` | v9 编辑器字段 | 已完成（测试通过） |
| `src/font_support.h/c` | 字体家族加载与回退 | 已完成（font_support_test 通过，家族切换实机待验证） |
| `src/main.c` | 编辑器接线、设置页、状态栏 widget、菜单开关 | 已完成（无头帧测试通过，实机待验证） |
| `tests/editor_wrap_test.c` | 软换行 + 自动补全（纯函数与交互） | 已完成（通过） |
| `tests/ui_settings_test.c` | v9 往返/升级/拒绝 | 已完成（通过） |

## 验证记录

- 2026-12-22，macOS x86_64（clang，Makefile 原参数）：
  - `make -j2` 全量编译通过（仅 CUI 原有 4 条警告，无新增）。
  - 全套 14 个测试逐个重编译并运行，全部 PASS：`cjk_editor_width_test`、`dialog_layout_test`、`editor_wrap_test`、`main_layout_test`、`menu_dialog_close_test`、`panel_close_id_test`、`git_status_parse_test`、`shortcuts_test`、`toolchain_test`、`font_support_test`（参数 1）、`project_test`、`workspace_tabs_test`、`ui_settings_test`（临时 HOME）、`single_file_test`（临时 HOME + `空 格` 目录）。
  - `editor_wrap_test` 覆盖：ASCII/制表符/全角折叠行映射、视觉行二分定位、成对插入、闭合跳过、空对退格、普通退格、选区包裹（选区保留原内容）、非大括号语言与开关关闭时不补全。
  - `main_layout_test` 新增断言：打开标签页后状态栏存在 "4 空格" 缩进 widget 节点——通过。
- 2026-12-22，macOS 实机（真窗口，软件截图核对）：
  - 启动进欢迎页，中文渲染正常；点击最近项目打开主窗口与工作区树；工具栏 "+" 新建 `main*` 标签页。
  - 编辑器键入 `int main() {` 后缓冲区为 `int main() {}`，光标位于括号内（状态栏 行:1 列:13），括号自动补全生效；语法高亮（关键字/函数名着色）与当前行可见。
  - 状态栏从左至右显示 `main* / C / 行:1 列:13 / UTF-8 / LF / 4 空格`，缩进 widget 渲染正常。
  - 未执行：字体家族切换后的实机字形渲染、自动换行开合的实机折行观察、缩进 widget 弹出菜单点击（无头断言与纯功能测试已覆盖对应逻辑）。
- Windows 路径（Consolas/Cascadia 探测、Win7 兼容）：未测试。

## 遗留问题

- #16 若确认指文件标签栏宽度，需另行设计（当前按误译并入 #11）。
- Windows/macOS 之外的字体路径、Win7 兼容性未测试。
