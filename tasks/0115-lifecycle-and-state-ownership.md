# 任务：批次 B——作业生命周期与状态归属修复

状态：已完成

## 目标、范围与验收条件

- 目标：修复三轮设计审查核验属实的四项状态归属与生命周期缺陷，消除数据丢失与跨工作区状态泄漏：
  1. B1：关闭文件夹/切换工作区不终止运行中 job（build/run 持续占用、结果无人接收）；
  2. B2：调试断点预置表 `pre[]` 为进程级 static，跨工作区泄漏，基名回退使两个工作区的 `main.c` 互撞；
  3. B3：调试启动一次性下发预置断点（上限 64）而任务队列容量 16，超 16 静默丢弃且永不重发；
  4. B4：选项对话框预览重扫污染运行时工具链表后，草稿改回保存值点“确定”跳过重扫，污染留存到重启。
- 范围：src/main.c（job 层接线）、src/debug_ui.c（pre 表归属与分批下发）、src/debug_ui.h、选项提交路径。不包含批次 A（Windows 单文件编译链）、C、D、E 的任何条目。
- 验收条件：
  - B1：job 活跃时执行关闭文件夹与打开（切换）工作区，job 被停止且不再向已关闭工作区投递输出；对应 headless 测试或探针断言调用路径；
  - B2：工作区 A 打开时设置断点，切换/关闭后断点表清空，工作区 B 同名 `main.c` 不显示 A 的断点；基名回退不再跨工作区命中；
  - B3：预置 ≥20 个断点后启动调试，全部断点下发生效（分批机制），调试既有回归不破；
  - B4：模拟“预览改走 → 草稿改回保存值 → 确定”序列，确定后运行时工具链表与实际保存的编译器根一致；
  - 全量既有回归测试通过（macOS 环境；涉 Windows 分支的行为沿用既有交叉编译约束，标“未测试”不外推）。

## 实施记录

- 2026-12-31：任务立案，开始代码定位。
- 2026-12-31 切①（B1）：`apply_workspace`/`close_folder` 在 `fc_dbgui_stop()` 旁新增 `job_stop(a)` 接线（前置声明一处）；两函数此前只停调试会话，在途构建/运行作业继续跑且输出无处投递。`job_stop` 仅置 cancel 标志非阻塞，worker 于编译流/运行循环轮询点退出。workspace_state_flow_test 增白盒断言：预置 `g_job.active=1` 后切换/关闭工作区，断言 `g_job.cancel==1`。全量回归 34/34 绿后分两笔提交（feat(main) d47dd38＋test 58592bb）。
- 2026-12-31 切②（B2+B3）：debug_ui 断点归属与批量下推：
  - API：`fc_dbgui_start` 增第 4 参 `ws_path`；`fc_dbgui_toggle_breakpoint`/`fc_dbgui_bkpt_lines` 首参加 `ws_path`；
  - `pre[]` 条目录登记时工作区 `ws`（空＝未归属，保留跨工作区可见的散文件语义）；会话侧记 `sess_ws`，READY 波与 `bkpt_lines` 过滤均按"同工作区或未归属"；
  - `TASKQ` 16→80（一拍放下 64 预置＋裕量），READY 波加"队满缓一拍"防溢出；放弃 pending-insurance 重发方案（复杂度不值）；
  - debug_ui_test 全量改新签名并新增 §8：他工作区/未归属/同基名串显、24 条批量一次 READY 波 26/26 送达（假 gdb 命令日志计数）；stub 同步四参/三参签名。
  - 全量回归 34/34 绿，分两笔提交（feat 1ae9b62＋test 309e0d6）。
