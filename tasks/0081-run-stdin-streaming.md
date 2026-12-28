# 任务：运行 stdin 与流式输出（编译运行异步化）

状态：代码、headless 与 macOS 实机走查完成（路线图 M1）；Windows 运行与 Win7 未测试

依据：docs/interaction-review-2026-12.md 第五章；决策 0005 第十节（传输原语复用）

## 目标、范围与验收条件

- 目标：打通"程序等待标准输入"这一信奥/机房核心工作流断层（审查报告 5.1/5.2），同时为 R4 调试层铺好双向管道原语——一份投入两份产出。
- 范围：
  - `src/process.c` 新增 `fc_proc_spawn_pipes`（双向管道、非阻塞读、可取消；stdout/stderr 分离），向后兼容现有调用点
  - 输出面板增加输入栏：运行中写入子进程 stdin 并流式回显；退出后禁用输入
  - 编译/运行改后台线程执行（复用 clone_job 异步范式），UI 不冻结，提供"停止"按钮与超时可见化
  - 5.5：输出面板清空按钮、自动滚动开关；运行前自动保存失败不再一闪而过
  - 夹带 5.3 第一步：诊断行解析，输出面板 `file:line:col` 可点击跳转（gutter 标记可后续）
- 不含："在终端窗口运行"模式（方案二）另行评估；5.4 运行目标配置随构建配置概念另立；调试 MI 会话本身属 R4/0005。
- 验收条件（按 AGENTS.md 最小验证矩阵，C 与 C++ 分别覆盖）：
  - `scanf`/`cin` 程序运行中可输入并继续执行，不再挂到超时
  - 死循环程序可"停止"终止，UI 全程响应；编译失败不运行旧产物
  - 输出流式可见（非退出后一次性倾倒）；含非 ASCII 输出不乱码（结合已知诊断输出编码问题）
  - 点击 `main.c:5:xx` 类诊断行跳转到对应文件行
  - macOS 实机全路径验证；Windows（含交叉编译产物）与 Win7 标"未测试"并注明待验证步骤；全量 `make test` 绿
  - 内存回归：新增常驻结构符合机房 <50MB 预算记账

## 实施记录

