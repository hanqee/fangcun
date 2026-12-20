# 任务：快捷键审查与修复

状态：已完成（macOS 构建、测试与启动验证通过；实际按键操作未逐键实测）

## 目标、范围与验收条件

- 目标：审查方寸 IDE 现有快捷键绑定的冲突与操作逻辑，修复发现的问题。
- 范围：src/shortcuts.[ch]、src/main.c、src/ui_settings.[ch]；不新增设置项或快捷键自定义界面。
- 验收条件：
  - 放大快捷键在物理 = 键与 + 键（带 Shift）均可触发
  - 编辑器聚焦时可切换标签页（Ctrl+Tab / Ctrl+Shift+Tab / Ctrl+PageDown / Ctrl+PageUp），循环切换
  - 窗口失焦后快捷键不会因丢失 keyup 而失效
  - 无活动标签时保存给出提示而非静默无效；视图菜单缩放项在边界置灰与工具栏一致

## 实施记录

- 2026-12-20：核对 11 个绑定与 CUI 编辑器内置绑定（⌘Z/Y/C/X/V、⌘F、⌘G、Tab、Enter、Esc）无冲突；macOS performKeyEquivalent 放行 ⌘W；F5 仅被未使用的内置文件浏览器占用。
- 修复一：放大绑定增加 `主键|Shift + 等号` 条目，原 + 键（Shift+=）不触发的问题解决；仍保留物理 = 键。
- 修复二：新增 FC_ACTION_TAB_NEXT / FC_ACTION_TAB_PREV，绑定 Ctrl+Tab、Ctrl+Shift+Tab、Ctrl+PageDown、Ctrl+PageUp（用 Ctrl 而非平台主键，因 macOS 上 Cmd+Tab 是系统应用切换）；main.c 新增 switch_tab 循环切换，无标签时提示。文件菜单加入"下一个标签页/上一个标签页"项带快捷键提示，保证可发现性。
- 修复三：输入钩子处理 CUI_INPUT_FOCUS 失焦事件，清空 held[]，防止丢失的 keyup 把按键永久标记为按住。
- 修复四：无活动标签时 ⌘S 显示"没有文件"提示；视图菜单缩放项在边界置灰，与工具栏一致。
- 核对中发现工作区已有未提交的 CUI macOS 补丁：把 ⌘W 从 `performKeyEquivalent` 的系统拦截中放行，并撤掉窗口菜单 Close 项的 Cmd+W 等价键（原生"窗口 > 关闭"仍可点击）。该补丁是"⌘W 关闭标签"的前提，随本任务一并提交并记录。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/shortcuts.[ch]` | 绑定表新增标签切换与 Shift+=，失焦清理 | 已验证（编译与测试通过） |
| `src/main.c` | switch_tab、保存提示、菜单切换项、缩放置灰 | 已验证（编译与 workspace_tabs 测试通过） |
| `src/ui_settings.[ch]` | 新增两个标签切换文案 | 已验证（文案目录完整性测试通过） |
| `third_party/cui/cui.c` | macOS 补丁：⌘W 放行到应用、窗口菜单 Close 去掉 Cmd+W 等价键 | 已验证（编译通过；macOS 实测待做） |
| `tests/shortcuts_test.c` | 绑定表、失焦清理、模态守卫测试 | 已验证（PASS） |
| `Makefile`、`README.md` | shortcuts.o 构建目标与快捷键文档 | 已验证（make 通过） |
| `tasks/0019-shortcuts.md` | 本任务记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 编译无错误 | macOS clang，make 与测试编译 | 通过 | 无 error |
| 快捷键绑定表 | tests/shortcuts_test.c | 通过 | PASS：含 Shift+=、标签切换、失焦清理、模态守卫 |
| 标签与动作逻辑 | tests/workspace_tabs_test.c（临时 HOME） | 通过 | PASS：perform_action 新增用例 |
| 文案目录完整 | tests/ui_settings_test.c（临时 HOME） | 通过 | PASS 输出 |
| 单文件后端未回归 | tests/single_file_test.c（临时目录含"空 格"子目录） | 通过 | PASS 输出 |
| 启动与首帧渲染 | CUI_SCREENSHOT 截图运行 | 通过 | 截图生成、程序退出码 0；截图内容目视核验未完成 |

## 遗留问题与下一步

- 实际按键操作（尤其 Ctrl+Tab 切换、+ 键放大）未逐键实测，需在真实窗口中操作验证。
- 标签切换快捷键暂不可自定义；快捷键自定义界面留待后续。
