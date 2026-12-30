# 任务：切主题时原生标题栏跟随刷新

状态：已完成

## 目标、范围与验收条件

- 目标：在设置窗切换浅色/深色/跟随系统主题后，原生标题栏（OS 绘制的窗口部件）同步切换深浅；`app->desc.theme` 回写为新值，后续新建窗口取值正确。
- 根因：`cui_set_theme` 只切 CUI 自绘调色板；原生标题栏仅在窗口创建时设置一次（Win32 创建时 DWM 深色属性、macOS 创建时 NSWindow.appearance），运行期手动切主题无任何路径触达；macOS 连跟随系统的路径也不更新 appearance。
- 范围：`third_party/cui/cui.c` 本地补丁——`cui_set_theme` 末尾派发原生主题刷新；Win32 后端重调 `cui__win32_dark_titlebar`，Cocoa 后端更新 `NSWindow.appearance`，无头模式与 SDL 后端空实现；补入 CUI 本地补丁记录。`src/` 不改。
- 不改：主题过渡动画（客户区渐变照旧，原生部件即时切换）；窗口背景色（创建时按主题设置，非本次范围）。
- 验收条件：
  1. 设置窗切浅色/深色，标题栏即刻跟随（macOS 实机目视验证；Windows 无实机，代码路径审查＋无头编译验证）。
  2. 跟随系统模式下系统主题翻转，标题栏跟随（macOS）。
  3. `desc.theme` 与 `ui->mode` 不再脱节。
  4. 无头（CUI_NO_APP）与 SDL 构建不受影响；全量无头回归 31 项不劣化。

## 实施记录

- 2026-12-30：补丁落地 `third_party/cui/cui.c` 八处——`cui_set_theme` 尾部（CUI_NO_APP 守卫）调 `cui__theme_native_sync`；平台接口新增 `cui__plat_theme_native`；共享助手 `cui__theme_native_sync`（回写 `desc.theme` 后派发，`app->ui != ui` 或无 plat 时空转）；Win32 重调 `cui__win32_dark_titlebar`，Cocoa 更新 `NSWindow.appearance`（10.14 守卫同创建时一致），SDL2/GLFW/X11 空实现（与创建时行为一致：不主题化）。
- 2026-12-30：macOS `make` 重建通过；`CROSS=win build/win/cui.o` 交叉编译通过（3 个警告均为上游原有）；真实 cocoa 后端探针（隐窗）light→dark→light 三次切换 NSWindow.appearance 全同步。
- 2026-12-30：补 `third_party/cui/README.md` 补丁账——除本补丁外，补记四条历史漏账（0024 两处：模态开启清弹出层、select 长标签弹出层宽度；0032：macOS 生命周期守卫；0106：菜单项 last_id 悬停补丁）；cui.c 的 Current patched SHA-256 更新为 c2ad08b1…（账上原值已滞后于 HEAD）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.c` | cui_set_theme 派发原生标题栏刷新（Fangcun 本地补丁） | 已验证（macOS＋win32 交叉编译＋实机探针） |
| `third_party/cui/README.md` | 补丁账本登记 0110 并补记 0024/0032/0106 漏账、更新 SHA | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 手动切主题标题栏跟随 | macOS 实机探针（真实 cocoa 后端，隐窗） | 通过 | light→dark→light 三次 `cui_set_theme` 后 NSWindow.appearance 依次 Aqua→DarkAqua→Aqua |
| 无头兼容 | `make`＋CUI_NO_APP 全量回归 `.temp/run_tests2.sh` | 通过 | 31 过 0 失败 |
| win32 分支编译 | `make CROSS=win build/win/cui.o`（llvm-mingw） | 通过 | 3 警告均为上游原有（1570/7872/75840 行） |
| 跟随系统标题栏跟随 | 代码路径审查＋探针同机制 | 间接验证 | 跟随系统路径最终同走 `cui_set_theme`（cocoa 帧循环 81782、win32 WM_SETTINGCHANGE 81949），与探针验证的钩子为同一调用点 |
| Windows 实机（DWM 深浅属性） | 无对应环境 | 未测试 | 调用序列与创建一致；Win7 上 DWM 属性调用失败为静默无害 |

## 提交记录

- 2026-12-30：`77e5308 feat(cui): 切主题同步原生标题栏与 desc.theme（0110）`（third_party/cui/cui.c、README 补丁账、本记录）。
- 2026-12-30 三端推送（用户明确指示）：随 `9df8edc..77e5308` 批次逐端完成，三远端 main 指针均核对为 `77e5308`。

## 遗留问题与下一步

- Windows 7 的 DwmSetWindowAttribute 不支持深浅属性（调用失败静默无害），标题栏保持系统本色，属平台固有行为。

## 外部参考（如适用）

- 补丁为方寸本地改动，基于仓库内已固定的 CUI amalgamation；无新增外部内容。
