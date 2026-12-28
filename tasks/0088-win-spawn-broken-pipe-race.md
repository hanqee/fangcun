# 任务：win_spawn 读循环 BROKEN_PIPE 竞态误报 FC_IO 修复＋失败分支补日志

状态：进行中（macOS 验证通过；用户确认 20:30 实机已是 655992d 修复版，故本竞态为独立第二根因；Windows 实机待新包复测）

依据：用户 2026-12-28 20:30 实机日志——"运行"点击下 configure 步骤报 `E proc exec cmake … -> File or process I/O failed code=-1 missing=0 188ms`，且 cmake 输出完整拿到、前后两次同样调用均成功；与 tasks/0086/0087 的 spawn 阶段失败是**不同位置**的第二个瞬态根因。

## 目标、范围与验收条件

- 目标：消除 `win_spawn` 输出读取循环里"管道写端关闭（ERROR_BROKEN_PIPE）早于进程对象置位"竞态导致的瞬态 FC_IO——这正是"构建明明通过、点运行却报文件或IO进程失败"在 0087 之后仍复现的路径；同时给 `win_spawn` 的 FC_IO 分支补上错误码日志（与 0087 的 `win_proc_spawn` 日志对称）。
- 范围：
  - `src/process.c` `win_spawn`：`PeekNamedPipe` 失败时 `ERROR_BROKEN_PIPE`/`ERROR_PIPE_NOT_CONNECTED` 直接按 EOF 收尾（退出码仍由循环后 `WaitForSingleObject(INFINITE)`＋`GetExitCodeProcess` 保证）；`ReadFile` 失败遇 `ERROR_BROKEN_PIPE` 同样按 EOF；其余真异常记 `log_spawn` 后仍返 FC_IO。
  - `win_spawn` 的 CreateProcessW 失败、入 Job、恢复线程分支补 `log_spawn`（exe、cwd、错误码）。
  - 不含：POSIX 侧（fork＋waitpid 无此竞态）；路径分隔符归一化（另一议题，待用户裁决）；多配置生成器子目录（0086 方案 5）。
- 验收条件：双架构 `make CROSS=win` 零告警；macOS 全量回归与基线一致（含 `proc_pipes_test`、`process_env_test`）；Windows 实机连点"运行"不再出现瞬态 IO 失败（待用户复测，此前标"未测试"）。

## 实施记录

- 2026-12-28 根因分析：20:30:26 的 E 行证明失败发生在 fc_project_build 的 configure 调用（`fc_process_run_live`→`win_spawn`），进程正常跑完、输出完整，循环却因 `PeekNamedPipe` 报 BROKEN_PIPE 且 `WaitForSingleObject(hProcess,0)` 尚未见退出态而误判 FC_IO。该竞态与 0087 修的 spawn 探测灰区无关，属第二个独立根因；也解释了部分"运行"按钮路径下连 build 都没走完的现象。
- 2026-12-28 修复：读循环两处管道失败分支把 BROKEN_PIPE/PIPE_NOT_CONNECTED 视为 EOF；真异常路径经 `log_spawn`（0087 引入）记 WARN 后维持原返回值。
- 待用户确认：20:30 会话所用 `D:\fangcun\fangcun.exe` 是否已是 0087 修复版（README 构建信息应为 2026-12-28 20:21／提交 655992d）——若是，则 20:30:31 轮运行阶段无 `spawn … err=` 日志意味着该轮运行可能实际成功或用户点的仍是"构建"。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/process.c | win_spawn EOF 竞态修复＋FC_IO 分支日志 | 双架构零告警；实机未测 |
| tasks/0088-win-spawn-broken-pipe-race.md | 本记录 | — |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 交叉编译零告警 | `make CROSS=win`／`WINARCH=i686` | 通过 | 无 warning 输出 |
| macOS 回归不退基线 | suite2＋proc_pipes/process_env（macOS） | 通过 | suite2 pass=16 fail=2（两条为脚本陈旧配方，0087 已单独复测）；proc_pipes、process_env PASS |
| Windows 实机瞬态 IO 消失 | 用户机器连点运行 | 未测试 | 需新整包复测 |

## 遗留问题与下一步

- 实机复测：以含本修复的重建包验证"运行"连点稳定；若再失败，`spawn/peek/read … err=` 日志行可直接定论。
- 路径分隔符归一（project_root/join_path/open_folder 边界）待用户裁决后另立任务。
- 多配置生成器产物子目录误判"仅产出库"（0086 方案 5）未动。

## 外部参考（如适用）

- 无外部源码引入。语义参考 Microsoft Learn《PeekNamedPipe》《ReadFile》（写端关闭后 ERROR_BROKEN_PIPE）公开文档。

## 补记（2026-12-28 21:0x）：整包重建

- `tools/package_win_full.sh` 出含本修复的整包（README 构建信息＝提交 9e10d88）：
  - `~/fangcun-payload/out/fangcun-win-x64-full.zip`（160M，SHA-256 `6937a3f1…8e21820`）
  - `~/fangcun-payload/out/fangcun-win-x86-full.zip`（161M，SHA-256 `047b1189…eca88bdc`）
