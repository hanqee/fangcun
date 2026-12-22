# 任务：欢迎页克隆仓库显示实时进度与取消（后台克隆任务 + 进度条 + 取消清理）

状态：完成（macOS 验证通过；GUI 进度显示待用户 Windows 实测）

## 目标、范围与验收条件

- 目标：用户 Windows 实测确认 0045 修复后克隆可用，但克隆过程无任何进度反馈——`welcome_start_clone` 同步调用 `fc_git_clone`（内部 `fc_process_run` 阻塞至完成），期间对话框内容冻结、界面假死，大仓库要干等数分钟。
- 方案：
  - `process.c/.h` 新增 `fc_process_run_live`：与 `fc_process_run` 相同，但每读到一个输出块就回调 `on_chunk`（在运行线程内同步回调），供调用方解析实时进度；`fc_process_run` 改为回调为 NULL 的薄包装。
  - `git.c/.h` 将同步 `fc_git_clone` 替换为后台任务 API `fc_git_clone_start/poll/free`（pthread 分离线程跑 `git clone --progress -- url dir`），沿用 0044 `fc_agent_check` 的 done/orphaned 生命周期模式；回调内维护滚动尾部缓冲，解析 git 进度行最后一段 `阶段: NN%` 得 percent 与阶段名；超时放宽到 15 分钟（原同步版 5 分钟）。
  - `main.c`：克隆对话框打开期间每帧轮询；运行中显示"正在克隆仓库…"、`cui_progress` 进度条（无百分比前为 indeterminate，阶段名作 label、百分比随 show_value 显示），开始按钮 `.loading`、取消按钮禁用；完成后成功关窗进入工作区、失败把 git 输出末行写入状态红字。
- 不包含：克隆进度写入最近项目以外的持久化；克隆进行中用户强行关闭对话框则结果静默丢弃（仓库仍会克隆到磁盘，与 0044 校验的丢弃语义一致；正常退出走"取消克隆"按钮）。
- 验收条件：
  - macOS 与 Windows 交叉构建通过；15 个 headless 测试不回归。
  - `git clone --progress` 的进度行能被解析（对真实/模拟输出验证 percent/phase 提取）。
  - 取消：运行中取消 → done=3 且目标目录（含非 ASCII 路径）被完整删除；结束后取消为空操作、目录不误删。
  - GUI 克隆进度与取消交互由用户 Windows 实测确认。

## 实施记录

- 2026-12-22：追加取消能力（用户要求反悔入口，且取消须删除已克隆内容）：
  - `fc_process_run_live` 增加 `const volatile int *cancel`：POSIX 置位后 `kill(-pid,SIGKILL)` 并回收，Windows 置位后 `TerminateJobObject`（Job 已保证无孙进程残留），返回新枚举 `FC_CANCELLED`。
  - `FC_CANCELLED` 只能追加在枚举尾部：`ui_result_text` 按枚举值索引 `keys[]`，中间插入会整体错位；`fc_result_name` 的 switch 同步补 case。
  - 克隆 worker 收到 FC_CANCELLED 后删除整个目标目录再报 `done=3`：删除在 git 进程确认终止后进行，不存在边删边写。递归删除双实现——POSIX 用 dirent，Windows 用 `FindFirstFileW` 宽字符路径（克隆目录可能含中文，且 git 对象文件是只读属性，逐个 `SetFileAttributesW(NORMAL)` 后再删）。
  - 对话框页脚：克隆进行中显示红色"取消克隆"按钮，点击后变"正在取消…"并禁用（等 worker 完成杀进程+清理），完成帧关闭对话框回到欢迎页；`fc_git_clone_cancel` 对已结束任务是空操作，不会误删已克隆完的仓库。
