# 任务：修复 Windows 11 双击 fangcun.exe 闪退（栈溢出回归）

状态：已定位并修复，待 Win11 实机复测

## 目标、范围与验收条件

- 现象：`dist/fangcun-win.zip`（2026-12-24 17:27 构建，含 8496b0d）解压后双击 `fangcun.exe`，窗口完全没有出现即退出（闪退）。
- 对照：同机同目录跑 12-22 复测包（3675a02-dirty 构建）正常。故为 12-22..12-24 区间（36 个提交、src 净增约 3188 行）引入的回归。
- 目标：定位闪退根因并修复，重新打包后在 Win11 实机双击可正常进入欢迎页。
- 验收条件：修复包在同一台 Win11 实机双击进入界面；根因在任务记录中有可核对证据（日志/事件查看器异常码）。

## 已排除与已检查项

- 运行库缺失：`llvm-objdump -p build/win/fangcun.exe` 导入表仅含 kernel32/user32/gdi32/opengl32/winhttp/imm32/dwmapi(无)/comdlg32/ole32/advapi32/shell32 与 api-ms-win-crt-*（UCRT），Win11 自带全部依赖，排除 0xC0000135 类缺 DLL。子系统 Windows GUI，静态链接无第三方 DLL。
- 字体缺失静默退出（main.c:3124 FC_FONT_MISSING → return 1）：用户确认整包解压、assets/fonts 同在，且“什么都没出现过”（连窗口都没出现，字体加载在 cui_app_create 之后），基本排除。
- `fc_wide`/UTF-8→宽字符转换、`fc_git_*` 与 `fc_process_run` 的 argv NULL 终止（28a2d7c 同类问题）、`ui_load_txt_text` 旧配置迁移解析：逐项检查未见明显越界或空指针解引用。
- 本机无 wine，无法直接复现。

## 窗口创建前的启动路径（可疑窗口）

`fangcun_main()`（main.c:3061）在第一个窗口出现前依次执行：
1. `ui_settings_path` + `ui_load_settings_migrating`（d2d413b 起改 JSON，旧 txt 一次性迁移；该机器存在旧包写的 config）
2. `log_apply` → `fc_log_init`（567f48e 新增，含日志目录创建/轮转）
3. `welcome_refresh_branches`（c476a8c 后为启动即跑，逐最近目录起 git 进程）
4. `rescan_toolchains` → `fc_toolchain_detect_ex`（3c4cd33 新增 Git 探测）
5. `startup_open_last_project`（c476a8c 新增，0057）：命中时**在窗口创建前**执行完整 `apply_workspace`（含 fc_git_refresh、fc_ws_load、open_path 读文件）

若该机 config/ 内已有最近项目，第 3/5 步为 12-22 包不存在的新代码路径，优先级最高。

## 实施记录

- 2026-12-24 20:01：按要求重跑 `make package-win` 出包交用户复测。交叉构建显示 Nothing to be done（src 自 17:27 包无改动），新 zip 内 fangcun.exe 与闪退包为同一产物（3012096 字节）；本次复测若仍闪退属预期，重点转为收集下方三项证据。
- 2026-12-24 20:04：用户回传 `FANGCUN_DEV=1` 日志，截止点为欢迎/主窗口字体加载成功行，之后无任何记录。日志确认 `fflush` 逐条落盘，截止点真实。`third_party/cui` 自 3675a02 起无改动；`fc_shortcut_poll`、旧配置迁移解析、git argv NULL 终止逐项排除。注意：该日志无法区分“欢迎窗口”还是“启动直达主窗口”（该机 config/ui-settings.json 已存在，若最近项目命中，`startup_open_last_project` 会在建欢迎窗前直接进主界面），需新标记裁决。
- 2026-12-24 20:08：构建诊断包（main.c 四处取证改动，无行为修复）：
  - Windows 未处理异常过滤器：把异常码与故障地址相对模块基址的 RVA 写入日志（`crash` 模块），本地 `llvm-addr2line -e build/win/fangcun.exe <rva>` 已验证可反解到函数名（无 -g，行号不可用）。
  - 启动分段标记：`welcome window ready` / `welcome loop end choice=` / `first frame done welcome=` / `exit rc=`；建窗失败路径由静默 return 1 改为记 `FC_LOGE` 再退出。
  - `make`（macOS）与 `make package-win` 均通过，新包 `dist/fangcun-win.zip`（14189440 字节）。

## 向用户征集的证据（Win11 实机）

