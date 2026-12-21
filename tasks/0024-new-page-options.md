# 任务：新建页（文件+项目合并）与选项双栏重构

状态：已完成（Windows 真机清单待用户执行）

## 目标、范围与验收条件

- 目标 1：新建 C/C++ 文件与新建项目合并为一个「新建页」——左清单（分组：文件 C/C++、项目 可执行/库）+ 右详情；五个条目均带一句简介；右栏项目类保留名称/位置/语言/静态动态/预览，文件类展示模板代码预览。**全合并**：菜单只留「新建…」，Ctrl/Cmd+N 打开页面预选 C 文件，Ctrl/Cmd+Shift+N 预选 C++ 文件（用户 2026-12-21 确认）。
- 目标 2：选项对话框改左分类右详情——「外观」（语言/主题/默认文字大小）与「工具链」（套件/CMake/生成器，平移现有内容）；不造空分类。
- 目标 3：默认文字大小持久化：设置文件升 v4（在数值行追加 zoom），v3 文件自动升级为默认值；修改即时生效并持久化；菜单缩放仍为会话级不落盘。
- 参考方向（用户确认）：界面交互参考 IDEA（JetBrains，专有，仅交互概念）；功能场景参考小熊猫 C++（GPL-3，仅行为）；内部实现参考 CodeLite（另立调研任务，不在本轮）。
- 验收：新建页 4 条目全部可创建（文件→未命名标签页；项目→完整流程）且带简介；快捷键行为正确；选项双栏可切换、外观即时生效；v4 持久化往返 + v3 升级 + 非法值拒绝；全量回归通过；双平台零告警；截图冒烟。

## 实施记录

- 2026-12-21：方案经用户确认（全合并 / 顺手加默认字号 / 先提交再重构——已按模块完成 7 组本地提交，见 0022/0023 记录）。
- 2026-12-21：`src/ui_settings.h/c`——枚举重排（删 UI_NEW_PROJECT/UI_PROJECT_TYPE/UI_PROJECT_APP_LABEL/UI_PROJECT_LIB_LABEL，增 UI_NEW、UI_NEW_PAGE_TITLE、UI_SECTION_PROJECT、UI_C_FILE_DESC、UI_CPP_FILE_DESC、UI_TEMPLATE_PREVIEW、UI_APPEARANCE、UI_TOOLCHAIN_PAGE、UI_DEFAULT_TEXT_SIZE 共 10 词条，中英对照）；设置文件 v4（数值行 `language theme zoom`），v3/v2 读取保留并升级（zoom=0）；保存与加载均校验 zoom ∈ -3..5。
- 2026-12-21：`src/single_file.h/c`——抽出 `fc_template_text(language)` 供新建页模板预览复用，`fc_new` 改用它。
- 2026-12-21：`src/main.c`——
  - 新建页：`new_page_open`/`new_kind`(0=C 文件,1=C++ 文件,2=可执行,3=库)替代 `wizard_open`/`wizard_type`；`open_new_page(a, kind)` 重置表单（位置默认当前工作区）；左栏 `cui_nav_section`(文件/项目) + `cui_nav_item`（FILE/CODE/ROCKET/LAYERS 图标）；右栏公用带图标题+简介，文件类渲染 `cui_code(fc_template_text(...))` 模板预览，项目类保留名称校验（含重名即时提示）、位置+浏览、静态/动态卡片（仅库）、文件清单预览；页脚取消/创建，`can_create` 门控（文件类恒可创建）。`create_from_page` 文件类直接开未命名标签页，项目类走决策 0002 流程。
  - 菜单/工具栏：文件菜单单项「新建…」（`hint_new` 快捷键提示），工具栏单一 PLUS 按钮；菜单不再有独立「新建项目」。
  - 选项双栏：左栏 `cui_nav_item` 外观(PALETTE)/工具链(TERMINAL) 切换 `options_page`；外观页=语言/主题分段 + `cui_step_slider` 默认文字大小（-3..5，标签 70%–150%，改动即时 `set_text_zoom` + 持久化）；工具链页平移原套件/重新检测/手动输入/CMake/生成器；宽 680。
  - 启动：`state.text_zoom_step = state.preferences.text_zoom` 在首次 `apply_text_scale` 前生效。
  - 测试钩子：`FC_SMOKE_PAGE=n<kind>|o<page>` 环境变量供截图冒烟强制打开页面（仅启动时读一次，正常运行无影响）。
