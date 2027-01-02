# 0009 统一窗口外壳接口与自绘标题栏分平台路线

状态：已定案，未实施

## 背景与诉求

用户（2027-01-02 定案）要求：

1. 自绘标题栏采用**统一的上层接口**，下层按 macOS／Windows／Linux 分别实现，不再按平台各写一套散乱分支；
2. macOS 像 IDEA 那样把菜单放到系统顶部全局菜单栏，窗口标题栏不再显示菜单栏；
3. Windows 与 Linux 的菜单默认折叠，用户触发后再在标题栏上展示（IDEA 式折叠菜单）；
4. 标题栏展示元素的取向在 IDEA 新 UI 与 TRAE 之间定夺，**已定案取 IDEA 式**（见下文第四节）。

既有规划（先 macOS → 再 Win32 本地补丁 → Linux 视效果决定）继续有效，本文档把它收拢到统一接口之下并定案交互形态。

## 现状事实

- 主窗当前为原生标题栏；菜单栏由 `draw_menubar`（src/main.c）经 CUI `cui_menu_bar` 画在内容区顶部，`draw_frame` 每帧先画菜单栏再画工具条、主布局、状态栏。
- 菜单内容直接内联在立即模式调用里（七个顶层菜单：文件、编辑、视图、运行、Git、工具、帮助，0083 S3 定案），无法复用给原生 NSMenu 或折叠弹层。
- CUI v1.5.0 无自绘标题栏 API：建窗样式硬编码 `WS_OVERLAPPEDWINDOW`，窗口过程闭合在库内。12-31 调研已定案 Win32 走**库内本地补丁**路线（保留 `WS_CAPTION|WS_THICKFRAME`，`WM_NCCALCSIZE` 归零客户区 + `WM_NCHITTEST` 逐区判定），否决应用层 `SetWindowLongPtrW` 子类化（与库内 frame 换算打架导致 placement 漂移）。
- CUI cocoa 后端已建最小原生应用菜单（About/Quit 级别），是全局菜单栏桥接的起点。
- 主题同步：0110 补丁已让 Win10 1809+/Win11 原生标题栏跟随深浅主题；Win7 上标题栏深浅由系统配色决定、应用无法编程改变，属平台限制。自绘后该补丁对应分支（`cui__win32_dark_titlebar`）跳过。
- Win11 自绘顶栏已有空白验收模板 `docs/win11-custom-titlebar-acceptance-template.md`（T01–T11）。
- 欢迎窗（1100×720，版式冻结）无菜单栏与状态栏，不在本决策范围内；窗口外壳只挂主窗。

## 决策内容

### 一、上层接口：`src/fc_chrome.[ch]`

新增窗口外壳模块，把标题栏、菜单栏、窗口控制按钮统一抽象为**内容模型 + 呈现策略**两层。

**1. 菜单内容模型化（地基）**

把 `draw_menubar` 内联的菜单内容抽成声明式模型：

```
fc_menu_model
  └ 顶层菜单数组（顺序即呈现顺序）
       └ 菜单项：文案键（i18n key）、快捷键提示键、fc_action id、
                  disabled/checked 谓词、分隔符
```

- 模型只存 action id 与谓词，状态每帧求值，保持立即模式语义；命令派发仍走 `perform_action` 单入口，不新增第二条命令路径。
- `draw_menubar` 改为“从模型渲染”，`tests/menus_rework_test.c` 现有断言作为回归闸门。

**2. 平台无关接口（示意，签名以实施为准）**

```c
typedef enum {
    FC_CHROME_NATIVE_MENUBAR,  /* macOS：菜单在系统菜单栏，窗内不画 */
    FC_CHROME_SELF_DRAWN,      /* Windows：自绘标题条 + 折叠菜单 */
    FC_CHROME_NATIVE_DECOR     /* Linux 过渡：保留 WM 装饰，折叠菜单画在内容条 */
} fc_chrome_mode;

fc_chrome_mode fc_chrome_mode(void);
void fc_chrome_draw(cui_ctx *ui, const fc_menu_model *model);   /* 自绘模式的标题条 */
void fc_chrome_sync_menu(const fc_menu_model *model);           /* macOS 桥接 NSMenu */
void fc_chrome_report_caption_regions(cui_ctx *ui);             /* Win 每帧上报命中区 */
```

**3. 平台后端**：`fc_chrome_macos.m`／`fc_chrome_win32.c`／`fc_chrome_linux.c`，Makefile 按平台挑选编译；平台差异集中收口在本模块，禁止再向 main.c 添加标题栏相关 `#ifdef`。

### 二、macOS：菜单上移系统菜单栏

- 扩展 CUI cocoa 后端的最小原生菜单：按 `fc_menu_model` 构建 NSMenu，用 `NSMenuDelegate.menuNeedsUpdate` 在菜单展开瞬间从模型重建，避免逐帧同步。
- **快捷键单通道**：原生菜单项带 key equivalent 后与 `fc_shortcut_poll` 冲突。定案：macOS 上系统菜单承载的快捷键统一由原生菜单派发，`fc_shortcut_attach` 对相应键位让位；须逐项验证不双触发、不丢键。
- 语言切换（中英）与开发者模式开关变化时重建 NSMenu 顶层结构。
- 标题栏本体保留原生红绿灯与原生标题，**不引入** fullSizeContentView；菜单上移后窗内菜单栏一行消失，纵向空间归还编辑器。

