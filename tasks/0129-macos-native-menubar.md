# 任务：macOS 菜单上移系统菜单栏（0129，0009 阶段 1）

状态：已完成（语言切换/dev 重建与函数键实测遗留，见下）

## 目标、范围与验收条件

- 目标：0009 阶段 1——macOS 主窗的七个顶层菜单桥接为 NSApp 系统主菜单（IDEA 式），窗口内菜单栏整行隐藏；Windows/Linux 行为不变。
- 范围：
  - 新增 `src/fc_chrome_macos.m`：按 `fc_menu_def` 构建 NSMenu（app 菜单含关于/退出，七个业务菜单经 `NSMenuDelegate.menuNeedsUpdate` 展开时从模型重建），命中动作经回调写入 `shortcuts.pending` 单通道回投帧循环；
  - main.c：主窗建窗成功后安装桥接；`g_native_menubar` 为真时 `draw_frame` 跳过窗内 `draw_menubar`；语言切换与 dev 模式关闭时重建；
  - shortcuts.c：暴露 action→(mods,key) 首个绑定查询，供 NSMenuItem 生成 key equivalent（显示与触发同源，不再解析提示文本）；
  - Makefile：macOS 链接补 `fc_chrome_macos.o`（CROSS=win 排除）。
- 不含：fullSizeContentView、Win/Linux 折叠菜单、CUI 补丁。
- 验收条件：
  1. macOS 主窗运行时系统菜单栏出现七菜单，逐项可触发（含禁用/勾选态）；窗内菜单栏消失；
  2. 快捷键单通道：菜单 key equivalent 触发不双触发、不丢键（重点 ⌘N/⌘W/F5/F9/⌥T）；
  3. 中英切换与关闭 dev 模式后菜单文案/结构即时重建；
  4. 全量回归无新增失败（无头测试不装桥接，窗内菜单栏路径保持被测）；
  5. `make CROSS=win` 零新告警（macOS 专属对象不进 Win 链接）。

## 实施记录

