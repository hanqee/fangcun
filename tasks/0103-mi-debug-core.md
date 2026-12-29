# 任务：0103 MI 调试核心——解析层与会话层（清单第 20 项 / 0005 R4 前半）

状态：进行中

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §十（零 Python GDB/MI 分层：传输 fc_proc_spawn → 解析 mi_parse → 会话 debugger → 渲染 stl_render → UI 只消费 fc_debug_state）、§十五门禁③；tasks/0102（自编 gdb 已装载荷树，Win7 实机未测）。

## 目标、范围与验收条件

- 目标：落地 MI 文本的纯函数解析层与 gdb 会话状态机，为断点/调用栈/变量 UI 与 stl_render 提供可 headless 验证的底座。
- 范围（本批）：`src/mi_parse.h/c`、`src/debugger.h/c`、`tests/mi_parse_test.c`、`tests/debugger_test.c`、Makefile 规则；**本批不做** UI（变量视图/断点标记）、stl_render、Win7 实机验证。后续批次在本记录续写。
- 验收条件：
  - mi_parse 纯函数：结果/执行/状态/通知/控制台/目标流与 `(gdb)` 提示逐一可判定；字段查找支持串/元组/列表；畸形与容量溢出返回错误不越界；不依赖进程与 UI。
  - debugger 会话层：spawn `gdb --interpreter=mi2`（复用 fc_proc_spawn 管道）、命令令牌队列、非阻塞 pump、断点表/停止原因/帧列表/varobj 表状态可查；终止与 gdb 早亡路径有明确状态；main.c 本批不消费（链接级集成即可）。
  - 测试：mi_parse 用固定 MI 文本样例断言；debugger 用假 gdb 脚本（读 stdin 吐罐头 MI）驱动，行为等价断言，不依赖真 gdb；macOS 全量构建零新增警告、run_tests2 基线不劣化。
  - Windows 实机断点命中：属 VM 批次（门禁①/③），标未测试。

## 设计要点

- 传输复用 0081 的 `fc_proc_spawn/fc_proc_read/fc_proc_write/fc_proc_kill`（即 0005 所称 fc_proc_spawn_pipes 的现名）。
- 记录结构：定容节点池＋字符串池（`fc_mi_record`），避免逐记录 malloc；`~`/`@` 流记录只解 C 转义不做结构解析。
- 会话泵语义：每 tick `fc_proc_read` 取字节入流缓冲 → 按行切完整记录 → 派发（令牌匹配结果、异步事件入状态）→ 无未决命令时写队列下一条；`fc_proc_write` 可能短写，队列保留余量。
- 断点模型以 `file:line` 为主键，gdb 断点号回填；pending 断点（未加载）保留。
- 终止语义：`-gdb-exit` 先行，超时/拒绝则 `fc_proc_kill`；状态机 `FC_DBG_EXITED/FC_DBG_FAILED` 区分正常退出与启动失败（tool_missing）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/mi_parse.h / .c | MI2 记录/值结构解析（纯函数） | 本批 |
| src/debugger.h / .c | fc_debug_state 会话状态机 | 本批 |
| tests/mi_parse_test.c | 罐头 MI 文本断言 | 本批 |
| tests/debugger_test.c | 假 gdb 脚本驱动会话行为 | 本批 |
| Makefile / .temp/run_tests2.sh | 新模块规则与测试接线 | 本批 |

## 实施记录

