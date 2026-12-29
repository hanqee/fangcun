# 任务：0103 MI 调试核心——解析层、会话层与 STL 渲染层（清单第 20 项 / 0005 R4）

状态：进行中

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §十（零 Python GDB/MI 分层：传输 fc_proc_spawn → 解析 mi_parse → 会话 debugger → 渲染 stl_render → UI 只消费 fc_debug_state）、§十五门禁③；tasks/0102（自编 gdb 已装载荷树，Win7 实机未测）。

## 目标、范围与验收条件

- 目标：落地 MI 文本的纯函数解析层与 gdb 会话状态机，为断点/调用栈/变量 UI 与 stl_render 提供可 headless 验证的底座。
- 范围（首批）：`src/mi_parse.h/c`、`src/debugger.h/c`、`tests/mi_parse_test.c`、`tests/debugger_test.c`、Makefile 规则；**首批不做** UI（变量视图/断点标记）、Win7 实机验证。第二批：`src/stl_render.h/c` 与 debugger varobj 命令；**仍不做** UI 消费与 P-b（map/set 中序展开、unordered 家族）。后续批次在本记录续写。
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
| src/mi_parse.h / .c | MI2 记录/值结构解析（纯函数） | 首批完成 |
| src/debugger.h / .c | fc_debug_state 会话状态机 | 首批完成；第二批补 varobj |
| tests/mi_parse_test.c | 罐头 MI 文本断言 | 首批完成 |
| tests/debugger_test.c | 假 gdb 脚本驱动会话行为 | 两批均扩充 |
| src/stl_render.h / .c | STL 渲染层 P-a（§十一） | 第二批完成 |
| tests/stl_render_test.c | 罐头类型串＋成员行断言 | 第二批完成 |
| Makefile / .temp/run_tests2.sh | 新模块规则与测试接线 | 两批同步 |

## 实施记录

- `src/mi_parse.h/c`：定容 `fc_mi_record`（320 节点＋8K 字符串池，无 malloc）。`fc_mi_parse_record` 解析单行记录：令牌号、`^done/^error/^running`、`* + =` 异步类（事件名存根节点 key）、`~ @` 流记录仅解 C 转义；值支持引号串（`\" \\ \n \x \NNN` 等）、元组、列表（元素可带 `frame=` 前缀键）、裸标量。畸形/超限一律返回错误且不信任输出（先写本地 tmp 再整体拷贝）。`fc_mi_frame_next` 按行分帧：空行与噪声行丢弃计入 `*consumed`、`(gdb)` 提示（含无换行尾缀与同行前导两种形态）、单行超 `FC_MI_MAX_LINE` 判 `FC_MI_OVERFLOW`。访问器 `fc_mi_find/first_child/next_sibling/text/number` 全部越界安全。
- `src/debugger.h/c`：`fc_debug_phase` 七态（IDLE/STARTING/READY/RUNNING/STOPPED/EXITED/FAILED）＋`fc_debug_state`（断点表 file:line 主键＋号回填＋pending、帧表、变量表、停止原因、控制台环形缓冲）。`fc_debug_start` 复用 `fc_proc_spawn`（`--interpreter=mi2 -q [exe]`）；`fc_debug_pump` 每拍 读流→分帧→派发→（无未决令牌时）写队首一条，命令入队即带 `\n`、写出时前缀令牌号（`N cmd`），短写以 `send_off` 续写；`^error` 入 `error_msg`；`*stopped` 顶帧入表并终结执行命令（异步语义）；`=breakpoint-created/-modified` 回填号、`-deleted` 按号移除；`-gdb-exit` 先行、`fc_debug_kill` 兜底；POSIX 下 gdb 缺失经退出码 127 归 `FC_DBG_FAILED`。
- 实现期实测修正（会话测试暴露）：① 命令写出漏加令牌前缀导致结果永不匹配、队列卡死——补 `"%d %s"` 前缀；② 入队带 `\n` 后写出长度又多加 1 字节写出 NUL——改为 `strlen(cmd)`；③ 假 gdb 必须回显令牌才等价真 gdb——测试脚本已回显。
- `tests/mi_parse_test.c`：罐头记录覆盖六类＋提示、转义引号/换行解码、嵌套元组/列表、裸标量；畸形 12 例全拒；键超长/节点超限/行长超限判 `FC_TOO_LARGE`；分帧 8 组（空行、不完整尾、无换行提示、提示同行、CRLF、超长行溢出与噪声跳过、`~` 内转义不破坏分帧）。
- `tests/debugger_test.c`：`/bin/sh` 假 gdb（按命令罐头回显）驱动十组流程：STARTING→READY、断点 pending→回填号、`-exec-run`→running→breakpoint-hit→STOPPED（含顶帧、控制台文本、执行命令随停止终结）、栈刷新两帧、局部变量两行、删除断点（通知驱动移除）、`-gdb-exit`→EXITED、未启动命令 FC_INVALID、gdb 缺失→FAILED、队满 FC_CONFLICT 与 kill 收敛。
- `Makefile`：新增 `mi_parse.o/debugger.o` 规则并入 `fangcun` 链接清单；`.temp/run_tests2.sh` OBJS 同步、两测试加入含 `cui.o` 链接组。