- 2026-12-21：`tests/workspace_tabs_test.c`——入口断言改 `open_new_page`/`new_kind`/`create_from_page`/`new_page_open`；渲染冒烟扩到 6 轮（4 种新建条目 × 2 选项页 × close-all），窗口加 `.continuous/.no_vsync`（此前 `cui_app_frame` 在无事件的隐藏窗口会阻塞在 `_nextEventMatchingEventMask`，与 CUI 截图模式同机制解决）。
- 2026-12-21：`tests/ui_settings_test.c`——v4 往返（zoom=-2 + 带空格四字段）、v3 升级断言 zoom=0、v4 正常 zoom、越界(6/-4)/缺省(单数值行)/坏字符拒绝、保存侧越界拒绝、默认值断言含 zoom=0。

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h` / `src/ui_settings.c` | 10 新词条 + v4 设置格式（zoom 持久化，v3/v2 升级） | 完成，测试通过 |
| `src/single_file.h` / `src/single_file.c` | `fc_template_text` 抽取 | 完成，测试通过 |
| `src/main.c` | 新建页（左清单右详情）、选项双栏、启动 zoom、菜单/快捷键重组、FC_SMOKE_PAGE 钩子 | 完成，渲染冒烟 + 逻辑测试通过 |
| `tests/workspace_tabs_test.c` | 新建页端到端 + 6 轮渲染冒烟（含修隐藏窗口阻塞） | 通过 |
| `tests/ui_settings_test.c` | v4/v3 zoom 用例 | 通过 |

## 验证与遗留

验证环境：macOS（Intel x86_64，Apple clang 17，cmake 可用）。

- `make` 与 `make CROSS=win`（llvm-mingw）：零告警零错误。
- 8/8 测试通过（重置 `/tmp/fc-regress` 后逐个编译运行）：single_file、project、ui_settings（新 v4 用例）、shortcuts、toolchain、font_support、cjk_editor_width、workspace_tabs（新建页端到端 + 6 轮渲染，含项目创建/冲突/F5/F9/库项目）。
- 截图冒烟：`FC_SMOKE_PAGE=n0|n2|o0|o1` + `CUI_SCREENSHOT` 四帧 2400×1560 全部正常退出；像素统计确认对话框区域渲染、页面对比差异符合预期（n0 vs n2 = 0.152，o0 vs o1 = 0.052）。**当前模型无法直接目检截图**，视觉核对留待用户。
- 未验证：Windows 真机（清单 E 节 + 新建页/选项双栏的 D 段复验，待用户）；选项双栏与新建页的鼠标交互仅自动渲染冒烟 + 逻辑测试，未经人工点击。
- 已知取舍：快捷键仍为会话级（不落盘），默认字号才是持久项——与用户确认一致。

## 用户实测修正（2026-12-21 第二轮）

用户在本机实测后反馈两处问题，已修复：

1. **新建页左列表垂直居中**：`cui_row` 默认在交叉轴居中子项（cui.h:670），右栏更高时左清单被压到中部。新建页与选项页两处 body 行均加 `.align = CUI_ALIGN_START` 顶对齐。
2. **库项目页格式乱**：语言行内联长提示（CMake 基线说明）移到右栏底部作脚注；名称输入框的常驻 hint 改为仅无错误时显示（出错时只留红色错误行，不再两行重复）；静态/动态卡片加「库类型」小节标题（新增 UI_LIB_KIND_LABEL 词条）并用 `.align = CUI_ALIGN_STRETCH` 等高。
- 验证：`make`/`make CROSS=win` 零告警；workspace_tabs / ui_settings 两测试回归通过；截图对比修复前后导航块垂直位置（app 项目页 y 300→270、库项目页导航贴对话框顶 33pt）确认顶对齐生效；Windows zip 重打包（exe `9e7a25a1…3001`）。

## 提交记录

- 2026-12-21 按模块分组提交本地（未推送）：`887bac9` refactor(single_file) 模板抽取；`2b978ea` feat(ui_settings) v4 格式与词条；`0227720` feat(ide) 新建页与选项双栏；`00d00c4` docs(tasks) 本记录。
- 工作区遗留：9 个 Sarasa 字重 TTF（`SarasaFixedSC-TTF-1.0.44/`）仍未跟踪，归属待用户确认（此前多轮均如此）。

## 用户实测修正（2026-12-21 第三轮）

用户实测反馈四个问题，全部修复。本轮核心方向修正（用户口头要求）：工具链检测不针对本机路径硬编码，而要做成「在任何目标机器都能扫出工具链」的通用机制。

1. **菜单点开后不收起（问题 1）**：两层修复。
   - 根因一（快捷键路径）：快捷键打开对话框时 CUI 不会关闭已展开的菜单（上游只在菜单项点击时关闭）。`third_party/cui/cui.c` `cui__modal_begin` 打开转换处插入本地修复：对话框接管时调 `cui__close_all_popups`（已标注 Fangcun local fix）。
   - 根因二（所有对话框）：main.c 里三个确认框与两个大对话框原先包在 `if (open)` 里；关闭期间 `cui__modal_begin` 不被执行，`was_open` 滞留 true，重开时不触发「打开转换」→ 修复一失效。五个对话框全部改为无条件构建（CUI 本就靠 open 指针管理开合与退出动画），`if` 只保留在内部逻辑。
   - 新测试 `tests/menu_dialog_close_test.c`（CUI_NO_APP 无头 + 真实鼠标注入 + 快捷键注入）：真实点击路径与快捷键路径都断言弹出层归零。测试自身的 build_frame 也必须无条件构建对话框，否则同一反模式会让用例永败。
2. **检测不到解包工具链（问题 2）**：通用交叉编译器扫描。
   - `src/toolchain.c`：目录列举改为只收 `-clang`/`-gcc` 结尾的编译器名（`list_compiler_names`）——原「全量列举 48 条」在 macOS 哈希序 readdir 下等于随机截断，293 项的 llvm-mingw bin 只能抽到半数前缀。上限放宽：names 128、prefixes 64、`FC_DIRS_MAX` 256、`FC_SUITES_MAX` 12→24。`ends_with` 前移。
   - `fc_toolchain_detect_ex(out, extra_roots, n)`（新 API）：除 PATH 与平台目录外，每个额外根展开为 root、root/bin、每个直接子目录、子目录/bin（解包式工具链形态）。用户把 llvm-mingw 根加进搜索目录即可，任何机器同理。
   - 设置侧：`ui_settings` 增 `toolchain_dirs[8][FC_PATH_CAP]`，格式升级 v5（v4 读取兼容，目录留空）；保存拒绝目录行内换行。选项页工具链页新增「搜索目录」区块（添加/移除，改动即持久化并触发重扫）＋开头一句引导文案。`rescan_toolchains` 统一三处扫描入口（启动、首开兜底、重扫按钮）。
   - 实测（本机 `/Users/hanqee/toolchain/llvm-mingw` 为根）：aarch64/arm64ec/armv7/i686/x86_64 五个 mingw 目标全部识别，且每前缀优先非 uwp 拼写（同横幅 Target 三元组去重后再加套件）。`tests/toolchain_test.c` 以 `FC_TOOLCHAIN_TEST_ROOT` 环境变量驱动该用例（通用断言，不硬编码机器）。
3. **手动输入无浏览、无引导（问题 3）**：C/C++ 编译器与 CMake 三个手动输入框各配「浏览…」按钮（文件对话框，标题分 UI_PICK_CC/CXX/CMAKE），工具链页开头加 UI_TOOLCHAIN_HINT 引导词条（何时用自动/套件/手动/搜索目录）。
4. **库项目页组件越界（问题 4）**：两对话框正文包高度受限的滚动列（`new-scroll`/`options-scroll`，`.scroll_y + .clip`，高度 = 视口高 − 250×字号缩放，下限 300×缩放），页脚常驻滚动区外。
   - 修复过程中布局测试抓到两处残留：新建页 footer 曾被误嵌进滚动列内部（短内容贴内容走、长内容推到面板外）；page_height 未随字号缩放导致最大字号（150%）下库项目页页脚探出视口（812 > 780）。两者修正后全配置达标。
   - 新测试 `tests/dialog_layout_test.c`（CUI_NO_APP + cui_app_* 桩 + 复用 main.c 的 draw_frame）：4 新建条目 × 2 选项页 × {默认, 最大} 字号，断言对话框正文列 SCROLL_Y+CLIP 唯一、全部交互节点可见矩形在视口内、页脚按钮存在且底边在视口内。截图冒烟六张同步重截（`/tmp/fc-smoke/`）。

## 第三轮回归（2026-12-21）

- `make` / `make CROSS=win`（llvm-mingw）：本仓库源文件零告警（cui.c 上游固有 4 告警不计）。
- 10/10 测试通过（`/tmp/fc-regress` 重置后）：single_file、project、ui_settings（含新 v5 用例：往返带目录、v4 升级、部分行、畸形值、目录行注入换行拒绝）、toolchain（detect_ex 以本机 llvm-mingw 为根）、shortcuts、cjk_editor_width、font_support、menu_dialog_close（新）、dialog_layout（新）、workspace_tabs（含 6 轮渲染冒烟）。
- Windows 包重打：`build/win/fangcun-windows.zip`（zip sha256 `7f1456e9…e84`，exe `46ed1728…df3`）。
- 本机 IDE 已重启（后台进程）供用户第四轮实测。
- 待办：Windows 真机复验（含 v5 设置文件在真机上的读写）；快捷键仍会话级（与本任务无涉）。

## 第四轮：用户指正「裁剪 ≠ 放下」（2026-12-21）

用户实测否定了第三轮的修法：滚动列把越界内容裁剪隐藏了，但元素仍然超出边界，不是真正的修复。

- **量测定位**（CUI_NO_APP 调试程序读 cui_scroll_state）：默认窗口/字号下六个页面正文内容高最大 495pt，而我写死的滚动列高 530pt——本可全部放下的内容被白白裁掉或拉伸（文件类仅 228pt 却拉到 530pt）；用户放大默认字号（前轮新功能）后内容 624pt 超出固定窗口，裁剪必然发生。
- **根因**：`.height = CUI_PX(vh−250×scale)` 把正文列写死成固定高，而不是「适应内容、放不下才限高」。
- **修复**：两处正文列改为 FIT 自适应高度 + `.max_height = vh−200×scale`（下限 160×scale）。CUI 布局对 FIT 节点按 max_h 钳制，钳制后 content_h>view_h 滚动自动生效；200×scale 的预留量覆盖实测约 110×scale 的标题+页脚+内边距，保证对话框整体不触 CUI 的 vh−48 面板上限（面板被钳制时不裁剪、内容会溢出面板——即第三轮截图 4 的原始形态）。
- **量测复核**：默认窗口/字号六页 `rect_h == content_h` 零裁剪，文件类对话框从 530 高收缩到精确包裹 228；最大字号（150%）下仅库页超出 144pt（780 高窗口物理放不下），滚动兜底，面板底 708 ≤ 732、页脚 679 ≤ 780。
- **测试升级**（`tests/dialog_layout_test.c`）：新增 1024×600 小窗口场景；默认窗口+默认字号断言 `content_h ≤ view_h`（零裁剪成为回归门槛）；其余断言（页脚在视口内、交互节点可见矩形不越界、正文滚动列唯一）在两种窗口 × 两种字号 × 六个页面全矩阵保留。
- 回归：make / make CROSS=win 本仓库代码零告警；dialog_layout / menu_dialog_close / workspace_tabs 三测试通过（其余七项本轮未触及，上一轮记录仍有效）。Windows 包重打（zip sha256 `ac102a1f…219`，exe `6a53c65a…a41`）；本机 IDE 已重启供复测；六张冒烟截图重截。

## 第五轮：用户再指正「元素仍超出对话框边界」（2026-12-21，2026-12-21 11:30 记录）

用户提交三张截图（选项页与新建库页，元素超出对话框边界）。本轮先取证再改：

- **取证**：三图尺寸 1356×1080 / 1864×1162 / 1462×1298，按 2x 推断窗口约 678×540、932×581、731×649 pt。自写几何审计程序（CUI_NO_APP 复用 main.c，按节点矩形×裁剪祖先求有效矩形）逐窗口×字号矩阵核查「可见节点是否越出对话框面板」：发现小窗口下正文上限 `vh−200×scale` 预留不足——实测面板自身 chrome（标题行+页脚行+内边距+间隙）约 154–157pt，正文列封顶后面板内容仍可能越过 CUI 的 vh−48 面板钳制线；面板被钳制时自身不裁剪，页脚按钮探出对话框底边（可见溢出）。
- **修复**：两处正文列上限改为 `视口−48−170×scale`（下限 160×scale），即「面板钳制线减去实测 chrome 再加余量」，从根上保证面板永不被钳制、页脚永远在面板内。
- **测试升级**（`tests/dialog_layout_test.c`）：新增三条断言——面板高度 ≤ vh−48（永不被钳制）、页脚按钮在面板内、一切「未被滚动列裁剪」的可见节点都在面板内；窗口矩阵扩到四档（含用户实测的 932×581、678×540）。48 组合（4 窗口 × 2 字号 × 6 页面）全部通过。
- 回归：dialog_layout / menu_dialog_close / workspace_tabs / project / single_file / shortcuts / toolchain 全通过（ui_settings、font_support 为参数调用型，本轮未触及，沿用上轮结论）。Windows 包重打（zip sha256 `138a57c4…3f2`）；本机 IDE 已重启（PID 49725）供复测。
- 遗留：三张截图的窗口缩放倍率与实际字号设置无法从像素完全复原，若复测仍有异常，需用户提供窗口尺寸与「默认文字大小」设置后按同一审计程序定位。

## 第六轮：横向溢出与下拉层（2026-12-21）

状态：部分完成（本机布局/构建通过，Windows 真机与未安装 CMake 的端到端流程待验证）

- 目标：修复截图中的新建、选项页面右栏表单、说明文字横向越出面板，以及选项套件下拉菜单超过对话框宽度；保留小窗口下的纵向滚动与可访问性。
- 范围：界面布局和几何回归测试；不改项目创建或工具链检测语义。
- 验收：按截图近似窗口和常用／最大字号，非弹层控件在面板内；长套件名称下拉层受面板宽度约束且列表可滚动；已有构建与回归测试通过。

### 实施记录

- CUI 的右栏文字原先以内容最小宽参与父级测量，最大字号时新建库卡片、名称提示、选项工具链引导与路径把列撑宽。`src/main.c` 为两对话框详情栏设置依面板宽度计算的上限，长说明随详情宽换行，路径单行省略；库卡片在窄处换行。保留原有纵向 FIT+max_height 滚动列与固定页脚。
- `third_party/cui/cui.c` 的 select 弹出层原先按最长套件名称计算宽度；改为跟随触发器宽度，长条目省略，原下拉列表纵向滚动继续有效。这是 Fangcun 本地 CUI 补丁，未引入外部源码。
- `tests/dialog_layout_test.c` 加入截图级长套件和 12 个选项，检查 4 种视口×2 种字号×6 页非弹层交互控件的原始横向矩形在面板内，以及弹层宽度与滚动能力。

### 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 详情栏宽度、换行/省略、库卡片响应式布局 | 已验证（本机） |
| `third_party/cui/cui.c` | 套件下拉层宽度约束 | 已验证（本机） |
| `tests/dialog_layout_test.c` | 横纵向几何与下拉层回归 | 已验证（本机） |
| `tasks/0024-new-page-options.md` | 本轮过程与限制记录 | 已核对 |

### 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 非弹层控件、页脚在面板内 | macOS，CUI_NO_APP 几何测试，48 组合 | 通过 | `build/dialog_layout-qa` 输出 PASS；短窗口需要的内容在正文滚动区 |
| 长套件下拉层 | 同上，12 项、长 LLVM 版本字符串 | 通过 | 下拉宽度不大于触发器+12pt 内边距，列表纵向滚动 |
| macOS/Windows 构建 | `make -j4`、`make CROSS=win -j4` | 通过 | 本仓库本轮源码零新增告警；CUI 既有 3–4 条告警 |
| 相关逻辑与界面冒烟 | `single_file`、`project`、`ui_settings`、`shortcuts`、`font_support`、`cjk_editor_width`、`workspace_tabs`、`menu_dialog_close` 和 `dialog_layout` 测试；`FC_SMOKE_PAGE=n3/o1` 与 `CUI_SCREENSHOT` | 部分通过 | 除 toolchain 测试需 CMake 外，列出的测试在本机通过；两张 PNG 保存于 `build/`，几何回归可验证边界 |

### 遗留问题与下一步

- 本机未找到 CMake，项目测试只通过创建/冲突/名称分支，构建运行路径未执行；`toolchain_test` 的 CMake 自动发现断言未通过，非本轮界面修改触发。Windows 真机 GUI（含 DPI/文字大小、实际点击与滚动）未验证；需在目标系统复测。
- 本轮未提交/推送；原有未跟踪的 Sarasa 字重文件未改动。