### 三、Windows：库内补丁 + 自绘标题条 + 折叠菜单

- 沿用已定案的五处补丁清单：
  1. `WM_NCCALCSIZE`（wParam=TRUE）返回 0 铺满客户区，最大化时按 `IsZoomed` 以工作区收缩防盖任务栏；
  2. `WM_NCHITTEST` 逐区判定（按钮区 HTCLIENT 走 CUI 输入管线、空白标题区 HTCAPTION、边缘 HTLEFT 等），命中区由应用逐帧上报（新增如 `cui_app_set_caption_regions` 的 API，因立即模式布局逐帧可变）;
  3. `WM_GETMINMAXINFO` 的 `AdjustWindowRectEx` 换算在 NC 归零后修正，补 `ptMaxTrackSize` 约束；
  4. `cui__win32_frame` 三处调用（建窗换算、placement 存取、跨 DPI 重摆位）感知开关，否则位置逐次漂移；
  5. `cui__win32_dark_titlebar` 自绘后跳过。
- 补丁全部走 Fangcun patch 记账路线（同 0110），不改上游语义。
- 折叠菜单定案为 IDEA 新 UI 行为：标题条左端 `≡` 按钮，点击弹出**单一合并菜单浮层**（一个弹层内按顶层菜单分组列出全部条目），不把七个标签平铺回标题栏；Alt 或 `≡` 展开，Esc 逐级收起。`cui_menu_bar` 现有 Alt 键盘导航逻辑可参考，折叠态焦点处理须重写并单独测试。
- 验收：Win11 用既有 T01–T11 模板；补一份 Win7 模板，Aero 开／关两态分别实测——无 DWM 时阴影与圆角缺失属预期行为，只验拖动、贴边（Aero Snap）、最大化/还原、双击标题栏、命中区与 DPI（96/120/144）。

### 四、标题栏元素取向：IDEA 式（已定案）

比较对象：IDEA 新 UI（菜单折叠按钮 + 项目名 + 运行控件 + 右侧少量动作）与 TRAE（logo 钮 + 项目下拉 + 搜索 + 右侧满配动作）。定案取 IDEA 式，理由：

1. **一致性**：0083 欢迎页、0007 设置窗、面板布局均已按 IDEA 对齐，菜单折叠交互亦定案 IDEA 行为；标题栏改走 TRAE 式会使整窗风格分裂。
2. **信息量匹配**：TRAE 标题栏承载搜索、Agent、登录等动作是因为其产品动作多；方寸C 已有独立工具条承载运行/调试/缩放，信奥机房场景下标题栏应当克制。
3. 吸收 TRAE 的一点长处：项目名 + 下拉置于左端。

最终形态（Windows/Linux 自绘或内容条，单行）：

```
[≡ 菜单] [方寸C · 工作区名]        …… [运行控件（可选并入）] [— □ ✕]
```

右侧只保留窗口控制按钮，至多加一个设置齿轮；不学 TRAE 的满配右侧。macOS 无自绘标题条，维持原生标题行与现有工具条。

### 五、Linux：过渡态起步

- 第一阶段**不动原生装饰**：X11 装饰归属 WM 决定，Wayland 连 placement 都不可得，自绘收益低。`≡` 折叠菜单做进内容区顶部窄条，与 Windows 折叠弹层共用同一套 `fc_chrome` 代码，仅宿主位置不同。
- 是否真正接管窗口装饰，等 Windows 落地后按效果另行决定，不在本决策内承诺。

### 六、实施顺序与验收门槛

| 阶段 | 内容 | 验收门槛 |
| --- | --- | --- |
| 0 | 菜单模型抽取 + `fc_chrome` 接口落地，行为零变化 | `menus_rework_test` 全绿；三平台构建通过 |
| 1 | macOS 菜单上移，隐藏窗内菜单栏 | 七菜单逐项可用；快捷键不双触发不丢键；中英切换重建正确 |
| 2 | Win32 五处补丁 + 自绘标题条 + `≡` 折叠菜单 | Win11 T01–T11；Win7 Aero 开/关两态模板；placement 存取不漂移 |
| 3 | Linux 内容区 `≡` 折叠条 | 折叠弹层与 Windows 行为一致 |
| 4 | Linux 是否补真自绘装饰 | 视阶段 2/3 效果另议 |

每阶段独立可验收、可回退；阶段 0 不含任何用户可见变化。

## 风险与边界

- Win7 无 DWM 时窗口阴影需 `DwmExtendFrameIntoClientArea` 显式获取，失败则接受无阴影，不阻塞。
- 命中区逐帧上报与立即模式重排耦合，最大化/还原过渡帧的命中区是已知易错点，须进 Win 验收模板。
- macOS 原生菜单与 `fc_shortcut` 的键位让位表是阶段 1 最大风险，验收以实测键表为准。
- 本决策不宣称任何平台已支持：以上全部为待实施方案，各平台兼容性以实测记录为准（AGENTS.md 验证要求）。

## 关联

- 决策：0001（C＋CUI 方向）、0003（标题栏品牌文字）、0007（设置窗 IDEA 化）、0083 定案记录（两阶段窗口与顶层菜单重排）。
- 补丁记账先例：0110（标题栏主题同步）。
- 验收模板：`docs/win11-custom-titlebar-acceptance-template.md`。
- 任务记录：`tasks/0126-titlebar-chrome-decision.md`。
