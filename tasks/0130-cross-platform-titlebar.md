# 任务：自绘标题栏四端统一（0130，0010 决策，0009 阶段 2 起）

状态：进行中（Windows 阶段 2a 实施）

## 目标、范围与验收条件

- 目标：0010 决策落地——Windows 自绘标题条 + ≡ 折叠菜单（阶段 2a）→ macOS fullSizeContentView 自绘（2b）→ Linux X11（3），四端外观统一。
- 范围（阶段 2a）：
  - CUI win32 库内五处补丁（patch 记账路线，同 0110）：WM_NCCALCSIZE 归零、WM_NCHITTEST 逐区判定、WM_GETMINMAXINFO 换算修正、cui__win32_frame 三处感知开关、跳过 cui__win32_dark_titlebar；
  - 新增 `src/fc_chrome_win32.c`：自绘标题条（≡ 按钮、项目名、窗口控制三钮）+ 命中区逐帧上报 API；
  - main.c：Win 平台主窗走自绘标题条，命中区随布局每帧上报；
  - 折叠菜单：单一合并浮层（IDEA 式），Esc 收起，重写焦点处理；
  - Win7 Aero 开/关两态验收模板。
- 验收条件：
  1. Win11 拖动、双击缩放、贴边 Snap、最大化/还原、命中区、DPI（96/120/144）按 T01–T11 模板实测；
  2. Win7 Aero 开/关两态：拖动/贴边/最大化可用，无阴影属预期并记录；
  3. placement 存取跨重启不漂移；
  4. 深浅主题切换标题条即时跟随；
  5. 全量回归无新增失败；`make CROSS=win` 零新告警。

## 实施记录

- 2027-01-02：开任务。决策文档 `docs/decisions/0010-cross-platform-self-drawn-titlebar.md` 已立（修订 0009 的 macOS 原生标题行与 Linux 暂缓两处定案）。前置事实：CUI v1.5.0 win32 建窗样式硬编码 `WS_OVERLAPPEDWINDOW`，窗口过程闭合在库内（0009 现状节）；0110 补丁已示范 patch 记账先例。
- 2027-01-02（阶段 2a 落码）：
  - CUI 五处补丁（记账"0130"）：`WM_NCCALCSIZE`（自绘开关开时返回 0，最大化按 `IsZoomed` 收缩到显示器工作区防盖任务栏）；`WM_NCHITTEST`（≡ 钮与窗口控制条→HTCLIENT 走输入管线，标题条其余区→HTCAPTION 可拖动/双击缩放，未最大化时边缘 6×scale px 逐区判定 resize）；`WM_GETMINMAXINFO`（自绘时最小尺寸不加回框）；`cui__win32_frame`（自绘时返回零矩形，placement 存取数学两侧一致不漂移）；建窗/`set_size` 换算跳过 `AdjustWindowRectEx`；`cui__win32_dark_titlebar` 三处调用点（建窗/`cui__plat_theme_native`/`WM_SETTINGCHANGE`）自绘时跳过。命中区每帧上报 API `cui_app_set_caption_regions`（cui.h `_WIN32` 内声明，cui_rect 坐标客户区像素）。
  - `cui_app_desc` 增 `self_caption` 开关（main.c 主窗 Win 置真、欢迎窗保持系统标题栏）。
  - 新增 `src/fc_chrome_win32.c`：标题条 32px 流式首元素（main.c 布局零改动，下方工具条/主布局/状态栏自然顺延）；≡＝`cui_menu_begin` 弹层锚点，展开后七菜单合并浮层（分组标题＋逐项禁用/勾选/特殊项回调）；标题文案"方寸C · 工作区名"；右侧三钮（—/□/✕）经 `PostMessageW(WM_SYSCOMMAND)` 走既有过渡动画路径；命中区每帧上报。
  - main.c：帧回调 user 改传 app（自绘标题条取原生句柄）；`draw_frame` Win 分支首调标题条替代窗内菜单栏。
  - Makefile：`WIN_BRIDGE` 规则（坑：初版误置于 Darwin 分支内，CROSS=win 时为空，链接缺符号；已移入 win 分支）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0010-cross-platform-self-drawn-titlebar.md` | 四端自绘决策 | 已生成 |
| `tasks/0130-cross-platform-titlebar.md` | 本记录 | 已生成 |
| `docs/decisions/0010-cross-platform-self-drawn-titlebar.md` | 四端自绘决策 | 已生成 |
| `third_party/cui/cui.c`／`cui.h` | 五处 win32 补丁＋命中区上报 API＋desc 开关 | 已修改 |
| `src/fc_chrome_win32.c` | 自绘标题条＋≡ 合并折叠菜单 | 已生成 |
| `src/fc_chrome.h` | win32 绘制声明 | 已修改 |
| `src/main.c` | desc 开关、帧回调 user、draw_frame 分发 | 已修改 |
| `Makefile` | WIN_BRIDGE 规则与链接 | 已修改 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 本机构建 | `make -j8` | 通过 | 零告警零错误（CUI 既有 4 告警不涉 Win 补丁） |
| Windows 交叉编译 | `make CROSS=win -j8` | 通过 | 零新告警；`build/win/fangcun.exe` 3.5MB 产物生成 |
| 全量回归无新增失败 | `run_tests2.sh` | 通过 | `pass=38 fail=1`（仅 terminal_test 已知负载抖动），串行复跑 PASS；有效合计 39/39 与基线一致 |

## 遗留问题及受影响场景

- Win 实机验收（拖动/双击缩放/贴边 Snap/最大化/命中区/DPI/Win7 Aero 两态）未在本机执行——无 Windows 环境，按 AGENTS.md 标"未测试"，待验证步骤已列入 0010 决策验收门槛。
- 折叠菜单焦点处理（Esc 收起、键盘导航）未实机按键实测；`cui_menu_begin` 弹层自带 Esc 收起逻辑（cui.c:1199 范式），预期可用。
- 标题条与系统工具栏的视觉细节（按钮尺寸 36px、标题字号 13）未经实机目测微调。

## 交付记录

- 提交两笔：`8c7502e` docs(chrome)（0010 决策文档）、`bfa1304` feat(chrome)（CUI 五处补丁、fc_chrome_win32.c、fc_chrome.h、main.c 接线、Makefile、本记录），阶段 2a 落码；全量回归 39/39，未推送远端。
