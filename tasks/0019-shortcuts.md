# 任务：快捷键审查与修复

状态：已完成（macOS 构建、测试、真机连击验证通过；Ctrl+Tab 被用户系统级改写拦截，已用 Ctrl+PageDown/PageUp 替代并实测通过）

## 目标、范围与验收条件

- 目标：审查方寸 IDE 现有快捷键绑定的冲突与操作逻辑，修复发现的问题。
- 范围：src/shortcuts.[ch]、src/main.c、src/ui_settings.[ch]、third_party/cui/cui.c；不新增设置项或快捷键自定义界面。
- 验收条件：
  - 放大快捷键在物理 = 键与 + 键（带 Shift）均可触发，且按住主键期间可连续触发
  - 编辑器聚焦时可切换标签页（Ctrl+Tab / Ctrl+Shift+Tab / Ctrl+PageDown / Ctrl+PageUp），循环切换
  - 窗口失焦后快捷键不会因丢失 keyup 而失效
  - 无活动标签时保存给出提示而非静默无效；视图菜单缩放项在边界置灰与工具栏一致

## 实施记录

- 2026-12-20：核对 11 个绑定与 CUI 编辑器内置绑定（⌘Z/Y/C/X/V、⌘F、⌘G、Tab、Enter、Esc）无冲突；macOS performKeyEquivalent 放行 ⌘W；F5 仅被未使用的内置文件浏览器占用。
- 修复一：放大绑定增加 `主键|Shift + 等号` 条目，原 + 键（Shift+=）不触发的问题解决；仍保留物理 = 键。
- 修复二：新增 FC_ACTION_TAB_NEXT / FC_ACTION_TAB_PREV，绑定 Ctrl+Tab、Ctrl+Shift+Tab、Ctrl+PageDown、Ctrl+PageUp（用 Ctrl 而非平台主键，因 macOS 上 Cmd+Tab 是系统应用切换）；main.c 新增 switch_tab 循环切换，无标签时提示。文件菜单加入"下一个标签页/上一个标签页"项。
- 修复三：输入钩子处理 CUI_INPUT_FOCUS 失焦事件，清空 held[]，防止丢失的 keyup 把按键永久标记为按住。
- 修复四：无活动标签时 ⌘S 显示"没有文件"提示；视图菜单缩放项在边界置灰，与工具栏一致。
- 核对中发现工作区已有未提交的 CUI macOS 补丁：⌘W 从 performKeyEquivalent 放行，随本任务一并提交并记录。

- 2026-12-21（第二轮，实测反馈修复）：用户实测反馈"Cmd 快捷键只能用一次；Ctrl+Tab 完全无反应"。经临时探针 + CGEvent 驱动 + Vision OCR 截图识别逐层定位：
  - Bug A 根因：macOS 对经 performKeyEquivalent 消费的 keyDown，其对应 keyUp 被 AppKit 吞掉不再送达，held[] 永久标记为按住，同键第二次起被防重复逻辑拦截。切窗口再切回可恢复，与失焦清空 held[] 的逻辑互证。
  - Bug A 修复：钩子收到合成修饰键转换事件（key=0，修键按下/松开必有）时清空 held[]；真实按住不放的自动重复不发 key=0，防重复保护不受影响。tests/shortcuts_test.c 新增"修饰键释放清 held"与"按住仍防重复"用例。
  - Bug B 根因：用户 macOS 上 Ctrl+Tab（含 ⌃⌥Tab、⌃⇧Tab）的 keyDown 被系统层（疑似 Karabiner 类改写工具，规则疑似 ⌃Tab→⌘=）在到达应用前拦截，应用仅能收到 keyUp；这是系统环境问题，应用侧无法根治。
  - Bug B 处置：第三层 CUI macOS 补丁——cu__plat_init 中注册 NSEvent 本地监听器，在窗口分发前截获 Ctrl(+Shift)+Tab / Ctrl+PageUp / Ctrl+PageDown 的 keyDown 直接注入 CUI，解决标准 macOS 上 AppKit 丢弃 ⌃Tab keyDown 的问题；用户机器上则改用 Ctrl+PageDown/PageUp 切换标签（实测可用），文件菜单快捷键提示同步改为 Ctrl PageDown / Ctrl PageUp。Ctrl+Tab 绑定保留（Windows 目标平台原生可用）。
  - main.c 两处菜单快捷键提示由 "Ctrl Tab"/"Ctrl Shift Tab" 改为 "Ctrl PageDown"/"Ctrl PageUp"；README 快捷键说明同步补充。

