# 任务：Windows 运行预探测绕开 SearchPathW 灰区并补 spawn 失败日志

状态：进行中（macOS 侧验证通过，Windows 实机待用户复测）

依据：tasks/0086-win-project-run-io-failure.md（诊断与候选方案 1＋4）；用户 2026-12-28 实机日志证实构建完好、失败收束在 `win_proc_spawn`。

## 目标、范围与验收条件

- 目标：修复"项目模式构建成功但运行报文件或IO 进程失败"（helloc 案例）：`fc_proc_spawn` 对含路径分隔符的 `args[0]` 不再走 SearchPathW 预探测，消除 `D:\...\build\\helloc.exe` 双反斜杠形态的灰区失败；同时给 `win_proc_spawn` 补失败日志，后续同类问题可直接从日志二分。
- 范围：
  - `src/process.c`：新增 `win_probe_exe`（裸名 → SearchPathW；含 `/` 或 `\` → GetFileAttributesW 存在性判定，目录视为缺失）与 `log_spawn`（宽路径转 UTF-8 仅用于记录，日志关闭时零开销）；`win_proc_spawn` 与 `win_spawn` 两处预探测统一改用 `win_probe_exe`；`win_proc_spawn` 各失败分支（探测缺失、管道、Job 建立、CreateProcessW、入 Job、恢复线程）记录 `exe/cwd/err`。
  - 不含：`fc_project_binary` 分隔符归一（0086 方案 2，被方案 1 覆盖后无需再改）；多配置生成器产物子目录（0086 方案 5，另立任务）。
- 验收条件：双架构 `make CROSS=win` 零告警；macOS 全量回归不退基线；Windows 实机项目模式 F5 能真正运行 helloc（待用户复测确认，此前标"未测试"）；开启开发者模式后运行失败场景日志可见 `spawn … err=` 行。

## 实施记录

- 2026-12-28 修复实施（仅 `src/process.c`）：
  - `win_probe_exe`：含分隔符的显式路径改由内核解析（GetFileAttributesW 判存在、拒绝目录），不再交给 SearchPathW；裸工具名维持 PATH＋`.exe` 搜索原语义。`win_spawn`（构建链 cmake/gcc 探测）与 `win_proc_spawn`（运行）同型接入，POSIX 路径不受影响。
  - `log_spawn` 以 WARN 级记入既有 proc 日志模块；CreateProcessW 分支记录已捕获的 `start_error`，其余分支记 `GetLastError`。
  - 取舍：不做路径归一化改写（0086 方案 2 仅掩盖症状）；`ERROR_FILE/PATH_NOT_FOUND → tool_missing` 的既有映射保留，行为对调用方透明。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/process.c | win_probe_exe 预探测分流＋win_proc_spawn 失败日志 | 双架构交叉编译零告警；实机未测 |
| tasks/0087-spawn-probe-path-and-logging.md | 本记录 | — |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 交叉编译零告警 | macOS `make CROSS=win` / `WINARCH=i686` | 通过 | 编译链接全绿，无 warning |
| 全量回归不退基线 | `.temp/run_tests2.sh`＋suite1＋陈旧配方两条单独复测（macOS） | 通过 | suite2 pass=16 fail=2（与 0081 基线同为脚本旧链接配方）；`i18n_test`、`ui_settings_test` 完整配方单独链接 PASS；suite1 pass=11 fail=5 与基线一致 |
| 单文件/项目后端测试 | `single_file_test`、`project_test`、`proc_pipes_test`、`process_env_test` 所在套件 | 通过 | 上述回归输出 |
| Windows 实机：项目模式构建后 F5 运行 helloc | 用户机器（完整版 x64 包） | 未测试 | 需以新构建 exe 复测；若仍失败，开发者模式日志的 `spawn … err=` 行可直接定论 |
| 日志开启时记录失败原因、关闭时零开销 | 代码走查（`fc_log_enabled` 前置判断） | 通过（静态） | `log_spawn` 首行短路 |

## 遗留问题与下一步

- Windows 实机复测为唯一硬缺口：让用户用重新打包的 fangcun.exe 走一遍 helloc 构建＋F5；若仍报 IO，日志已能区分探测缺失/CreateProcessW 错误码。
- 0086 方案 5（多配置生成器产物在 `build/Debug/` 子目录，会被误判"仅产出库"）未动，另立任务。
- 完整版包需重建分发（`make CROSS=win`＋`tools/package_win_full.sh`）后实机才拿到修复；本任务未打整包。

## 外部参考（如适用）

- 无外部源码引入。Windows API 语义参考 Microsoft Learn《SearchPathW》《GetFileAttributesW》公开文档。

## 补记（2026-12-28 20:21）：整包重建

- 双架构 fangcun.exe 重链后跑 `tools/package_win_full.sh` 出修复版整包：
  - `~/fangcun-payload/out/fangcun-win-x64-full.zip`（160M，SHA-256 `455c8602…cb4e7400`）
  - `~/fangcun-payload/out/fangcun-win-x86-full.zip`（160M，SHA-256 `ea5ab110…ab0783fb`）
- 包内 exe 尺寸与新构建一致，README 构建信息注明提交 655992d（含本修复）；遗留项"整包待重建"关闭，实机复测仍待用户。
- 2026-12-28 推送：main `0d83b4b..8864f86`（11 提交，含 0082/0085/0086/0087 批次）快进推至 origin(GitHub)、gitee、gitcode，三端 `ls-remote` 头均为 `8864f86`，与本地一致。
