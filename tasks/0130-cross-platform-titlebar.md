# 任务：自绘标题栏四端统一（0130，0010 决策，0009 阶段 2 起）

状态：部分完成（阶段 2a Win＋2b macOS 已落码；阶段 3 Linux 暂缓——本机无 SDL2 头、Makefile 不支持 Linux 构建，用户 2027-01-02 定案暂缓）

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
- 2027-01-02（阶段 2a 落码，Windows）：
  - CUI 五处补丁（记账"0130"）：`WM_NCCALCSIZE`（自绘开关开时返回 0，最大化按 `IsZoomed` 收缩到显示器工作区防盖任务栏）；`WM_NCHITTEST`（≡ 钮与窗口控制条→HTCLIENT 走输入管线，标题条其余区→HTCAPTION 可拖动/双击缩放，未最大化时边缘 6×scale px 逐区判定 resize）；`WM_GETMINMAXINFO`（自绘时最小尺寸不加回框）；`cui__win32_frame`（自绘时返回零矩形，placement 存取数学两侧一致不漂移）；建窗/`set_size` 换算跳过 `AdjustWindowRectEx`；`cui__win32_dark_titlebar` 三处调用点（建窗/`cui__plat_theme_native`/`WM_SETTINGCHANGE`）自绘时跳过。命中区每帧上报 API `cui_app_set_caption_regions`（cui.h `_WIN32` 内声明，cui_rect 坐标客户区像素）。
  - `cui_app_desc` 增 `self_caption` 开关（main.c 主窗 Win/macOS 置真、欢迎窗保持系统标题栏）。
  - 新增 `src/fc_chrome_win32.c`：标题条 32px 流式首元素（main.c 布局零改动，下方工具条/主布局/状态栏自然顺延）；≡＝`cui_menu_begin` 弹层锚点，展开后七菜单合并浮层（分组标题＋逐项禁用/勾选/特殊项回调）；标题文案"方寸C · 工作区名"；右侧三钮（—/□/✕）经 `PostMessageW(WM_SYSCOMMAND)` 走既有过渡动画路径；命中区每帧上报。
  - main.c：帧回调 user 改传 app（自绘标题条取原生句柄）；`draw_frame` Win 分支首调标题条替代窗内菜单栏。
  - Makefile：`WIN_BRIDGE` 规则（坑：初版误置于 Darwin 分支内，CROSS=win 时为空，链接缺符号；已移入 win 分支）。
- 2027-01-02（阶段 2b 落码，macOS）：
  - CUI cocoa 补丁（记账 0130）：`self_caption` 时窗口样式加 `NSWindowStyleMaskFullSizeContentView`、`titleVisibility = NSWindowTitleHidden`、`titlebarAppearsTransparent = YES`；`CUIPlat.capH` 带高（init 时按 desc 置 32）。`mouseDown` 带区路由：带内按下→记录起点并进入拖动态（AppKit 无公开 performDrag，手动 `setFrameOrigin` 按 `[NSEvent mouseLocation]` 平移，mouseDragged 续拖）；0.4s 内同点二次按下→`zoom:nil` 双击缩放；`mouseUp` 结束拖动态。带外行为不变。红绿灯原生命中不受影响（NSWindow 自带）。
  - `fc_chrome_macos_draw_title_bar`（fc_chrome_macos.m）：32px SURFACE 底色矩形＋左端 80px 让位（红绿灯）＋标题文案"方寸C · 工作区名"，每帧 `cui_app_set_caption_band` 上报带高。
  - main.c：`self_caption` macOS 主窗同样置真（`__APPLE__ && !CUI_NO_APP`）；draw_frame 分发加 macOS 分支；**坑：模态对话框重入路径（run_workspace_phase:7323）以 NULL user 直调 draw_frame，user==NULL 时跳过标题条绘制（否则 `(__bridge CUIPlat *)NULL->plat` 崩溃，实测 rc=139 已修）**。
  - **重叠事故与根因（2b 后续，用户实机截图两次驳回）**：上述“NULL user 跳过标题条”守卫方向即错——主工作区循环每帧都传 NULL（并非仅模态重入），`if (app)` 取的是被 `cui_app *app = user` 遮蔽的形参，标题条在主窗恒不绘制、工具条顶到原生红绿灯下；`fc_chrome_macos.m` 侧换 `cui_row` 推进流光标的两版修复（含 49c9bc1）都因此无效。定案改法：`draw_frame` 不再用 user 形参取 app，直接用文件级全局 `app`（2830 行，工作区阶段内恒存活，窗口重建时同步替换），Win/macOS 两分支同修。教训：**验证“是否绘制”必须以真机或至少真主循环路径的帧缓冲为准，冒烟读数误读一次直接把无效修复记成通过**。
  - 教训：改 cui.c 后跑回归前必须 make 重建——回归链预编译 cui.o，两轮并行跑都链到旧产物假红（run0130b 19/20、run0130c 21/18 均为此因）。
  - **无头链接坑（实测三轮才定位）**：测试直include cui.c（CUI_NO_APP 桩掉 app 层，cocoa 后端整段编译出去），而 fc_chrome_macos.o 引用真实符号 `cui_app_set_caption_band` → 链接报 undefined。修法：带高上报从 .m 移到 main.c 调用点（已有 `!defined(CUI_NO_APP)` 守卫），平台后端对象不引用 app 层符号。fc_chrome_win32.o 无此问题（WIN_BRIDGE 仅 CROSS=win 链接，不进本机测试链）。

