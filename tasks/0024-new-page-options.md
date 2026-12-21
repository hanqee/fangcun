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
