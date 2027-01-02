# 任务：Windows 标题条右端并入 macOS 六图标组

状态：已完成（所列验收项经双平台构建、无头回归与冒烟截图实际验证；Windows 实机观感未测试，见遗留）

## 目标、范围与验收条件

- 目标：Windows 自绘标题条最右侧显示与 macOS 顶栏右端一致的六图标组（← → 导航占位、左/底/右三枚面板开关、分隔线、齿轮设置），其后依次为最小化、最大化/还原、关闭三枚窗口控制钮；同时修掉关闭钮字形笔误（现为右尖括号 U+276F“❯”，应为 U+2715“✕”）。
- 范围：`fc_chrome.h` 宿主回调表新增标题条工具组回调；`fc_chrome_win32.c` 绘制与命中区上报；`main.c` 把 macOS 内联的右端按钮组提成公共函数供两端共用；macOS 顶栏外观与行为零变化。
- 不包含：← → 导航历史功能本体（两端同为占位不接线）；最大化后图标切换为“叠方块”还原图标（另行任务）；Windows 实机验收。
- 验收条件：
  1. `make` 与 `make CROSS=win` 均编译通过，无新告警。
  2. 无头回归（含 CUI 帧的用例子集）不回归。
  3. macOS 冒烟截图对照：顶栏右端六图标组位置与改前一致（重构零行为变化）。
  4. Windows 标题条右端九件（六图标＋— □ ✕）绘制顺序与命中区并集覆盖全部可点击件（代码级核对＋交叉编译产物含新字形）。

## 实施记录

- 2027-01-03：建账。命中区机制核对：CUI win32 后端 `WM_NCHITTEST` 中，标题带内仅 `cap_menu`／`cap_sys` 两个矩形为 HTCLIENT，其余为 HTCAPTION；故六图标与三枚控制钮须并入 `sys_buttons` 并集上报。顺带发现原 `sys_buttons` 矩形把右缘坐标误当宽度传入（右缘越界但恰好无害），本次一并改为正确的并集算式。
- 2027-01-03：落码。`fc_chrome_host` 增 `caption_tools` 回调；main.c 把 macOS 内联右端按钮组原样提为 `fc_caption_tools`（← → 占位、三面板开关、分隔线、齿轮），macOS 分支改调用、外观零变化（冒烟截图核对）；win32 标题条在 — □ ✕ 前经回调绘制同组并回填最左缘 x，命中区并集＝工具组左缘→关闭钮右缘。关闭钮字形 `U+276F ❯` 改 `U+2715 ✕`，交叉编译产物核验新字形已入、旧字形清零。`unused draw_menubar/g_native_menubar` 告警经 HEAD 基线编译比对确认改动前已存在。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/fc_chrome.h` | 宿主回调表新增 caption_tools | 已修改，双平台编译通过 |
| `src/fc_chrome_win32.c` | 标题条绘制工具组＋命中区并集＋✕ 字形修复 | 已修改，交叉编译产物核验通过 |
| `src/main.c` | 右端按钮组提公共函数，macOS 分支改调用 | 已修改，冒烟截图核对通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 双平台构建 | `make -j8`、`make CROSS=win -j8`（llvm-mingw x64 msvcrt） | 通过 | 均无新告警（unused 告警经 HEAD 基线比对为既有） |
| 无头回归 | 26 个含 CUI 帧用例重编译运行（临时 HOME＋工作区参数，8 并发） | 通过 | 21 项并行一次通过；`shortcuts_test`／`workspace_tabs_test` 需链 `build/cui.o`、`cjk_editor_width_test`／`editor_wrap_test`／`paste_indent_test` 需 `-x objective-c -fobjc-arc` 重跑后 PASS（与 0131 相同的编译／链接分组参数不适配假红，非回归）。终计 26/26 |
| macOS 顶栏零变化 | `CUI_SCREENSHOT` 冒烟截图（FC_SMOKE_WORKSPACE 临时工作区；build/config 备份后逐字节还原） | 通过 | 顶栏右端 ← →、三面板钮、分隔线、齿轮依序完好 |
| Windows 字形修复 | `grep` 核验 `build/win/fangcun.exe` | 通过 | U+2715 出现 1 处、U+276F 0 处 |

## 遗留问题与下一步

- Windows 实机观感、DPI、Win7 兼容未测试（无 Windows 环境），须实机验收后按 0010 门槛逐项记录。
- 最大化后图标不变为“叠方块”还原图标；← → 未接线，均为后续任务。

## 外部参考（如适用）

- 无引入外部内容。
