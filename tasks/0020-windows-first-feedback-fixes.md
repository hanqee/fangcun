# 任务：Windows 首次真机反馈修复

状态：部分完成（第二轮修复已打包；控制台窗口与编译器设置两项用户未再报问题，resize 与标签高亮待复验）

## 目标、范围与验收条件

- 目标：修复 Windows 10 首次真机运行暴露的问题——启动弹出黑色控制台窗口、缺少编译器配置入口、拖拽调整窗口大小时菜单栏等控件消失、选中标签页高亮未覆盖 `*` 与 `x`。
- 范围：Windows 后端的启动子系统、编译器配置 UI 与设置持久化、CUI Win32 resize 渲染、标签条布局；不含其他平台行为变更（macOS 复用同一回调，行为不变）。
- 验收条件：
  - 双击 `fangcun.exe` 不再出现控制台窗口
  - 设置菜单可配置 C/C++ 编译器路径并持久化，重启后保留
  - 拖拽调整窗口大小时各组件即时完整重绘，无控件消失
  - 选中标签页的背景覆盖标签名、`*` 与 `x` 整体

## 实施记录

- 2026-12-21 第一轮：用户 Windows 10 实测反馈三个问题，截图确认。
- 黑色控制台窗口：链接标志加 `-mwindows`，程序改用 GUI 子系统（Makefile）。
- 编译器设置：`ui_settings` 新增 `cc_path`/`cxx_path`，设置文件格式升级为 `fangcun-ui-v2`；设置菜单新增"编译器设置"对话框（`cui_input` 两个路径字段）；编译器选择优先级为设置文件 > 环境变量 `FC_CC`/`FC_CXX` > 默认 `cc`/`c++`。
- resize 渲染第一轮（无效）：`WM_SIZE` 加 `force_present` 只影响软件渲染路径，而 Windows 实际走 OpenGL 渲染器——用户复验后问题依旧。
- 2026-12-21 第二轮（用户复验反馈 resize 依旧 + 标签高亮新问题，截图与文字描述确认）：
  - resize 根因更正：方寸用手动 `cui_app_frame` 循环、未设 `frame_cb`；Windows 拖拽运行系统模态循环会阻塞主循环，CUI 的 `cui__app_live_frame` 因无回调只能按旧 viewport 重放旧 draw data，窗口缩小后旧帧顶部被裁掉（菜单栏消失）。
  - 修复：vendored CUI 增加方寸扩展 API `cui_app_set_frame_callback`（cui.h/cui.c），不改变 `cui_app_frame` 循环语义；main.c 将整个绘制体提取为 `draw_frame(ui, user)` 并注册为回调，模态 resize 期间 CUI 以新 viewport 跑真帧；GL 渲染器每帧按 `dd->width_px` 重设 Viewport，尺寸变化安全。
  - 标签条：`*` 并入标签文字，`x` 改为 `cui_button` 的 `icon_right` 尾随图标，选中背景自然覆盖整体；点击命中用 `cui_last_rect` + `cui_mouse_pos` 判定，尾随图标区（右缘 30pt）触发关闭，其余区域切换标签。
- macOS `make` 通过；CUI_SCREENSHOT 冒烟测试渲染完整一帧（2400×1560 PNG）；llvm-mingw 交叉编译通过；重新打包并交由用户复验。

## 产物清单

- `Makefile`：Windows 链接标志加 `-mwindows`
- `src/ui_settings.h` / `src/ui_settings.c`：设置结构体与 v2 文件格式加入编译器路径
- `src/main.c`：绘制体提取为 `draw_frame`、注册帧回调（含窗口重开路径重注册）、编译器优先级与设置对话框、标签条一体化按钮
- `third_party/cui/cui.h` / `cui.c`：`cui_app_set_frame_callback` 扩展 + Win32 `WM_SIZE` `force_present`（软件渲染路径兜底）

## 验证与遗留

- macOS 构建 + 截图冒烟：通过（`CUI_SCREENSHOT` 渲染完整帧后正常退出）
- Windows 交叉编译：通过（llvm-mingw，`-static -mwindows`）
- Windows 真机复验：待用户确认 resize 与标签高亮（控制台、编译器设置本轮未再被报问题）
- 已知边界：模态 resize 循环期间键盘消息仍会派发，极端情况下（拖拽同时按快捷键）快捷动作可能在 live frame 内触发；概率极低，暂不处理
- 遗留：旧设置文件（v1）读取兼容未做，v1 文件会被当作无效忽略
