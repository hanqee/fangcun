# 任务：0113 Git 推送/拉取/提交异步化（清单代码第 4 步）

状态：已完成（2026-12-30；Windows 7/10 实机走 VM 批次挂账，见"遗留"）

依据：记忆痛点记录“方寸C执行层同步阻塞且缺统一后台任务层”——`git_do_commit`/`git_push`/`git_pull`（src/main.c 1664/1711/1719）经 `fc_git_*` 在 UI 线程同步执行（commit 10s、push/pull 30s 超时），期间界面冻结、无取消入口，且 git 的错误输出被丢弃（同步层只回传一行摘要）。克隆已按 `fc_git_clone_job`（start/poll/cancel/free＋on_chunk 实时回调）异步化，本任务把同一模式推广到 commit/push/pull 三操作。

## 目标与验收条件

1. **git 层作业族** `src/git.h/.c`：`fc_git_op_job`——`fc_git_op_start(git, kind, msg)`（kind＝COMMIT/PUSH/PULL；COMMIT 携带 msg 快照）＋`fc_git_op_poll(job, &pct, phase, &code, output)`（0 运行/1 成功/2 失败/3 已取消）＋`fc_git_op_cancel`/`fc_git_op_free`（orphaned 延迟回收，同 clone）。worker 走 `fc_process_run_live`＋on_chunk：进度行取滚动窗口里最后一个 `NN%`（推送/拉取的 "Writing objects:"、"Receiving objects:" 等，不限定 "Phase:" 前缀）；`--progress` 用在 push/pull。终态前对输出做 \r 进度重写压缩（每行只留最后一个 \r 段），对话框显示＝终端最终画面。超时与现行同步层持平（commit 10s、push/pull 30s）。
2. **输出不再丢弃**：poll 回投完整压缩后输出；失败摘要行（末条非空行）单独提供。git 真实错误（如 "fatal: ..."）可见。
3. **main.c 接线**：三入口改走作业启动（空 msg 校验保留在 UI 线程）；新增 `FC_DIALOG_GIT_OP` 进度窗（镜像克隆对话框三段式：运行中＝进度条/阶段文本/取消钮（DANGER，cancelling 门），失败＝红字摘要＋只读输出区＋关闭钮，成功＝自动关窗＋refresh_git＋已完成状态栏）；运行中触发钮禁用（不重入）；成功清 msg 并关提交对话框，失败保留提交窗让用户重试（msg 不丢）。pump 挂两帧函数（与 payload_pump 并排）。
4. **验收**：git_async_test 用假 git 脚本过四态（推送进度解析＋\r 压缩、提交成功输出回投、拉取失败摘要行、取消≤2s 生效）；dialog_layout_test 增探针（运行视图/失败视图渲染）；全量回归 ≥33 PASS / 0 FAIL；`make CROSS=win` 双架构过。

## 明确不做

- **refresh_git 异步化**：`open_workspace`（main.c:708-758）同步消费 `is_repo` 决定“把 .fangcun/ 写进 .gitignore”询问，15 处调用方大部分是 fire-and-forget 但该处必须同步；改异步属交互重构，单独立项。成功后的同步 refresh（≤4 个子进程）留在 pump 内，一次帧阻塞为既有等价行为。
- **stage/unstage/diff 局部操作**：亚秒级、无长阻塞痛点，维持同步。
- push/pull 超时上调（异步化后可放宽到 300s，有取消兜底）：本批持平 30s，避免行为漂移；放缓属后续项。
- 统一后台任务抽象（build/run/job/git 共用）：本批只做 git 操作族，泛化另议。
- 克隆链路：已异步，不动。

## 实施切分

- ① git.h/git.c 作业族＋make 本地编译过。
- ② tests/git_async_test.c（假 git：进度/成功/失败/取消四模式）＋登记套件。
- ③ main.c 接线（FC_DIALOG_GIT_OP＋pump＋三入口重写＋i18n 7 键追加）。
- ④ dialog_layout_test 探针。
- ⑤ 全量回归＋CROSS=win 双架构＋任务档定稿与分组提交。

（提交记录随收口补记。）

## 实施记录

### 第一批（①②③④ 代码落地，2026-12-30）