- 2026-12-21（第三轮，按住主键连击）：用户反馈按住 ⌘ 不放连续按 = 只能放大一次，必须松开 ⌘ 才能再次生效（VSCode 可连续）。根因：经 performKeyEquivalent 消费的组合键其 keyUp 被 AppKit 丢弃；⌘ 保持按住期间既无 keyUp 也无修饰键转换事件，第二轮的 key=0 清空逻辑覆盖不到，第二击起被去重表当作"未松手"拦截。修复（third_party/cui/cui.c）：CUIView 增加 cui__mac_keys_down 记录已送达的 keyDown；同一键出现"非自动重复"的 keyDown（isARepeat=false，物理上必然发生过一次释放）时，先补发合成的 keyUp 再送达 down，下游去重自然放行；真正的自动重复（isARepeat=true）不补发，连击保护不变。曾考虑让 performKeyEquivalent 不消费 Cmd 组合以使 keyUp 自然送达，但需重新验证全部 Cmd 编辑器功能（⌘C/V/F/Z 等），风险大于收益，弃用并记录。测试：tests/shortcuts_test.c 新增"同帧合成释放＋再按下视为新击"用例。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/shortcuts.[ch]` | 绑定表新增标签切换与 Shift+=，失焦与修饰键事件清空 held[] | 已验证（真机连续触发 + 测试通过） |
| `src/main.c` | switch_tab、保存提示、菜单切换项、缩放置灰、提示文本更新 | 已验证（编译与 workspace_tabs 测试通过） |
| `src/ui_settings.[ch]` | 新增两个标签切换文案 | 已验证（文案目录完整性测试通过） |
| `third_party/cui/cui.c` | macOS 补丁：⌘W 放行；NSEvent 监听器截获 ⌃Tab/⌃PgUp/⌃PgDn 注入 CUI；等效键被吞的 keyUp 由下一非重复 keyDown 合成补发 | 已验证（⌃PgDn/PgUp 真机切换标签成功；按住 ⌘ 三连击=探针确认三次触发） |
| `third_party/cui/README.md` | 补充记录两轮 CUI 补丁 | 已更新 |
| `tests/shortcuts_test.c` | 绑定表、失焦清理、修饰键清 held、防重复、连击合成释放、模态守卫测试 | 已验证（PASS） |
| `Makefile`、`README.md` | shortcuts.o 构建目标与快捷键文档 | 已验证（make 通过） |
| `tasks/0019-shortcuts.md` | 本任务记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 编译无错误 | macOS clang，make 与测试编译 | 通过 | 无 error |
| 快捷键绑定表 | tests/shortcuts_test.c | 通过 | PASS：含 Shift+=、标签切换、失焦清理、修饰键清 held、模态守卫 |
| 标签与动作逻辑 | tests/workspace_tabs_test.c（临时 HOME） | 通过 | PASS：perform_action 新增用例 |
| 文案目录完整 | tests/ui_settings_test.c（临时 HOME） | 通过 | PASS 输出 |
| 单文件后端未回归 | tests/single_file_test.c（临时目录含"空 格"子目录） | 通过 | PASS 输出 |
| ⌘=/⌘- 连续触发 | 用户真机实测，stderr 探针记录 | 通过 | 连续多次 MATCH action=9/10，key=0 清 held 生效 |
| ⌃PgDn/⌃PgUp 切换标签 | CGEvent 精确驱动三标签应用 + Vision OCR 截图识别 | 通过 | 编辑器内容随切换在 C/C++ 模板间交替，动作 12/13 触发 |
| ⌃Tab 到达性 | CGEvent / System Events 双驱动 + 探针 | 未通过（系统环境） | ⌃Tab keyDown 每次均被系统层拦截，仅 keyUp 送达；疑似用户侧改写规则 ⌃Tab→⌘= |
| 按住 ⌘ 连击 = ×3 | CGEvent 按住 ⌘（55 号键保持按下）分三步轻按 =，stdin 探针记录事件流 | 通过 | 探针日志：每次轻按前出现合成释放（key=52 down=0），三次均 MATCH action=9；修复前仅首次 MATCH |
| 自动重复仍拦截 | 同上探针会话，keyboardEventAutorepeat 位模拟 4 次重复事件 | 通过 | 4 次重复 keyDown 均无 MATCH，连击保护未受影响 |
| 截图像素验证 | 逐阶段截屏差分 + Vision OCR 遮挡校验 | 部分有效 | 三次轻按各产生非零缩放差；但同屏用户操作（保存对话框、其他窗口遮挡、光标闪烁）引入 4-6 万像素级噪声，以探针日志为准 |
| 启动与稳定性 | 多轮真实启动、长时间挂机 | 通过 | 崩溃报告目录无新增 fangcun 记录 |

## 遗留问题与下一步

- 用户机器上 ⌃Tab 被系统级改写（疑似映射为 ⌘=，且会连带触发应用内缩放）；建议检查 Karabiner-Elements 等改写工具的规则，或直接使用 Ctrl+PageDown/PageUp。
- 按住 ⌘= 不放（键自动重复）不连续缩放：与 macOS 原生菜单/VSCode 的"按住持续触发"行为不同，属防连发的设计取舍；若需按住持续缩放，须按动作区分重复策略，留待后续决定。
- 快捷键暂不可自定义；快捷键自定义界面留待后续。
- Windows 目标系统上的 ⌃Tab 与 ⌃PgUp/⌃PgDn 行为未实测（无对应环境），不得外推。