- 2026-12-31 切③（B5 补账）：`ws_sync_rename_state` 改写 `doc.path` 时同步 `doc.language = fc_lang_of(new)`；workspace_context_menu_test 改名段新增 .c→.cpp 二次改名断言（语言跟随 FC_CPP、fc_save 直接成功、git 差异路径改写），后续落盘探针连锁改 .cpp。旧缺陷：换扩展名改名后保存必因新旧语言不一致报 FC_INVALID，需重开文件。分两笔提交（fix be7fffa＋test 03de59c）。
- 2026-12-31 切④（B4）：`options_commit` 重扫条件由仅 `kit_changed` 扩为 `kit_changed || draft_preview_rescan`（预览时已记录污染标志，确定路径此前未消费）；options_draft_test 新增 §11 模拟"预览改走→草稿改回保存值→确定"，断言运行时表按保存根重建、标志消费、确定关窗。分两笔提交（fix 25aa419＋test d7559d9）。
- 2026-12-31 收口：末次全量回归 `zsh .temp/run_tests2.sh` **pass=34 fail=0**（含本批四个新断言用例）；`make CROSS=win` 双架构通过——x64 3,497,984 B、i686 3,521,536 B，i686 零警告，x64 仅剩 0105 S3 遗留的 `oqs` 未使用变量警告（与本批无关，遗留于"六、遗留问题"）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 切①job_stop 接线／切③doc.language 同步／切④确定重扫 | 已验证 |
| `src/debug_ui.h` | 断点 API 加 ws_path 参数；TASKQ 语义注释 | 已验证 |
| `src/debug_ui.c` | pre[] 工作区过滤、sess_ws、TASKQ 16→80、READY 波防溢出 | 已验证 |
| `tests/workspace_state_flow_test.c` | 切①白盒断言（切换/关闭置停） | 已验证 |
| `tests/debug_ui_stub.c`、`tests/debug_ui_test.c` | 切②新签名与 §8 归属/批量回归 | 已验证 |
| `tests/workspace_context_menu_test.c` | 切③换扩展名改名回归 | 已验证 |
| `tests/options_draft_test.c` | 切④预览污染确定重扫回归 | 已验证 |
| `build/win/fangcun.exe`、`build/win-i686/fangcun.exe` | 交叉编译闸门产物（不进 Git） | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| B1 作业置停 | workspace_state_flow_test 白盒断言：预置 g_job.active 后切换/关闭工作区断言 cancel 置位 | 通过 | d47dd38/58592bb 套件输出 |
| B2 跨工作区断点隔离 | debug_ui_test §8：他工作区/未归属/同基名互查 | 通过 | 309e0d6；假 gdb 日志计数 |
| B3 批量下推不丢 | debug_ui_test §8：24 条预置＋2 条全局＝26/26 送达（TASKQ 80） | 通过 | 同上（`-break-insert` 日志行数=26） |
| B5 换扩展名改名 | workspace_context_menu_test：.c→.cpp 后语言 FC_CPP、fc_save FC_OK | 通过 | 03de59c |
| B4 确定路径重扫 | options_draft_test §11：污染后改回保存值→确定，运行时表无 `POLLUTED` 残留 | 通过 | d7559d9 |
| 全量回归 | `zsh .temp/run_tests2.sh`（macOS，先 make） | 通过 | **pass=34 fail=0** |
| 交叉编译 | `make CROSS=win` 与 `WINARCH=i686` | 通过 | x64/i686 exe 均链出；仅遗留 oqs 警告 |

## 遗留问题与下一步

- Windows 实机行为（本批改动含 debug_ui 线程与 job 层）：未测试，留 VM 批次（同 0021/0012 口径）。
- `src/main.c` 5804 `oqs` 未使用变量警告为 0105 S3 遗留，与本批无关，随菜单搜索段清理批次处理。
- B3 备选方案"队满 pending 补发"已评估并放弃（READY 波过滤+扩容已覆盖，复杂度不值），如未来预置断点上限提过 80 需回到此题。
- 批次 B 原项 B2"清表时机"最终实现为"归属过滤"而非"关闭时清表"：关闭工作区后旧条目仍在表内但不显示不下发，行为等效且避免清表竞态；如需物理清理可后续在 fc_dbgui_stop 收尾处加。

## 外部参考

- 无。本任务不引入外部内容；三轮审查报告仅作问题定位参考。