- 2027-01-02（重叠事故修复）：见验证表“macOS 标题栏红绿灯与工具条重叠”行，根因为 draw_frame 遮蔽全局 app，修复提交 `5bf6a45`。
- 2027-01-02（2b 顶栏改 IDEA 式单行，用户驳回双行方案）：
  - 用户实机验收指出 32px 标题行＋下方工具条双行布局等于又造了一条原生标题栏，要求学 IDEA：红绿灯右侧同行直接续排工具按钮。
  - main.c draw_frame macOS 分支重构：删除独立标题行（`fc_chrome_macos_draw_title_bar` 连同 fc_chrome.h 声明一并移除），改为 `cui_row "fc-mac-topbar"`（pad_left=80 让位红绿灯、pad_right=12）行内先 `draw_toolbar` 再右端标题文案；带高上报改 36（工具条行高 control_sm 30＋pad_y 3×2）；新增 `toolbar_in_row` 标志避免工具条重复绘制，Win/无头路径行为不变。
  - CUI cocoa 补丁 0130 追加（带区点击/拖动分流）：`mouseDown` 带内先注入位置，若上帧命中态 `ui->hot` 非空（带内有交互件，即工具条按钮）则按普通点击投递给 CUI 输入管线，空白处才进拖动/双击缩放；`mouseUp` 改为仅当 `capDragging` 时吞掉释放并复位（顺带修复旧版“带外释放不清拖动态，后续移动持续拖窗”的隐患）。
- 2027-01-02（红绿灯垂直居中，`a0be3f8`）：用户实机对比 IDEA 指出红绿灯贴顶（灯中心 window y≈14，行中心 18）。像素复测澄清工具按钮本已行内居中，偏的是灯——原生标题栏高 28 固定所致。备选路线 `NSTitlebarAccessoryViewController` 撑高标题栏经独立探针证伪（灯位置不受 accessory 高度影响）；采用 `cui__plat_wait` 每帧 `updateWindows` 后把 `NSTitlebarView` 下移 `(capH-28)/2` 的幂等修正（全屏跳过）。探针实测：修正后灯中心 18.0、`hitTest` 命中区随视图跟随、resize 与 miniaturize 往返后保持。
- 2027-01-02（居中复验与拖动改造）：用户再次驳回（新截图灯中心仍 ≈14）并报告自绘带拖动卡顿有虚影。
  - 居中定位：临时环境开关插桩真 app 的 `cui__plat_wait`，实测帧模型 `NSTitlebarView` 落位 −4（want −4）、灯 top=10 center=18；`cacheDisplayInRect` 渲染色扫描与最终 `screencapture -l` 实拍窗口两轮复核一致——灯红圈 device y 24–47（中心 35.5@2x，window 17.75），六个工具图标字形中心 35.0–35.5，**同轴**。结论：现编译产物居中已生效，用户截图特征（灯中心 13.75/14.25、窗口顶 device 8）与 a0be3f8 之前的旧二进制完全吻合，判为旧包实测。插桩已移除。
  - 拖动虚影根因与改法：旧实现手动 `setFrameOrigin` 逐事件平移窗口，非系统合成，产生滞后与幻影。改用 `performWindowDragWithEvent:`（macOS 10.11+，系统拖窗会话）承接按下事件；双击缩放弃手动 0.4s 计时改判 `e.clickCount >= 2` → `zoom:nil`；随之删除 `capDragging/capTapTime/capTapPoint/capDragStart/capDragOrigin` 状态。`mouseUp` 改为无按压态时只更新位置不注入释放（拖窗会话结束后可能投递的空释放防假按下）；`mouseDragged` 回归纯位置注入。