- 2026-12-22：实施完成。解析器首轮实测暴露两个 bug 并修复：① git 进度行冒号与数字间有空格（`Phase:  NN%`），反向定位需二次跳过空格；② 进度行以 `\r` 收尾，段起点必须在扫描 `%` 时记录，若取"最后一个换行之后"则恰好越过进度文本。`.temp/clone_job_test.c` 直接 `#include src/git.c` 取得 static 解析函数做确定性单测（含跨块拆分、200% 越界拒收、滚动尾部溢出压力），并用 `file://` 真实克隆走端到端。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/process.h/.c` | fc_process_run_live 流式回调 + cancel 取消信号（杀进程） | 已生成 |
| `src/git.h/.c` | 克隆后台任务 API（start/poll/cancel/free），替换同步 fc_git_clone；递归删除 remove_tree | 已生成 |
| `src/single_file.h/.c` | FC_CANCELLED 枚举（追加于尾部）与 fc_result_name 文本 | 已生成 |
| `src/main.c` | 克隆对话框轮询、进度条、取消按钮与按钮状态 | 已生成 |
| `src/ui_settings.h/.c` | UI_CLONE_RUNNING / UI_CLONE_CANCEL / UI_CLONE_CANCELLING / UI_RESULT_CANCELLED 文案（zh/en） | 已生成 |
| `Makefile` | git.o 编译加 -pthread | 已生成 |
| `tasks/0047-clone-progress.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 进度行解析 | `.temp/clone_job_test.c`（git.c 内联单测 + file:// 端到端，macOS） | 通过 | 样本 45/99/100% 与跨块拆分全中；真实克隆按 remote: Counting/Compressing、Receiving objects 连续推进到 100%；200% 越界拒收 |
| macOS 构建 | `make` | 通过 | 新代码 0 告警（仅存 2 条既有 -Wmissing-braces） |
| Windows 交叉构建 | `make CROSS=win` | 通过 | 链接 -lwinpthread 正常 |
| 既有测试不回归 | 15 个 headless 测试统一脚本 | 通过 | pass=15 fail=0 |
| 失败路径 | 不存在仓库 URL 克隆 | 通过 | done=2，err=`fatal: repository ... does not exist` |
| orphan 释放 | 运行中 free 后等待线程结束 | 通过 | 无崩溃，线程自释放 |
| 取消中途克隆 | case4：file:// 克隆出现部分输出即 cancel（目标路径含中文） | 通过 | done=3，目标目录完全删除（POSIX 分支） |
| 结束后取消 | case5：done=1 后再 cancel | 通过 | 状态保持 1，目录完好 |
| Windows 取消删除 | 需 Windows 实机（FindFirstFileW 宽字符递归删除 + 只读属性清理，llvm-mingw 仅构建验证） | 未测试 | 请用户在实机取消大仓库克隆并确认目录清空 |
| GUI 克隆进度与取消 | 需 Windows 实机 | 未测试 | 新包 21:56 `5b1a3c9-dirty` 已出，请用户实测 |

## 遗留问题与下一步

- 取消信号响应延迟 ≤20ms（轮询间隔）＋清理大目录可能数秒，期间按钮显示"正在取消…"；克隆进行中用 ESC/标题栏强关对话框仍会丢弃结果（不删已克隆内容），正常反悔路径请走"取消克隆"按钮。
- 进度百分比在阶段切换（remote: Counting → remote: Compressing → Receiving → Resolving deltas）时会回跳，属 git 自身语义；如需总进度需加权。
- Windows 侧递归删除与进程终止仅经代码审查与交叉构建验证，待实机确认。

## 提交

- 2026-12-22：按层分三组提交：`ba721dd` process 流式回调与取消信号、`dea90e4` git 克隆后台任务、`24b6e31` IDE 克隆进度与取消 UI。
- 同日推送三远端 `main`（5b1a3c9..2167579，共 4 个提交，含本记录）：origin（GitHub）、gitee、gitcode 均快进成功，最终提交 `2167579`。

## 外部参考（如适用）

- 不适用，未引入外部内容。
