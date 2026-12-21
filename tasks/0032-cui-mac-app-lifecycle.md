# 任务：修复 macOS 上应用销毁后残留事件访问已释放 app 导致的崩溃

状态：已修复（macOS 编译与既有测试通过，待用户复测崩溃路径）

## 目标、范围与验收条件

- 目标：复测 0031 修复时，运行中的 IDE 于启动约 19 秒后崩溃，退出码 139（SIGSEGV）。
- 根因（崩溃报告 `~/Library/Logs/DiagnosticReports/fangcun-2026-12-21-221219.ips`）：`EXC_BAD_ACCESS / SIGSEGV at 0x0`，栈为 `main → cui_app_frame → cui__plat_wait → AppKit _NSTrackingAreaAKManager _routeEnterExitEvent → -[CUIView mouseExited:]`。方寸在欢迎页与主窗口间、以及关窗重建时都会 `cui_app_destroy` 旧 app 并新建；CUI 的 Cocoa 后端里 `CUIView.app` 是 `assign` 裸指针，`cui__plat_shutdown` 不清空它，AppKit 延迟派发的 tracking-area enter/exit 事件仍可达已销毁视图，解引用已释放内存崩溃。
- 次生隐患（同因，一并修）：`cui__plat_init` 注册的 `addLocalMonitorForEvents`（Ctrl+Tab 补丁）从不注销，block 强捕获裸 `app` 指针；欢迎页销毁后在主窗口按 Ctrl+Tab 会访问同一块已释放内存。
- 范围：仅 `third_party/cui/cui.c` Cocoa 后端本地补丁（仓库已有 `fix(cui)` 补丁先例，版本仍为 1.5.0）。
- 验收条件：
  - 欢迎页 → 打开项目 → 主窗口流程中鼠标移出原欢迎视图不再崩溃；
  - 关窗重建（未保存对话框路径）反复触发不再崩溃；
  - Ctrl+Tab / Ctrl+PgUp / PgDn 在切换过窗口的进程中仍正常且不崩溃；
  - `make` 与既有测试（`panel_close_id`、`ui_settings`、`dialog_layout`、`main_layout`）通过。

## 实施记录

- 2026-12-21：崩溃报告定位到 `-[CUIView mouseExited:]` 第 33 行解引用 `self.app->ui`。补丁三处：
  1. `cui__plat_shutdown`：先 `[NSEvent removeMonitor:]` 注销本 app 的 keyDown 本地监听（token 存入新增的 `CUIPlat.keyMonitor` 强引用属性）、移除视图 tracking area、把 `p.view.app` 置 NULL，再关窗；
  2. `CUIView` 全部触碰 `self.app` 的事件入口加 `if (!self.app) return;` 守卫（mouseAt / mouseExited / 三组按下抬起 / scrollWheel / keyDown / keyUp / flagsChanged / insertText / 拖拽三项）；
  3. 类注释标明为 Fangcun 补丁。
- 移除监听用的 API 是 `+[NSEvent removeMonitor:]`，不存在 `removeLocalMonitorForEvents:`（首次编译报错后改正）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.c` | Cocoa 后端 app 生命周期与事件守卫补丁 | 编译通过，待复测 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 根因定位 | 崩溃报告解析（macOS 15 Intel） | 通过 | faulting thread 栈与 `assign app` 属性、`mouseExited:` 实现相互印证 |
| 构建 | macOS Intel，`make` | 通过 | 零错误，4 条告警均为补丁前既有 |
| 回归测试 | `panel_close_id_test`（内嵌补丁后 cui.c 重编译）、`ui_settings`、`dialog_layout`、`main_layout` | 通过 | 四项均 PASS |
| 用户复测崩溃路径 | 重新编译后的 `build/fangcun` 交用户操作验证 | 未执行 | — |
| Windows 目标机 | 无环境 | 未执行 | 补丁仅位于 `__APPLE__` 分支，不影响 Win32 后端 |

## 遗留问题与下一步

- `CUIPlat`（窗口 delegate 一侧）对 `self.app` 的引用未加守卫，依赖 `cui__plat_shutdown` 中先 `delegate = nil` 再 `close` 的既有顺序；如后续出现同类通知崩溃再补。
- 上游 CUI 若更新版本，需重新核对该补丁是否仍必要/是否被上游修复。

## 外部参考（如适用）

- 无外部代码引入；均为对固定版本 third_party/cui/cui.c（1.5.0）的本地修改，与仓库既有 `fix(cui)` 补丁同类。
