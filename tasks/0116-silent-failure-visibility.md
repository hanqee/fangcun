# 任务：批次 C——静默失败可见化修复

状态：进行中

## 目标、范围与验收条件

- 目标：把五处"静默失败/静默截断"改为用户或模型可见的结果，消除无声的错误被吞：
  1. C1（#6）：extra flags 校验遇含引号条目整条静默跳过（project.c 三连检＋单文件 split_into 无引号语义）——改为显式报错提示并中止，不再当作"没有 flags"继续；
  2. C2（#7）：agent `apply_patch` 三合一：非原子写（fopen "wb" 截断重写）、strstr 只替换第一处、回报无命中数——改为写前查重落老文本、全量替换、回报真实命中数与失败原因；
  3. C3（#8）：`ide_build_run` 忙时静默 noop 仍对模型回 "build and run triggered"——改为回真话（忙/无标签/保存失败的真实状态）；
  4. C4（#9）：`FC_SUITES_MAX/FC_DIRS_MAX/FC_TOOLCHAIN_DIRS_MAX` 等容量静态截断静默丢弃——改为越界可见提示（计数与日志）；
  5. C5（#10）：MI console 流（gdb 告警文本）进环形缓冲后无任何消费者——调试面板加可见出口。
- 范围：src/project.c、src/main.c（agent_execute_tool 与调试面板）、src/toolchain.c（或其调用点）、src/debug_ui.c/debugger.c、i18n 文案键。不包含批次 A/D/E 的任何条目。
- 验收条件：
  - C1：含引号的 flags 触发显式错误消息（界面可见），构建不继续假成功；
  - C2：apply_patch 命中多处时全部替换；写失败时原文件内容不被截断破坏；响应携带命中数；
  - C3：忙时启动请求的响应如实反映未触发；
  - C4：套件/目录越界时 UI 或日志可见（不再无声丢弃）；
  - C5：调试中 gdb 输出的 console 文本在面板可读；
  - 全量回归通过；`make CROSS=win` 双架构通过。

## 实施记录

- 2026-12-31：任务立案，开始代码定位。
- 2026-12-31 五刀落码（同一轮改动，提交按职责分组）：
  - **C1**：新增 `fc_flag_quote_check(cfg)`（single_file.c，i18n 键 `UI_BUILD_FLAG_QUOTES`）统一检查三个用户串（extra_cflags／extra_cxxflags／link_libs）；单文件侧挂在 `build_run_internal` 文档校验之后（平台分流之前，Win 阻塞链同样覆盖），消息落 `out->build_output` 并经 on_chunk 流给构建面板；项目侧挂在 `fc_project_build_live` 入口，消息落 `out->output`（configure 输出缓冲，随 main.c 镜像进面板）；project.c 三处 `!strchr(...,'\"')` 静默跳过条件移除（入口已整体拒绝）。
  - **C2**：`ide_apply_patch` 替换分支改两遍法全量替换（先数命中数、按命中数扩容、倒序替换保偏移），落盘改 `agent_write_atomic`（写 `<path>.fctmp` 成功后再 rename 替换；POSIX rename 原子替换，Windows 走 `MoveFileExW(REPLACE_EXISTING)`），写失败原文件字节不动；新建文件分支同样走原子写；响应带真实命中数 "patched %s (N occurrence(s) replaced)"。旧实现的两处修复（扩容防堆写穿、整文件回写防丢头）语义保留在重写中。
  - **C3**：`run_file`/`run_project` 两个 void 静默 guard 函数删除，合并为 `build_run_dispatch(a, err, cap)`——返回 1＝已受理、0＝未启动并给英文原因（无标签/忙/保存失败/非可运行工程/启动失败）；agent 分支 `ide_build_run` 按真实结果回话，UI 入口 `build_run_action` 忽略返回值行为不变。
  - **C4**：toolchain.c `add_dir` 目录表满时 `FC_LOGW` 留痕；`fc_toolchain_scan` 套件表撞上限时记录跳过的剩余目录数。
  - **C5**：`fc_dbgui_view` 增 `console[FC_DBG_CONSOLE_CAP+1]/console_len`（多一字节终止符供当 C 串读），`publish()` 每拍随表拷入；`fc_dbgui_draw_body` 在控制行下方新增"调试输出"区（尾部最多 12 行，空会话不占布局），i18n 键 `UI_DEBUG_CONSOLE`。
  - i18n：两个新键按"只追加"约定放 i18n_keys.inl 文件末尾（首次误插中部已纠正），en 表同步。
  - 测试：build_flags_test 增 C1 三组断言（项目 extra_cflags 引号、项目 link_libs 引号、单文件两案＋无引号基线）；agent_patch_test 增 C2 三用例（多处全替换＋命中数、0 命中不落盘、目录只读写失败原文件不动）；debug_ui_test 假 gdb 启动横幅加一行 `~"..."` 流并在 READY 后断言快照可读；agent_patch_test 经 .temp/run_tests2.sh 纳入套件（套件脚本 gitignored，改动仅本地）。
- 2026-12-31 回归修正：首轮 35 用例 34 绿 1 BUILD-FAIL——`workspace_tabs_test.c:88` 调用已删除的 `run_file`（C3 合并残留）；该处原语义为单文件 F5，等价改为 `build_run_action(a)`（此后非 project_mode，分发仍走单文件支路）。重跑全量待出。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0116-silent-failure-visibility.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| （待实施后填写） | | | |

## 遗留问题与下一步

- （待实施后填写）

## 外部参考

- 无。本任务不引入外部内容。