- **① git 层作业族** `src/git.h/.c`：`fc_git_op_job`——`fc_git_op_start(git, dir, kind, msg)`（空参/COMMIT 空 msg 返 NULL）＋`fc_git_op_poll`（运行中只回 pct/phase；终态另回 exit_code、\r 压缩输出；done==2 另回一行摘要）＋`fc_git_op_cancel`/`fc_git_op_free`（orphaned 延迟回收同 clone）。`op_on_chunk`：不限定 "Phase:" 前缀的通用 `…NN%` 解析（阶段名＝数字段前整段去尾空格冒号；COMMIT 不解析进度）；输出走丢头留尾滚动窗（错误在末行）。`op_compact`：终态前逐行只留最后一个 \r 段（＝终端最终画面）。worker 经 `fc_process_run_live`（cwd=仓库根，commit 10s/push·pull 30s 与同步层持平）；missing 分支把 sink 的 "Executable not found" 回灌进窗口。**同步三函数 fc_git_commit/push/pull 无引用面，连同声明整体删除**（保留会留下死 API）。
- **② 假 git 行为测试** `tests/git_async_test.c`：目录标记开关的 `/bin/sh` 假 git（`.fail` 失败／`.sleep` 长睡眠四场景），六节断言——推送观测到 42%→100%、终态 phase "Resolving deltas"、输出无 CR、无 "42%"、无 "Writing objects"（\r 段整段被压掉）、exit 0；提交输出回投（含消息回显）且 pct 0/phase 空；pull 失败 exit 128 且摘要行取 fatal 行；push 失败双行时 err 收 “fatal:” 行而非 “remote:” 行；取消 ≤3s 到 done=3；空参/空指针防御。
- **③ main.c 接线**：`FC_DIALOG_GIT_OP` 枚举＋dlg 字段组（job/kind/pct/phase/output/err/cancelling）；`git_op_begin`（重入拒绝＋全字段复位＋开窗）；`git_do_commit/git_push/git_pull` 改走作业（空 msg 校验仍留 UI 线程；提交草稿失败/取消不清，成功 pump 里清）；`git_op_pump` 挂两帧（welcome 7068/主帧 7077，与 payload_pump 并排）——成功：清草稿、关两窗、refresh_git＋diff 重载＋已完成；失败：保窗展示输出；取消：关窗＋“已取消”。`draw_git_dialogs` 末尾加进度窗（运行＝description 正在执行＋进度条 label=phase＋取消钮 DANGER/cancelling 门；失败＝红字摘要＋只读输出 textarea＋关闭钮）；菜单 push/pull 项、面板提交钮、提交对话框提交钮在作业期间置灰（面板钮对 COMMIT 另带 loading）。7 个 i18n 键双表表尾追加（无占位符，无 `{0:d}` 风险面）。
- **④ 布局/语义探针** `tests/dialog_layout_test.c` 增两探针：`probe_git_op_dialog_render`（运行有进度 “55%”＋phase 节文本、运行提交无进度无 “55%”、失败红字＋输出标签＋关闭钮；三态互斥按钮存在性）与 `probe_git_op_pump`（自建假 git 走真实作业线程：失败保窗＋err/output 落位、成功关两窗清草稿＋UI_RESULT_OK、取消关窗＋UI_GIT_OP_CANCELLED）。

### 调试记录（两处返工）

- git_async_test 首跑 “Executable not found (127)”：假 git 落在 `<tmp>/bin/git` 但未建 bin 目录，write_file 静默失败。补 `mkdir(bin_dir)` 后四态全过。
- 新探针首版驱动 draw_frame，pump 会真解引用渲染探针放的判空假指针（`(fc_git_op_job *)1`，lldb 崩点 fc_git_op_poll +25 读取作业体 percent 偏移）。渲染态改为直调 static `draw_git_dialogs`（pump 语义另由真作业探针覆盖），此后 dialog_layout_test 单跑 PASS。

### 验证与产物对账（2026-12-30）

- 宿主 `make` 无错；全量回归 `zsh .temp/run_tests2.sh` 全日志重定向：**pass=34 fail=0**（基线 33＋新增 git_async_test；dialog_layout_test 在 33 内计入并新增两组探针）。基线口径见 0112 三轮修正记录。
- `make CROSS=win` 双架构过：x64 3495936 字节 / i686 3520000 字节。
- 作业行为验证为 macOS 宿主假 git 路径；Windows 实机（含真实 git push 长网络路径、--progress 在真实 stderr 管道下的进度解析）未测，走 VM 批次。

## 遗留与未测项

- Windows 7/10 实机：作业窗在实系统的表现、真实 `git push --progress` 的进度解析，与 0111/0112 的实机项并入同一 Win7 VM 批次。
- push/pull 超时上限仍 30s（与同步层持平防行为漂移）；异步化后已具取消兜底，放宽到 300s 属后续项。
- refresh_git 仍同步（open_workspace:758 的 is_repo 消费契约，详见“明确不做”）；其实 15 处调用里仅 open_workspace 真正依赖同步返回，其余为 fire-and-forget，如需消除帧阻塞再立专项。
- 菜单项置灰无像素级断言（menu_item 的 .disabled 布尔在渲染层，重入保护由 git_op_begin 兜底断言）。

## 提交与推送

- 五笔本地提交（0113）：`ca48c54`（切① git 层作业族）、`d53dfcd`（切② git_async_test）、`a66eb12`(切③ main.c 接线）、`95c950b`（切④ dialog_layout_test 探针）、`b095dc2`（任务档收口）。
- 三远端推送（2026-12-31，随 0114 批次同行）：origin / gitee / gitcode 三端 `git push <remote> main` 均返回 `cab48ac..76592c0 main -> main`（gitcode 钩子检查 PASSED）；`git ls-remote` 三端 main 指针核对一致 `76592c0`。同批推送还捎带了 `2137f49`（0112 推送补记）。
