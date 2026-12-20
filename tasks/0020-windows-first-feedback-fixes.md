# 任务：Windows 首次真机反馈修复

状态：部分完成（用户实测反馈三项问题已修复并重新打包；Windows 真机复验待用户确认）

## 目标、范围与验收条件

- 目标：修复 Windows 10 首次真机运行暴露的三个问题——启动时弹出黑色控制台窗口、缺少编译器配置入口、拖拽调整窗口大小时菜单栏等控件消失。
- 范围：Windows 后端的启动子系统、编译器配置 UI 与设置持久化、CUI Win32 resize 渲染；不含其他平台行为变更。
- 验收条件：
  - 双击 `fangcun.exe` 不再出现控制台窗口
  - 设置菜单可配置 C/C++ 编译器路径并持久化，重启后保留
  - 拖拽调整窗口大小时各组件即时完整重绘，无控件消失

## 实施记录

- 2026-12-21：用户 Windows 10 实测反馈三个问题，截图确认。
- 黑色控制台窗口：链接标志加 `-mwindows`，程序改用 GUI 子系统（Makefile）。
- 编译器设置：`ui_settings` 新增 `cc_path`/`cxx_path`，设置文件格式升级为 `fangcun-ui-v2`；设置菜单新增"编译器设置"对话框（`cui_input` 两个路径字段）；编译器选择优先级为设置文件 > 环境变量 `FC_CC`/`FC_CXX` > 默认 `cc`/`c++`。
- resize 渲染：CUI Win32 后端 `WM_SIZE` 处理加 `app->force_present = true`，软件渲染改为整帧呈现，避免拖拽过程中只贴脏区域导致菜单栏消失（第三方 vendored CUI 本地补丁，需在 third_party 记录中披露）。
- llvm-mingw 交叉编译通过，无新增警告；重新打包 `fangcun-windows.zip` 并交由用户复验。

## 产物清单

- `Makefile`：Windows 链接标志加 `-mwindows`
- `src/ui_settings.h` / `src/ui_settings.c`：设置结构体与 v2 文件格式加入编译器路径
- `src/main.c`：编译器优先级逻辑、设置菜单入口与对话框 UI
- `third_party/cui/cui.c`：Win32 `WM_SIZE` 强制整帧呈现（本地补丁，hash 待补录）

## 验证与遗留

- 交叉编译：通过（llvm-mingw，`-static -mwindows`）
- Windows 真机复验：待用户确认三项修复效果
- 遗留：旧设置文件（v1）读取兼容未做，v1 文件会被当作无效忽略