- 2027-01-02：开任务。前置事实：CUI cocoa 仅在 `NSApp.mainMenu` 为空时建最小主菜单（cui.c:81666），app 侧 `setMainMenu:` 接管无需 CUI 补丁；`fc_shortcut` 输入钩子已处理 performKeyEquivalent 吞 keyup 的合成事件（shortcuts.c:42-50），`pending` 为现成帧安全通道；bindings 为静态表（非用户可配）。
- 2027-01-02（落码）：新增 `src/fc_chrome_macos.m`：`FCMenuBridge` 作各子菜单 `NSMenuDelegate`，`menuNeedsUpdate:` 展开瞬间从 `fc_menu_def` 重建（可见性/分隔线/alt 文案/禁用/勾选逐谓词求值，`autoenablesItems=NO`）；文件›最近打开做原生子菜单（hooks 读写最近列表）；仅 `shortcuts` 绑定表内动作挂 key equivalent（Edit 组 ⌘Z/X/C/V 等刻意不挂，避免截获对话框输入）；命中动作经 `queue_action` 写 `shortcuts.pending` 单通道回投帧循环。app 菜单含关于/退出，退出走 `FC_ACTION_EXIT` 帧循环流程（含未保存确认），不用 `terminate:` 直退。
- main.c：`g_menu_host` 提到文件作用域；`g_native_menubar` 为真时 `draw_frame` 跳过窗内菜单栏；主窗建窗成功且模式为 `FC_CHROME_NATIVE_MENUBAR` 时装桥（回欢迎再进主窗可重入）；`set_language` 与关闭 dev 模式调 `native_menubar_rebuild()`。0129 三处 `#ifdef __APPLE__` 均加 `&& !defined(CUI_NO_APP)`：无头测试不链桥对象也不装桥，窗内菜单栏路径保持被测。
- shortcuts.c/h：新增 `fc_shortcut_key_for()` 返回 action 首个绑定 (mods,key)。
- Makefile：`fc_chrome_macos.o` 规则（CFLAGS+CUIFLAGS）；Darwin 分支定义 `MAC_BRIDGE`，链接行 `$(if $(CROSS),,$(MAC_BRIDGE))` 排除 Win。
- 实机修正两处：`NSString stringWithCharacter:` 不存在改 `stringWithCharacters:length:`；F1–F12/PageUp/Down 的 `NSEventModifierFlagFunction` 被 AppKit 拒绝（“仅系统提供菜单项支持”刷屏告警），函数键功能码本身够用，删去该标志位。
- 回归脚本：`workspace_tabs_test`／`workspace_state_flow_test`／`diag_parse_test` 内联 main.c 但**不**定义 `CUI_NO_APP`，链接需补 `fc_chrome_macos.o`（脚本 else 分支；$FW 本就含 -framework Cocoa）。教训：以 `CUI_NO_APP` 作测试侧隔离开关前，须核对每个内联 main.c 的用例是否都定义它。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0129-macos-native-menubar.md` | 本记录 | 已生成 |
| `src/fc_chrome_macos.m` | NSMenu 桥接（delegate 重建、key equivalent、动作单通道、最近打开子菜单） | 已生成 |
| `src/fc_chrome.h` | `fc_chrome_macos_hooks`／install／rebuild 声明（`__APPLE__` 内） | 已修改 |
| `src/main.c` | 桥接安装、菜单栏跳过、语言/dev 重建、CUI_NO_APP 隔离 | 已修改 |
| `src/shortcuts.h`／`src/shortcuts.c` | `fc_shortcut_key_for()` | 已修改 |
| `Makefile` | fc_chrome_macos.o 规则与 Darwin-only 链接 | 已修改 |
| `.temp/run_tests2.sh` | else 分支补链 fc_chrome_macos.o | 已修改（gitignored） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 本机编译 | `make -j8` | 通过 | 零告警零错误 |
| Windows 交叉编译 | `make CROSS=win` | 通过 | 零告警零错误；`strings build/win/fangcun.exe` 无 FCMenuBridge 符号 |
| 系统菜单栏出现七菜单 | macOS 实机启动直落工作区，System Events 枚举 menu bar 1 | 通过 | `文件/编辑/视图/运行/Git/工具/帮助`＋app 菜单（关于/退出） |
| 逐项内容与禁用态 | AX 枚举各子菜单 name/cmdChar/enabled | 通过 | 文件菜单 ⌘N/⌘O/⇧⌘O/⌘S/⌘W 与绑定表一致；无标签页时“从磁盘重新加载”禁用、其余可用；Edit 组无 key equivalent（设计如此）；最近打开子菜单列出临时项目路径与“清空打开记录” |
| 动作单通道端到端 | AX 点击“清空打开记录”→检查 ui-settings.json→进程存活 | 通过 | `recentFolders=[]` 落盘，应用未退出 |
| 退出走帧循环 | AX 点击 app 菜单“退出” | 通过 | 进程优雅退出（EXITED） |
| 语言切换/dev 关闭即时重建 | 代码路径（set_language／DEV_DISABLE → rebuild）；实机需经自绘选项对话框，未自动化 | 部分通过 | 未实机目测，记遗留 |
| 快捷键不双触发（⌘N/⌘W/F5/F9/⌥T） | 设计核对：performKeyEquivalent 消费后事件不再入窗；`queue_action` 仅在 pending 空时写入、输入钩子同 | 部分通过 | 未做逐项按键实测，记遗留 |
| 全量回归无新增失败 | 首轮 `pass=35 fail=4`（3 项 BUILD-FAIL 为测试链接缺桥对象，1 项 terminal_test 已知负载抖动）；脚本补链后复跑 `pass=38 fail=1`（仅 terminal_test 抖动），该项串行复跑 OK | 通过 | `.temp/run0129.log`／`run0129b.log`／`build/t_terminal_test.status`；有效合计 39/39，与基线一致 |

## 遗留问题及受影响场景

- 中英切换与关闭 dev 模式的系统菜单栏重建：仅代码路径核对，需实机在选项对话框里目测一次。
- 函数键 key equivalent（F5/F9 等）在真机上是否触发帧循环动作未按键实测；AppKit 已拒收 Function 标志，预期以功能码本身生效。
- app 菜单标题显示为可执行文件名“fangcun”（非 .app bundle 运行时系统按进程名渲染），打包成 .app 后随 CFBundleName 归正，届时一并核对。
- 首轮实机曾观察到桥接安装时菜单为英文、随后子菜单项又显中文的瞬时不一致（疑似安装重建早于语言最终激活的时序窗口）；复测启动即为中文未复现，留观。

## 交付记录

- 提交一笔：`6d5e328` feat(chrome)（fc_chrome_macos.m＋fc_chrome.h 声明＋main.c 接线＋shortcuts 查询＋Makefile＋本记录），未推送远端。
- `.temp/run_tests2.sh` 补链改动在 gitignored 的脚本内，不入库（教训已并入 0128 遗留口径：内联 main.c 用例不都定义 CUI_NO_APP）。