1. PowerShell 诊断运行（启用日志、拿退出码）：
   ```powershell
   cd <解压目录>
   $env:FANGCUN_DEV="1"; $env:FANGCUN_LOG_LEVEL="debug"
   $p = Start-Process -FilePath .\fangcun.exe -PassThru; $p.WaitForExit()
   "ExitCode=0x{0:X8}" -f $p.ExitCode
   ```
   回传 `logs\fangcun.log`（目录不可写时在 `%TEMP%\fangcun-logs\fangcun.log`）。
2. 事件查看器 → Windows 日志 → 应用程序：崩溃时刻的“应用程序错误”条目，记录异常代码（0xc0000005 访问违例 / 0xc0000409 / 0xc00000fd 栈溢出等）与故障模块。
3. 对照实验：把 `config` 目录改名（如 `config.bak`）后再双击一次，记录是否仍闪退（区分“旧配置迁移/恢复上次项目触发”与“与配置无关”）。

## 根因结论

- 诊断包日志给出 `crash exception code=0xc00000fd fault=+0x1f10ba`，`llvm-addr2line` 反解到 `___chkstk_ms`：**STATUS_STACK_OVERFLOW，函数入口栈探针击穿**。
- `-fstack-usage`（llvm-mingw 目标，同 Makefile 参数）实测：`draw_frame` 帧 **2,198,088 字节**、`git_do_commit` 帧 2,161,640 字节，远超 Windows 链接默认 1MB 栈（macOS 主线程 8MB，故开发机从不复现）。
- 大帧来源：`sizeof(fc_git_state)` ≈ 2.13MB（`FC_GIT_FILES_MAX=512` × `FC_PATH_CAP=4096`），219b650（12-24，晚于 12-22 可用包）在 `refresh_git` 新增按值快照 `fc_git_state prev`，被内联进 `draw_frame` 等函数后帧直接 >1MB。崩溃点与日志完全吻合：`welcome window ready` 之后、`first frame done` 之前。
- 次生问题：异常过滤器原返回 `EXCEPTION_EXECUTE_HANDLER`，栈溢出场景展开再次故障，进程滞留成僵尸（用户观察到 3 个 20K 内存无界面进程）。

## 修复内容（src/main.c、Makefile）

- `refresh_git` 的 `prev`、`ws_persist` 与 `apply_workspace` 的 `fc_ws_state s` 改 `static`（均仅 UI 线程调用、无重入）。修复后 `draw_frame` 帧 164,264 字节、`apply_workspace` 99,240 字节。
- `Makefile` Windows 链接加 `-Wl,--stack,8388608`：PE `SizeOfStackReserve=0x800000`（8MB，与 macOS 主线程对齐），兜底后续深嵌套。
- 异常过滤器记完日志改 `ExitProcess(code)`，杜绝僵尸进程。
- 保留本次新增的取证能力：分段日志标记、建窗失败日志、RVA 反解。

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 栈帧收敛 | `-fstack-usage` 重测 main.c | 通过 | draw_frame 2.1MB→164KB |
| 栈预留生效 | `llvm-objdump -p build/win/fangcun.exe` | 通过 | SizeOfStackReserve=0x800000 |
| macOS 回归 | 9 个 headless 布局/启动测试（main_layout、startup_last_project、workspace_state_flow、panel_close_id、dialog_layout、workspace_refresh、workspace_context_menu、workspace_tabs、md_preview） | 通过 | 全部 PASS |
| 本机交叉/原生构建 | `make` 与 `make package-win` | 通过 | 20:44 包 dist/fangcun-win.zip |
| Win11 实机双击 | 用户复测新包（先 taskkill 旧僵尸进程） | 未测试 | 待反馈 |

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | static 快照修复栈溢出；异常过滤器与启动分段日志诊断增强 | 已验证（macOS），待 Win11 复测 |
| `Makefile` | Windows 链接栈预留 8MB | 已验证 |
| `tasks/0064-win11-flash-crash.md` | 本记录 | 已更新 |

## 遗留问题与下一步

- Win11 实机复测 20:44 包（旧包残留的僵尸进程先 `taskkill /F /IM fangcun.exe`）。
- `fc_git_state` 单结构 2.1MB 本身偏重（512×4KB 路径），后续可考虑缩小 git 条目的 path 上限；本次不动，避免扩散改动。
- 诊断增强（分段日志、异常过滤器）已并入主干，属可长期保留的取证能力。

## 提交

- 8b5b901 fix(win): 修复 Win11 双击闪退的栈溢出并增强启动取证（src/main.c 栈/取证 hunk＋Makefile＋本记录）
- 已随 8496b0d..e5480f1 推送 origin/gitee/gitcode 三远端（2026-12-24 23:33）

## 外部参考（如适用）

- 不适用，未引入外部内容。
