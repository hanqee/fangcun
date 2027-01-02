# 0010 自绘标题栏四端统一（修订 0009 的 macOS 与 Linux 定案）

状态：已定案，待实施

## 背景与诉求

用户（2027-01-02 定案）要求：Windows 7/10/11、macOS、Linux 三端拥有**同样的自绘标题栏**，除 macOS 菜单保留在全局系统菜单栏（0129 已落地）外，标题栏外观与行为四端一致。

0009 原有定案为：macOS 标题栏保留原生红绿灯与原生标题行、Linux 第一阶段不动原生装饰。本决策**修订**该两处：macOS 改为自绘标题条（保留原生红绿灯），Linux 提前到与 Windows 同期实施自绘。0009 的其余内容（统一接口、菜单模型、Windows 五处补丁、IDEA 式标题条形态、阶段制验收）继续有效。

## 决策内容

### 一、统一外观与行为边界

- 标题条统一形态（单行）：`[≡ 菜单（仅 Win/Linux）] [方寸C · 工作区名] …… [窗口控制]`；macOS 无 ≡（菜单在全局菜单栏），其余外观一致。
- **外观统一可做到，行为统一不可完全做到**：Windows 靠 Win32 消息完整接管；macOS 靠 fullSizeContentView 接管但拖动/双击缩放需自行把命中事件还给系统；Linux X11 靠 WM 提示去装饰 + `_NET_WM_MOVERESIZE`，Wayland 依赖合成器支持 `xdg-decoration` 协议（不支持时无降级方案，只能退回有装饰或没装饰二选一）。
- 每平台行为差异如实记录进各自验收模板，不以"外观一致"冒充"行为一致"。

### 二、macOS：fullSizeContentView 自绘标题条（新增工作量中等）

- CUI cocoa 后端打补丁（Fangcun patch 记账路线，同 0110/0129 先例）：窗口样式加 `NSWindowStyleMaskFullSizeContentView`、`titleVisibility = NSWindowTitleHidden`、`titlebarAppearsTransparent = YES`，内容区延伸到标题栏下，标题条区域由 fc_chrome 绘制。
- **保留原生红绿灯**（不自己画窗口按钮），拖动/双击缩放靠命中区把事件还给系统——这是行为保真的关键。
- 全局菜单桥接（0129 的 fc_chrome_macos.m）与窗口标题栏正交，不受影响。
- 风险：透明标题栏后系统不再自动加深色底，深色主题需自行绘制底色；hit-test 写错会丢"拖窗口"手感；震动效果（NSVisualEffectView）可选，非验收项。

### 三、Windows：沿用 0009 阶段 2 定案

- CUI 库内五处补丁（WM_NCCALCSIZE 归零、WM_NCHITTEST 逐区判定、WM_GETMINMAXINFO 换算修正、cui__win32_frame 三处感知开关、跳过 0110 深色标题栏补丁）不变。
- Win7 无 DWM 阴影缺失属预期；Aero 开/关两态、DPI 三档进验收模板。
- 0129 教训迁移：验收模板按"过渡帧"设计（最大化/还原过渡帧的命中区是已知易错点），不只测稳态。

### 四、Linux：提前实施（X11 先行，Wayland 视合成器实测）

- X11：`_MOTIF_WM_HINTS` 去 WM 装饰，自绘标题条；拖动/缩放走 `_NET_WM_MOVERESIZE` 根窗口消息（蹭 WM 贴边对齐行为）；关闭/最小化按钮自绘。
- Wayland：`xdg-decoration` 请合成器关服务端装饰后自绘；输入坐标为面局部坐标，命中区反而简单；不支持该协议的合成器明确记录差异。
- 0009 阶段 4"是否补真自绘装饰"随本决策提前消化：Linux 自绘不再是"视效果另议"，而是本决策的一部分。

### 五、实施顺序与验收门槛

| 阶段 | 内容 | 验收门槛 |
| --- | --- | --- |
| 2a | Windows 五处补丁 + 自绘标题条 + ≡ 折叠菜单 | Win11 T01–T11；Win7 Aero 开/关两态模板；placement 存取不漂移 |
| 2b | macOS fullSizeContentView 自绘标题条 | 拖动/双击缩放/红绿灯/深浅主题底色；深浅切换即时；全局菜单不受影响 |
| 3 | Linux X11 自绘标题条 + ≡ 折叠条 | **暂缓**（2027-01-02 用户定案：本机无 SDL2 头、Makefile 不支持 Linux 构建，待有 Linux 环境再实施） |
| 4 | （原 0009 阶段 4） | 已并入 3，不再单列 |

每阶段独立可验收、可回退；阶段 2a 先行（风险最集中且已定案）。

## 风险与边界

- macOS 自绘后原生标题行消失，"方寸C · 工作区名"文案由 fc_chrome 绘制，工作区名变化需即时刷新（同 0129 的"同值不推送"教训，绘制侧无此问题但刷新链路要实测）。
- Linux Wayland 的 xdg-decoration 兼容性以实测记录为准，不宣称普遍支持。
- 本决策不宣称任何平台已支持；各平台兼容性以实测记录为准（AGENTS.md 验证要求）。

## 关联

- 决策：0009（统一外壳接口与分平台路线，本决策修订其二、五节）、0001、0003、0083。
- 补丁记账先例：0110（标题栏主题同步）、0129（macOS 菜单桥接）。
- 验收模板：`docs/win11-custom-titlebar-acceptance-template.md`（Win11）；Win7 与 macOS/Linux 模板随各阶段新建。
- 任务记录：`tasks/0130-cross-platform-titlebar.md`。