- 2027-01-02（切语言/主题后红绿灯回弹上移的根因与修法）：用户报告初开正常、切一次语言或主题后灯上移。独立探针（/tmp/fc0130b/probe5.m）复现：`setTitle:` 触发 AppKit 把灯按钮**按容器（而非已下移的 NSTitlebarView）重摆**回原生位（中心 14），而 `NSTitlebarView.origin.y` 保持 −4 不变——每帧修正只比对视图原点，守卫失明、永不回补；resize 之所以能顺带修复，是因它同时把视图 origin 归零触发了重判。appearance 单切在探针中不复现（按钮位不动），真 app 的主题路径触发同族重布局时由同一按中心纠偏兜底。修法（cui__plat_wait）：保留视图下移，另按三盏灯**相对窗口的实际中心**与 capH/2 比对（0.25 容差），偏差即在各自父视图内平移按钮 frame（flip 感知）。probe6.m 验证 setTitle、titleVisibility 往返、resize 三种扰动均次帧恢复 18.0 并保持；灯在纠偏位仍可命中（hitTest 随按钮 frame）。真 app 实拍复核稳态灯/图标中心 device 35.5 同轴不变。

- 2027-01-03（macOS 顶栏右端改右侧按钮组，用户新需求）：顶栏不再显示“方寸C/C++ · 工作区路径”文案，右端改画 IDEA 式按钮组：← →（导航历史占位，应用尚无回退/前进动作，**只绘制不接线**）、三枚面板开关、竖分隔线、齿轮（选项）。左侧原工具条按钮不动。
  - 面板钮图标：解包内嵌 Lucide 子集（DEFLATE 30927B→58504B，cmap 168 枚与 cui.h 宏一一对应）确认**缺 panel-bottom/panel-right 字形**，三枚统一以矢量原语补画（`fc_tray_panel_button`：圆角矩形描边 1.4pt＋靠边 4.6pt 填充条，选中态换 ACCENT）；命中区为空图标钮本体（`cui_icon_button(ui, "", .width=30)`），图标经 `cui_draw_rect_border/cui_draw_rect` 叠绘于 `cui_last_rect`、不占布局。
  - 接线：左钮→`FC_ACTION_TOGGLE_PROJECT_PANEL`、底钮→`FC_ACTION_TOGGLE_OUTPUT`、右钮→`FC_ACTION_TOGGLE_AGENT`、齿轮→`FC_ACTION_OPTIONS`；tooltip 复用既有键（SHOW/HIDE_PROJECT_PANEL、OUTPUT、AGENT_PANEL/CLOSE、OPTIONS），同帧互不相同。顶栏行加 `justify=BETWEEN`＋嵌套 `fc-mac-tray` 行实现右对齐。
  - 验证：冒烟帧缓冲——左工具条 x192–904 原样；右端六件 x1986–2357 依次落位，中心 device 35.5 与左工具条同轴；分隔线 device x2306–2307 高 18pt；三枚面板钮 ASCII 形状复核（左/底/右填充条方位正确）；x904–1986 之间无残留标题文案。点击路由与实机观感未测（同带内既有按钮机制）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0010-cross-platform-self-drawn-titlebar.md` | 四端自绘决策 | 已生成 |
| `tasks/0130-cross-platform-titlebar.md` | 本记录 | 已生成 |
| `third_party/cui/cui.c`／`cui.h` | win32 五处补丁＋cocoa 自绘补丁＋两平台上报 API＋desc 开关 | 已修改 |
| `src/fc_chrome_win32.c` | Win 自绘标题条＋≡ 合并折叠菜单 | 已生成 |
| `src/fc_chrome_macos.m` | macOS 系统菜单桥接（单行顶栏改造后标题条绘制函数已移除，布局内联 main.c） | 已修改 |
| `src/fc_chrome.h` | win32/macos 绘制声明 | 已修改 |
| `src/main.c` | desc 开关、draw_frame 分发（macOS 单行顶栏内联）、全局 app 取用修复 | 已修改 |
| `Makefile` | WIN_BRIDGE 规则与链接 | 已修改 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 本机构建 | `make -j8` | 通过 | 零告警零错误（CUI 既有 4 告警不涉 Win 补丁） |
| Windows 交叉编译 | `make CROSS=win -j8` | 通过 | 零新告警；`build/win/fangcun.exe` 3.5MB 产物生成 |
| macOS 冒烟（2b） | `CUI_SCREENSHOT`＋`FC_SMOKE_WORKSPACE` 直落工作区 | 通过 | rc=0；截图顶部 32px 带 SURFACE 底色，带内检测到标题文字像素；rc=139 崩溃（模态重入 NULL user）已修（后证实该守卫路线本身有误，见下行） |
| macOS 标题栏红绿灯与工具条重叠 | 根因排查＋`CUI_SCREENSHOT` 像素分析 | 通过 | **首修（49c9bc1）无效**：真因是 `draw_frame` 首行 `cui_app *app = user;` 遮蔽全局 app，而主循环 `run_workspace_phase` 每帧以 `user=NULL` 直调 `draw_frame`（main.c:7323），`if (app)` 恒假——主窗从未绘制标题条行、工具条始终顶在 y=0 红绿灯下；此前冒烟"工具条从 y=36 起"系像素误读。改法：`draw_frame` 弃用 user 形参、直接用全局 `app`（工作区阶段内恒存活，模态重入亦可安全取用）。复验：冒烟帧缓冲 x=1900 列背景于 device y=64（window 32）由标题条 SURFACE(24,24,24) 切至工具条底(18,18,18)，标题文字仅现于 x≥160（左缘 80px 让位），工具条图标 device y=87–111（window 43+），完全落在 32px 带下方 |
| 全量回归无新增失败 | `run_tests2.sh`（重建后） | 通过 | `pass=38 fail=1`（仅 terminal_test 已知负载抖动），串行复跑 PASS；有效合计 39/39 与基线一致 |
| macOS IDEA 式单行顶栏 | `CUI_SCREENSHOT` 像素分析（单行改造后） | 通过 | 冒烟帧缓冲：工具条图标仅现于 device y=0–72（window 0–36 单行）且 x≥160（左缘 80px 红绿灯让位区无内容）；标题文案同行右端（x1500+）；y=72 起无第二行图标；行底分隔线 device y=70–71。带内按钮点击/空白拖动为代码路径验证，实机鼠标操作未测 |
| macOS 红绿灯垂直居中 | 独立探针＋真 app 插桩＋`screencapture -l` 实拍窗口 | 通过 | 探针：修正后灯中心 window y=18.0、`hitTest` 命中 `_NSThemeCloseWidget` 随视图移动、resize/miniaturize 往返不回弹；accessory 撑高备选路线实测无效已弃。真 app 实拍（最终构建）：灯红圈 device y 24–47（中心 35.5@2x≈window 17.75），工具图标字形中心 35.0–35.5，同轴。用户两轮驳回截图（灯中心 ≈14）经比对为 a0be3f8 之前旧二进制特征，须以最新构建复核实机观感 |
| macOS 顶栏拖动平滑性 | 代码路径改造（手动 `setFrameOrigin` → `performWindowDragWithEvent:`）＋冒烟/回归 | 未实测 | 系统合成拖窗为 AppKit 公开 API（10.11+），机制上消除手动平移的虚影与滞后；拖动流畅度、双击缩放（`clickCount`）与带内按钮点击须实机操作确认 |
| macOS 切语言/主题后灯回弹 | 独立探针复现＋修复复测（/tmp/fc0130b/probe5、probe6）＋真 app 实拍 | 通过（探针级） | 复现：`setTitle:` 后灯中心回 14 而视图 origin 不变（旧守卫失明）；修复后 setTitle、titleVisibility 往返、resize 三扰动均次帧恢复 18.0 并保持；真 app 稳态实拍灯/图标同轴 device 35.5。真 app 内实际点选项窗切语言/主题的端到端操作未测（本机无法注入 UI 事件），须实机确认 |
| macOS 顶栏右端按钮组 | `CUI_SCREENSHOT` 像素分析＋ASCII 形状复核 | 通过（布局级） | 六件 x1986–2357 右对齐落位、中心 device 35.5 与工具条同轴；三枚自绘面板钮填充条方位正确；标题文案已移除无残留；← → 占位未接线属预期。点击生效与选中态刷新未实机点击实测 |

## 遗留问题及受影响场景

- Win 实机验收（拖动/双击缩放/贴边 Snap/最大化/命中区/DPI/Win7 Aero 两态）未在本机执行——无 Windows 环境，按 AGENTS.md 标"未测试"，待验证步骤已列入 0010 决策验收门槛。
- macOS 拖动/双击缩放/红绿灯命中为代码路径＋冒烟截图验证，未实机鼠标操作实测；**单行顶栏的带内交互件点击（`ui->hot` 分流）同样未实机点击实测**——冒烟帧缓冲不含原生红绿灯且无输入注入，只能证明布局，点击路由须实机确认；**红绿灯垂直居中已由实拍窗口复核同轴（见验证表），但用户两轮驳回截图对应旧二进制，须以最新构建重测确认**；**顶栏拖动改 `performWindowDragWithEvent:` 后平滑性/双击缩放/带内点击均待实机确认**；深浅主题切换后标题条底色跟随（绘制侧每帧重画，预期即时）未实机切换实测。
- 阶段 3（Linux）暂缓：用户 2027-01-02 定案——本机无 SDL2 头（`brew` 未装 SDL2）、Makefile 明确不支持 Linux 构建（`$(error)`），CUI Linux 走 SDL2 后端，自绘所需的去装饰/拖动/窗口钮补丁盲写无法验证。待有 Linux 构建环境时再实施：fc_chrome_linux.c（复用折叠菜单渲染）＋CUI SDL2 后端补丁（SDL_SetWindowBordered 去装饰、手动拖动、`_NET_WM_MOVERESIZE` 贴边、Wayland xdg-decoration 限制如实记录）。0010 决策第五节已按此口径修正。
- 折叠菜单焦点处理（Esc 收起、键盘导航）未实机按键实测；`cui_menu_begin` 弹层自带 Esc 收起逻辑（cui.c:1199 范式），预期可用。
- 标题条与系统工具栏的视觉细节（按钮尺寸 36px、标题字号 13）未经实机目测微调。

## 交付记录

- 提交四笔：`8c7502e` docs(chrome)（0010 决策文档）、`bfa1304` feat(chrome)（阶段 2a：CUI win32 五处补丁、fc_chrome_win32.c、Makefile）、`4c07c89` feat(chrome)（阶段 2b：CUI cocoa 自绘补丁、fc_chrome_macos_draw_title_bar、main.c 接线）、`49c9bc1` fix(chrome)（macOS 标题栏移除 cui_draw_rect 改用 cui_row 推进流光标——后被证实未触及真因，形态改动保留）；全量回归 39/39、macOS 冒烟通过，未推送远端。
- 追加一笔：`5bf6a45` fix(chrome)（draw_frame 弃用 user 形参改用全局 app，修复主窗标题条恒不绘制、工具条被原生红绿灯遮挡；用户实机截图两次驳回后定位的真因）。本记录同批修订验证表与实施坑位。
- 追加一笔：`32c46bf` feat(chrome)（用户驳回“红绿灯独占一行等于多一条原生标题栏”，顶栏改 IDEA 式单行：红绿灯让位 80px＋工具条同行＋标题右端；CUI cocoa 带区按 ui->hot 分流点击/拖动，并修复带外释放不清拖动态；回归有效 39/39、CROSS=win 通过、冒烟单行像素复核）。另有 `fc9b42b` chore(main)（过时注释更正）。
- 追加一笔：`a0be3f8` fix(chrome)（红绿灯垂直居中：cui__plat_wait 每帧下移标题栏视图 (capH-28)/2，探针验证命中区与持久性；accessory 撑高路线证伪未采用）。回归有效 39/39、CROSS=win 通过、冒烟布局无回归。均未推送远端。
- 追加一笔：`58331cf` fix(chrome)（macOS 顶栏拖动改 performWindowDragWithEvent: 消除虚影；红绿灯居中真 app 实拍复验同轴，用户驳回截图判定为旧二进制；回归有效 39/39、CROSS=win 通过、冒烟无回归；未推送远端）。
- 追加一笔：`0a53e2e` fix(chrome)（切语言/主题后红绿灯回弹修复：守卫改按灯实际中心纠偏按钮 frame；探针三扰动次帧恢复，真 app 端到端切换操作待实机确认；回归有效 39/39、CROSS=win 通过；未推送远端）。
- 2027-01-03 推送：`2c8601c..7637456` 共 19 笔（0130 全链）依次快进推至 origin（GitHub）、gitee、gitcode，三端 ls-remote 复核均落 `7637456`；此前交付记录各行"未推送远端"自本笔起失效。
- 追加一笔：`0b8bbcd` feat(chrome)（macOS 顶栏右端按钮组替代标题文案：三枚矢量面板钮＋齿轮接线、← → 占位；回归有效 39/39、CROSS=win 通过；未推送远端）。
- 2027-01-03 推送：`f015315..f5dc5f3` 共 7 笔（含 0130 的 `0b8bbcd`/`b73c6ff`/`cc23daf`/`bfbda82` 与 0131 的 `5bb29b9`/`90be1a5`/`f5dc5f3`）依次快进推至 origin（GitHub）、gitee、gitcode，三端 ls-remote 复核均落 `f5dc5f3`，gitcode 钩子检查 PASSED；上述各行"未推送远端"自本笔起失效。
- 2027-01-03 旧产物假象复核：用户截图仍显示标题文案，排查发现 `build/main.o` 与 `src/main.c` 修改时间同秒（此前 `git stash` 基线编译后恢复源码所致），`make` 判定无需重建，交付的 `build/fangcun` 实为改动前链接产物（`strings` 无 `fc-mac-tray`）。强制重建后 `strings` 含 `fc-mac-tray`，冒烟帧 x1986–2354 六件按钮暗色笔画在位、右端无长条文字连排，确认代码本身无问题；需重启程序方可看到新界面。教训：`git stash` 前后编译过再恢复时，必须 `touch` 源文件或显式重建再核验产物。
- 2027-01-03（顶栏按钮色阶微调，用户新需求）：右端按钮组除齿轮外五件变浅——← → 加 `.color = CUI_COLOR_TEXT_MUTED`，`fc_tray_panel_button` 未选中色由 `TEXT_SECONDARY` 改 `TEXT_MUTED`（选中态仍 `ACCENT`、齿轮仍默认前景色）。冒烟帧逐件取样：五件最暗像素 RGB(118,118,118)、齿轮 (11,11,11)，分档生效；改动均在 `__APPLE__` 守卫内，不参与无头用例编译，回归首轮 2 项并行抖动、复跑零 FAIL。选中态高亮实机观感未实测。