第二批（stl_render §十一 P-a＋varobj 底座）：

- `src/stl_render.h/c`：纯函数渲染层，零 malloc、无进程依赖。`fc_stl_classify` 按 <> 深度取前两个顶层模板实参，剥离 const/volatile/class/struct/union 与 std::（含 `__cxx11::` 内联命名空间），识别 vector/basic_string+string 别名/map/multimap/set/multiset/pair/unique_ptr/shared_ptr；unordered 家族本批不识别（回落）。`fc_stl_render` 输入 varobj 成员行（点分全名，按末段匹配）：vector 用 `_M_start/_M_finish` 差值除元素 sizeof 出 `*(T*)0x.. @ n` 伪数组表达式（上限 1024 截断、vector<bool> 特化不渲染）；string 用 `_M_p`＋`_M_string_length`，SSO 与堆同式（内联时 `_M_p` 本就指向局部缓冲）；pair 走常规子节点；unique_ptr/shared_ptr 按 `_M_head_ptr`/`_M_ptr` 解引用为单元素伪数组，空指针摘要 "empty"；map/set 本批仅 `_M_node_count` 规模摘要（红黑树中序属 P-b）。任一步字段缺失/值不可解析一律 ok=0 回落原始成员视图，不是错误。布局按 libstdc++（GCC 14.2 基线）头文件独立实现，未复制 gdb GPLv3 printer 代码。
- `src/debugger.h/c`：补 varobj 底座（§十一第 3 步依赖）——`fc_debug_var_create/-children/-delete` 三命令与 `st.varos` 定容行表（name 主键 upsert，type/value/numchild）；children 结果无父名时按 `varo_focus` 回填父行 numchild；delete 本地级联移除 `name` 与 `name.` 后代行；停止/恢复运行/局部表刷新整表作废。命令名与表达式做字符集校验（拒引号/反斜杠/控制字符，表达式加引号整体送出）防 MI 命令注入。
- `tests/stl_render_test.c`：罐头类型串 20 余组识别断言（含嵌套模板、`>>` 收尾、`__cxx11`、别名、别名族缺实参判否）；渲染断言覆盖四类容器正常路径、空容器、sizeof 未知、指针倒挂、缺字段、`(nil)`/`<unavailable>` 回落、1024 截断、点分/裸名行匹配、map 规模摘要与参数防护。
- `tests/debugger_test.c`：假 gdb 增 `-var-create/-var-list-children/-var-delete` 罐头回显；新增流程 create→两级 children→叶子行直喂 `fc_stl_render` 得到 `*(int*)0x555555559000 @ 4` 并可再作 varobj 送出→级联删除清零；非法名/非法表达式判 FC_INVALID。
- `Makefile`：`stl_render.o` 规则并入链接清单；`.temp/run_tests2.sh` OBJS 与测试列表同步。

## 验证结果

- 全量 `make`：通过，新模块零警告（重编 `mi_parse.o/debugger.o` 复核）。
- 回归套件（.temp/run_tests2.sh）：首批 **22 PASS / 2 FAIL**；第二批（stl_render＋varobj）后 **23 PASS / 2 FAIL**——基线 20/2 不劣化，新增 `mi_parse_test`、`debugger_test`、`stl_render_test` 均 PASS。
- 会话测试为假 gdb 驱动的行为等价断言（macOS，无真 gdb）；`FC_DBG_EXITED/FAILED` 双路径、短写续写、队满拒绝均覆盖。
- 未执行：真 gdb 会话（macOS 未装 gdb；Windows 实机断点命中属门禁③）；stl_render 的真 gdb 取值链（`sizeof(T)` 求值、伪数组 varobj 实际展开）待 UI 批联调；UI 消费 `fc_debug_state`（后续批次）；`make CROSS=win` 交叉构建（本批未跑，见遗留）。

## 遗留问题与下一步

- UI 批（变量视图/调用栈/断点标记消费 fc_debug_state，衔接 varobj 表＋stl_render 视图）在本记录后续批次续写；渲染层所需的元素 `sizeof` 由该批经 `-data-evaluate-expression "sizeof(T)"` 取得。
- stl_render P-b：map/set 红黑树 `_M_header` 中序逐节点 `_M_value_field` 展开、unordered 家族桶链、deque 分段映射，均未做（现按回落/仅摘要处理）。
- 调试要求 `-g` 构建联动（§10.4 构建配置概念）未在本批。
- 本批各新模块未跑 `make CROSS=win` 交叉编译验证（纯 C99 无平台代码，风险低），随下一批补核。
- Win7 上真 gdb 会话行为属 VM 批次；macOS 无 gdb，会话测试仅假脚本驱动，真实行为不外推。