- `src/mi_parse.h/c`：定容 `fc_mi_record`（320 节点＋8K 字符串池，无 malloc）。`fc_mi_parse_record` 解析单行记录：令牌号、`^done/^error/^running`、`* + =` 异步类（事件名存根节点 key）、`~ @` 流记录仅解 C 转义；值支持引号串（`\" \\ \n \x \NNN` 等）、元组、列表（元素可带 `frame=` 前缀键）、裸标量。畸形/超限一律返回错误且不信任输出（先写本地 tmp 再整体拷贝）。`fc_mi_frame_next` 按行分帧：空行与噪声行丢弃计入 `*consumed`、`(gdb)` 提示（含无换行尾缀与同行前导两种形态）、单行超 `FC_MI_MAX_LINE` 判 `FC_MI_OVERFLOW`。访问器 `fc_mi_find/first_child/next_sibling/text/number` 全部越界安全。
- `src/debugger.h/c`：`fc_debug_phase` 七态（IDLE/STARTING/READY/RUNNING/STOPPED/EXITED/FAILED）＋`fc_debug_state`（断点表 file:line 主键＋号回填＋pending、帧表、变量表、停止原因、控制台环形缓冲）。`fc_debug_start` 复用 `fc_proc_spawn`（`--interpreter=mi2 -q [exe]`）；`fc_debug_pump` 每拍 读流→分帧→派发→（无未决令牌时）写队首一条，命令入队即带 `\n`、写出时前缀令牌号（`N cmd`），短写以 `send_off` 续写；`^error` 入 `error_msg`；`*stopped` 顶帧入表并终结执行命令（异步语义）；`=breakpoint-created/-modified` 回填号、`-deleted` 按号移除；`-gdb-exit` 先行、`fc_debug_kill` 兜底；POSIX 下 gdb 缺失经退出码 127 归 `FC_DBG_FAILED`。
- 实现期实测修正（会话测试暴露）：① 命令写出漏加令牌前缀导致结果永不匹配、队列卡死——补 `"%d %s"` 前缀；② 入队带 `\n` 后写出长度又多加 1 字节写出 NUL——改为 `strlen(cmd)`；③ 假 gdb 必须回显令牌才等价真 gdb——测试脚本已回显。
- `tests/mi_parse_test.c`：罐头记录覆盖六类＋提示、转义引号/换行解码、嵌套元组/列表、裸标量；畸形 12 例全拒；键超长/节点超限/行长超限判 `FC_TOO_LARGE`；分帧 8 组（空行、不完整尾、无换行提示、提示同行、CRLF、超长行溢出与噪声跳过、`~` 内转义不破坏分帧）。
- `tests/debugger_test.c`：`/bin/sh` 假 gdb（按命令罐头回显）驱动十组流程：STARTING→READY、断点 pending→回填号、`-exec-run`→running→breakpoint-hit→STOPPED（含顶帧、控制台文本、执行命令随停止终结）、栈刷新两帧、局部变量两行、删除断点（通知驱动移除）、`-gdb-exit`→EXITED、未启动命令 FC_INVALID、gdb 缺失→FAILED、队满 FC_CONFLICT 与 kill 收敛。
- `Makefile`：新增 `mi_parse.o/debugger.o` 规则并入 `fangcun` 链接清单；`.temp/run_tests2.sh` OBJS 同步、两测试加入含 `cui.o` 链接组。

## 验证结果

- 全量 `make`：通过，新模块零警告（重编 `mi_parse.o/debugger.o` 复核）。
- 回归套件（.temp/run_tests2.sh）：**22 PASS / 2 FAIL**——基线 20/2 不劣化，新增 `mi_parse_test`、`debugger_test` 均 PASS。
- 会话测试为假 gdb 驱动的行为等价断言（macOS，无真 gdb）；`FC_DBG_EXITED/FAILED` 双路径、短写续写、队满拒绝均覆盖。
- 未执行：真 gdb 会话（macOS 未装 gdb；Windows 实机断点命中属门禁③）；UI 消费 `fc_debug_state`（后续批次）；Windows 交叉构建仅静态过 `make CROSS=win` 未单列（本批未跑，见遗留）。

## 遗留问题与下一步

- UI 批（变量视图/调用栈/断点标记消费 fc_debug_state）、stl_render P-a（§十一四类容器＋回落语义）在本记录后续批次续写。
- 调试要求 `-g` 构建联动（§10.4 构建配置概念）未在本批。
- 本批两新模块未跑 `make CROSS=win` 交叉编译验证（纯 C99 无平台代码，风险低），随下一批补核。
- Win7 上真 gdb 会话行为属 VM 批次；macOS 无 gdb，会话测试仅假脚本驱动，真实行为不外推。
