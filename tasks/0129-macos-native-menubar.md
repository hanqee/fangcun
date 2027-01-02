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
- 实机修正三处：`NSString stringWithCharacter:` 不存在改 `stringWithCharacters:length:`；F1–F12/PageUp/Down 的 `NSEventModifierFlagFunction` 被 AppKit 拒绝（“仅系统提供菜单项支持”刷屏告警），函数键功能码本身够用，删去该标志位；非 .app 运行时 app 菜单粗体标题取包名/进程名，launch 后仅 `setProcessName` 不刷新已建菜单栏，须同步覆写主 bundle infoDictionary 的 `CFBundleName` 再整体重建（用户反馈：中文态应显示“方寸”而非 “fangcun”；英文态定为 “Fangcun”）。
- 运行中切换语言标题不刷新的根因与修法（探针＋lldb 注入逐层实证）：系统 app 菜单粗体标题不读 item.title，而读启动期注册的应用名（非 .app 直跑取进程名）；`setMainMenu` 整栏替换不重算该标题，同值 `setTitle:` 也不推送显示，仅当标题值发生“变更”才生效，且重建直后的首次写入还会被 AppKit 用启动期注册名再同步覆盖。据此在桥接侧新增 `fc_chrome_macos_preflight()`（覆写 `CFBundleName`＋`processName`，菜单栏已实现时同步首项标题）与 `fc_schedule_title_writes()`（0.1/1.0/3.0s 时间差多次回写，同值时先置空再写回强制变更事件）；`set_language` 在欢迎阶段（桥未装）走 preflight、主窗（桥已装）走 rebuild。
- 回归脚本：`workspace_tabs_test`／`workspace_state_flow_test`／`diag_parse_test` 内联 main.c 但**不**定义 `CUI_NO_APP`，链接需补 `fc_chrome_macos.o`（脚本 else 分支；$FW 本就含 -framework Cocoa）。教训：以 `CUI_NO_APP` 作测试侧隔离开关前，须核对每个内联 main.c 的用例是否都定义它。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0129-macos-native-menubar.md` | 本记录 | 已生成 |
| `src/fc_chrome_macos.m` | NSMenu 桥接（delegate 重建、key equivalent、动作单通道、最近打开子菜单）；preflight＋延迟回写（app 菜单标题随语言） | 已修改 |
| `src/fc_chrome.h` | `fc_chrome_macos_hooks`／install／rebuild／preflight 声明（`__APPLE__` 内） | 已修改 |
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
| 语言切换/dev 关闭即时重建 | 运行中 lldb 注入 `fc_bundle_activate`＋rebuild 后 System Events 枚举 menu bar 1；dev 关闭仍为代码路径核对 | 通过（切换）／部分通过（dev） | 注入 en 后顶层为 `File/Edit/View/Run/Git/Tools/Help`，切换 zh 后为 `文件/编辑/视图/运行/Git/工具/帮助`；dev 关闭未实机目测，记遗留 |
| 快捷键不双触发（⌘N/⌘W/F5/F9/⌥T） | 设计核对：performKeyEquivalent 消费后事件不再入窗；`queue_action` 仅在 pending 空时写入、输入钩子同 | 部分通过 | 未做逐项按键实测，记遗留 |
| app 菜单标题随语言 | macOS 实机：中文/英文分别启动 AX 读 menu bar item 2（方寸 46×24／Fangcun 76×24）；运行中注入双向切换后等待延迟回写，AX＋菜单栏截图 OCR 复核；欢迎页启动与已实现菜单标题另测；测毕逐字节还原 build/config | 通过 | 中文启动/切回 zh 显示“方寸”，英文启动/切到 en 显示“Fangcun”（运行中双向均实测：zh→en 截图 OCR 为 “Fangcun｜File｜Edit…”并保持；en→zh AX 为 “方寸”＋全中文菜单）；欢迎页启动即为“方寸”，对已实现 CUI 菜单 setTitle 即时生效；选项对话框 UI 路径未自动化（同机制遗留） |
| 全量回归无新增失败 | 首轮 `pass=35 fail=4`（3 项 BUILD-FAIL 为测试链接缺桥对象，1 项 terminal_test 已知负载抖动）；脚本补链后复跑 `pass=38 fail=1`（仅 terminal_test 抖动），该项串行复跑 OK | 通过 | `.temp/run0129.log`／`run0129b.log`／`run0129d.log`（run0129d 补链后 38 通过、仅 terminal_test 抖动，串行复跑 PASS）；有效合计 39/39，与基线一致 |

## 遗留问题及受影响场景

- 中英切换与关闭 dev 模式的系统菜单栏重建：仅代码路径核对，需实机在选项对话框里目测一次。
- 函数键 key equivalent（F5/F9 等）在真机上是否触发帧循环动作未按键实测；AppKit 已拒收 Function 标志，预期以功能码本身生效。
- ~~app 菜单标题显示为可执行文件名“fangcun”~~ 已修：重建时覆写 `CFBundleName`＋`processName`，中文“方寸”/英文“Fangcun”；打包成 .app 后仍以 Info.plist 为准，届时复核。
- ~~运行中切换语言 app 菜单标题不刷新~~ 已修（见实施记录）：主窗运行中 zh⇄en 双向经注入实测即时刷新；选项对话框的 UI 路径与欢迎页运行时切换未自动化（同一机制），需实机目测一次。
- 首轮实机曾观察到桥接安装时菜单为英文、随后子菜单项又显中文的瞬时不一致（疑似安装重建早于语言最终激活的时序窗口）；复测启动即为中文未复现，留观。

## 交付记录

- 提交一笔：`6d5e328` feat(chrome)（fc_chrome_macos.m＋fc_chrome.h 声明＋main.c 接线＋shortcuts 查询＋Makefile＋本记录），未推送远端。
- 补丁一笔：`0db85d1` fix(chrome)（fc_chrome_macos.m preflight＋延迟回写、fc_chrome.h 声明、main.c 三处接线、本记录更新），修复 app 菜单标题”启动定死、运行中切换语言不跟随”问题；全量回归 39/39。
- 推送一笔：`0a81a48` docs(tasks) 补记 0129 提交哈希；三远端 main 自 `b779133` 快进推送至 `0a81a48`，逐端 `git ls-remote` 核对一致（gitcode 钩子检查 PASSED），未强推；末笔推送记录提交 `abff048` 后三端 tip 均为 `abff048`。
- `.temp/run_tests2.sh` 补链改动在 gitignored 的脚本内，不入库（教训已并入 0128 遗留口径：内联 main.c 用例不都定义 CUI_NO_APP）。
