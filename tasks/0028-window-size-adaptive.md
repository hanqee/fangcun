# 任务：窗口默认尺寸自适应屏幕

状态：已完成（本机 macOS 验证；Windows 真机待验证）

## 目标、范围与验收条件

- 目标：启动时按主显示器尺寸计算默认窗口大小（屏幕 80%，上限 1200×780，下限 800×500），窗口水平居中、垂直偏上（35% 处）；解决小屏或高 DPI 下窗口溢出显示器边界的问题。
- 范围：`src/main.c` 窗口创建逻辑、`Makefile` macOS 链接框架；不改动对话框、项目、工具链等现有功能。
- 验收：macOS 构建与运行正常；回归测试全部通过；Windows 交叉编译零新增告警。

## 实施记录

- 2026-12-21：在 `src/main.c` 顶部按平台引入 `<windows.h>`（Win32）或 `<CoreGraphics/CoreGraphics.h>`（macOS）。
- 新增 `compute_window_geometry()`：Win32 用 `GetSystemMetrics` + `GetDeviceCaps` 获取屏幕像素和 DPI 缩放，macOS 用 `CGMainDisplayID` + `CGDisplayBounds` 获取 points；统一换算为 CUI 逻辑点后按 80% 计算窗口尺寸，钳制到 800×500–1200×780。
- 两处 `cui_app_create` 调用改为使用 `.placement = &placement`，删除硬编码 `.width = 1200, .height = 780`。
- `Makefile` macOS 分支新增 `-framework CoreGraphics`。
- Windows 下 placement 坐标用物理像素（`win_w * scale` 换算），macOS 下用 points。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 平台屏幕查询、窗口几何计算、两处创建调用改用 placement | 已验证（本机） |
| `Makefile` | macOS 链接 CoreGraphics 框架 | 已验证（本机） |
| `tasks/0028-window-size-adaptive.md` | 本任务记录 | 已核对 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建 | `make clean && make` | 通过 | 零新增告警（CUI 既有 4 条） |
| Windows 交叉编译 | `make CROSS=win -j4` | 通过 | 零新增告警（CUI 既有 3 条） |
| 窗口启动与定位 | macOS，`build/fangcun` 直接运行 | 通过 | PID 88020，窗口居中偏上 |
| dialog_layout 回归 | `build/dialog_layout-qa` | 通过 | 48 组合全 PASS |
| menu_dialog_close 回归 | `build/menu_dialog_close-qa` | 通过 | PASS |
| workspace_tabs 回归 | `build/workspace_tabs-qa /tmp/fc-test` | 通过 | PASS |
| shortcuts 回归 | `build/shortcuts-qa` | 通过 | PASS |
| single_file 回归 | `build/single_file-qa /tmp/fc-test` | 通过 | PASS |
| project 回归 | `build/project-qa /tmp/fc-test` | 通过 | PASS |

## 遗留问题与下一步

- Windows 真机 GUI 未验证：需在目标系统确认 `GetSystemMetrics` + DPI 换算在 100%/150% 缩放下窗口尺寸与定位正确。
- 未实现用户手动拖大后的最大尺寸限制（CUI 不支持 `max_width`/`max_height`），用户主动拖大不受限。