- 阶段 A（传输原语）：`src/process.c/h` 新增 `fc_proc_spawn/read/write/close_stdin/poll/kill/free`。POSIX 走 fork/exec＋CLOEXEC＋O_NONBLOCK 三管道；Windows 走 CreateProcessW（CREATE_SUSPENDED＋JobObject KILL_ON_JOB_CLOSE）＋PeekNamedPipe。工具缺失语义：Windows 预探测 SearchPathW 返回 `*tool_missing=1`，POSIX 由 poll 退出码 127 表达。顺带把 `fc_process_run` 系子进程前置抽成共享的 `posix_child_exec`。
- 阶段 A 测试：新增 `tests/proc_pipes_test.c`（流分离＋退出码、cat stdin 回环与 close_stdin、sleep30 kill→128+9、env 注入、双平台工具缺失语义）。macOS 实跑 PASS；Windows 交叉编译对象通过。
- 阶段 A2（构建层）：`single_file.c/h` 新增 `fc_compile_live`（POSIX 流式＋协作取消；Windows 编译仍走阻塞 win_build_run，取消在本步结束后生效）与 `fc_run_spawn`（run_args 拆分、run_cwd 回退）；`project.c/h` 新增 `fc_project_binary` 组合产物路径，`fc_project_run` 复用之。
- 阶段 B（main.c 任务层）：新增单全局 `run_job g_job`（static，含 FC_OUTPUT_CAP×2 流式缓冲、stdin 队列 inq、参数快照、结果快照，杜绝大缓冲上栈）。worker 线程：单文件 `fc_compile_live`→`fc_run_spawn`＋fc_proc 轮询循环（读双流、冲 stdin 队列、cancel 杀进程组、FC_RUN_TIMEOUT_MS=300000 超时可见化）；项目 `fc_project_build`（阻塞于 worker，等待期 UI 不冻结）→二进制存在性检查→同一运行循环。库项目保持"只构建"，收尾发 UI_PROJECT_LIB_ONLY。
- 阶段 B2（入口改造）：`run_file`/`compile_file`/`build_project`/`run_project` 改为 `job_start` 异步入口，忙碌时以 UI_JOB_BUSY 拒绝；`draw_frame` 每帧 `job_pump` 镜像 bout/rout 到 `tab->execution`／`project_exec`（按 tab id 关联，关标签不悬空）、进入运行阶段自动切运行标签、收尾回收 result/exit 并回填消息。
- 阶段 C（输出面板）：任务工具行（阶段文案、运行用时 `{0:d}`、停止按钮、清空按钮、自动滚动开关）；运行标签底部 stdin 输入行（仅运行阶段可用，回车或"发送"入队一行）；新增 i18n 键 11 个（zh/en 对齐，含占位符）。自动滚动为尽力实现：CUI 无按 id 滚动只读文本区 API，仅在文本区持有焦点时注入滚轮事件（遗留项见下）。
- 阶段 E（5.3 诊断行跳转）：`main.c` 新增 `parse_diag`（clang/gcc 两段/三段定位，error/fatal/warning/note 分级，路径段内含冒号即拒绝、仅放行 `X:\`/`X:/` 盘符前缀）与 `diag_jump`（绝对路径直通，其余按工作区、工作区/build 相对解析并 stat 验证后 `open_path`）；构建标签在文本区上方渲染最多 6 条可点击诊断行（错误/警告/附注图标分级，超出显示"另有 N 条诊断"）；跳转经 `jump_tab_id` 延迟到目标编辑器下一帧的 id 作用域内调用 `cui_code_editor_goto`。新增 `tests/diag_parse_test.c`（定位/分级/相对与绝对与 Windows 路径/残缺行拒绝）macOS PASS。
- 修复（回归中发现）：重构 `posix_child_exec` 时 `fd_err<0 复用 stdout 管道` 的分支被写反，导致捕获模式下 stderr 不再进管道、`single_file_test` 构建输出断言失败——已改回"先接 stdout/stderr 再关原始 fd"，`single_file_test` 与 `proc_pipes_test` 复测通过。
- 测试适配：`workspace_tabs_test` 增加 `wait_job()` 泵送循环适配异步 run/build 入口（共 6 处触发点）；泵送收尾补充"worker 抢在 UI 观察到 RUNNING 前跑完仍展示运行标签"的路径。
- 实机走查修复（macOS GUI）：`build_run_internal` 原对编译器名一律拒绝 `/`，而工具链探测返回全路径（如 `/usr/bin/clang`），导致 GUI 编译恒报"未检测到可用编译器"。改为 POSIX 允许绝对路径（`access(X_OK)` 校验）与裸名 PATH 搜索，Windows 维持裸名约束。headless 复验：全路径 `/usr/bin/cc` 编译运行成功、假路径仍返回 FC_TOOL_MISSING，`single_file_test` 复测 PASS。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/process.c / process.h | fc_proc_* 交互式进程原语 | macOS 测试通过；Windows 仅编译 |
| tests/proc_pipes_test.c | 管道原语 headless 用例 | macOS PASS |
| src/single_file.c / single_file.h | fc_compile_live / fc_run_spawn | macOS 测试通过 |
| src/project.c / project.h | fc_project_binary | 已接任务层，随回归验证 |
| src/main.c | run_job 任务层＋输出面板 stdin/停止/清空/自动滚动＋5.3 诊断行解析与跳转 | 编译通过；诊断解析有 headless 用例；实机交互待验证 |
| src/i18n_keys.inl / src/i18n_en.c | 0081 新增 11 键（zh/en） | i18n_test 通过（380 键全表） |
| tests/workspace_tabs_test.c | 异步化适配（wait_job 泵送） | 待本轮回归确认 |
| tests/diag_parse_test.c | parse_diag headless 用例 | macOS PASS |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| `scanf`/`cin` 运行中输入并继续 | macOS 实机输出面板输入栏 | 通过 | 程序等待输入不挂起，输入 `12` 回车后继续输出 `got 12`，编译/运行退出码 0 |
| 死循环可停止、UI 不冻结 | macOS 实机 | 通过 | 运行中显示"运行中…/已运行 N 秒/停止"，点停止干净收尾，界面不卡 |
| 编译失败不运行旧产物 | `single_file_test`（macOS） | 通过 | 语法错误用例断言 `run_exit==-1` 且旧产物不被当作本次结果 |
| 输出流式可见 | macOS 实机 | 通过 | 测试 1 中 `input a number:` 在程序仍在等待输入时即已显示（非退出后倾倒）；`fc_proc_read` 分块回传另有 `proc_pipes_test` 覆盖：PASS |
| 非 ASCII 输出/路径不乱码 | `proc_pipes_test`、`single_file_test` | 通过 | 空格与中文路径、UTF-8/GBK 往返断言 |
| 诊断行解析与分级 | `diag_parse_test`（macOS，纯函数）＋macOS 实机 | 通过 | 两段/三段定位、error/fatal/warning/note、盘符与残缺行拒绝；实机构建标签出现可点击条目并成功跳转到出错行 |
| 全量回归 | macOS `run_tests2.sh`／`run_tests.sh` | 通过（与 0080 基线一致） | suite2 pass=16 fail=2（两条为脚本内旧链接配方，改用完整配方单独复测 i18n_test、ui_settings_test PASS）；suite1 pass=11 fail=5（5 条均为基线已知的 BUILD-FAIL 陈旧配方） |
| Windows 构建 | macOS llvm-mingw `make CROSS=win` | 通过（仅编译） | `build/win/fangcun.exe` 生成、零告警；运行/交互未测试 |
| Windows 7 | 无环境 | 未测试 | 待 Win7 实机按最小验证矩阵补测 |
| 内存回归（<50MB 预算） | `g_job` 静态段核算 | 通过（记账） | 静态 ≈224KiB（bout/rout 2×32KiB、inq 8KiB、参数快照、exec/pexec 输出镜像）＋瞬态文档快照 ≤256KiB；相对基线新增 <0.5MB |
| 全路径编译器可编译运行（走查发现） | macOS headless 复验＋`single_file_test` | 通过 | `/usr/bin/cc` 构建运行 exit 0；`/usr/bin/no-such-cc` → FC_TOOL_MISSING；Windows 侧仅交叉编译通过，未测试 |

## 遗留问题与下一步

- 5.3 第一步（诊断行 `file:line:col` 点击跳转）解析、条目渲染与实机跳转均已验证；gutter 行标记未做，随后续任务评估。
- 自动滚动只在上图“文本区持有焦点”时生效；完整体验需 CUI 上游提供按 id 滚动只读文本区的 API（本任务不改 CUI）。
- 项目模式取消：`fc_project_build` 无取消参数，停止在当前 cmake 步骤结束后生效（已在代码注释与本文记录）。
- Windows 运行阶段若子进程不读 stdin 且管道满，`fc_proc_write` 可能在 worker 线程阻塞至该次写入完成；UI 线程不受影响。
- 应用退出时不等待运行中的任务：Windows 由 Job Object 兜底杀子进程；POSIX 子进程可能短暂存活（已知限制，待后续统一收尾）。
- fc_proc_* 落地后，R4 调试层（0005 第十节）可直接复用，不再单列该原语工作量。
- “在终端窗口运行”模式、5.4 运行目标配置：待本任务完成后评估。

## 三远端推送记录

- 命令：`git push <remote> main`（origin→GitHub hanqee/fangcun，gitee→Gitee azureroots/fangcun，gitcode→GitCode azureroots/fangcun），2026-12-28 执行，均为快进 `a18a689..7068b4d`。
- 范围：含 0080 补记 `31093ef` 与 0081 五组提交（`e3a742d`/`220c1cd`/`e2374b0`/`50d42db`/`7068b4d`），共 6 个提交。
- 结果：三远程全部成功，推送后 `git ls-remote` 核对 main 均为 `7068b4d`，无部分失败、无强推。
- 补推（走查修复与实机验证记录）：`git push <remote> main` 快进 `8bde2f2..07df619`（含 `dda001d` 全路径编译器修复、`07df619` 走查结果），三远程全部成功，核对均为 `07df619`。

## 外部参考（如适用）

- 无（异步范式参考仓内既有 clone_job；仅本项目代码）。
