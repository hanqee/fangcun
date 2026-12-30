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
| src/debugger.h / .c | fc_debug_state 会话状态机 | 首批完成；第二批补 varobj；第三批补 eval/完成计数 |
| tests/mi_parse_test.c | 罐头 MI 文本断言 | 首批完成 |
| tests/debugger_test.c | 假 gdb 脚本驱动会话行为 | 三批均扩充 |
| src/stl_render.h / .c | STL 渲染层 P-a（§十一） | 第二批完成 |
| tests/stl_render_test.c | 罐头类型串＋成员行断言 | 第二批完成 |
| src/debug_ui.h / .c | 调试 UI 层：worker 会话、变量树展开机、断点双表 | 第三批完成 |
| tests/debug_ui_test.c | 假 gdb＋真 worker 线程的行为断言 | 第三批完成 |
| third_party/cui/cui.h/.c | 本地补丁：行号槽断点红点与槽位点击回执 | 第三批完成 |
| src/main.c 等接线 | 底部调试标签、工具栏/菜单/快捷键、线号槽喂入 | 第三批完成 |
| Makefile / .temp/run_tests2.sh | 新模块规则与测试接线 | 三批同步 |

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

第三批（UI 层：变量视图／调用栈／断点标记，0005 §十 3）：

- `src/debug_ui.h/c`：§10.3 红线执行——新代码全部落在本模块，main.c 只留接线。模块独占一个 `fc_debug_session` 与常驻 worker 线程（20ms 一拍持全局锁整段泵送＋发布快照，UI 线程绝不触泵，绕开 Windows `fc_proc_write` 阻塞）。命令完成判定用会话层新增的 `st.cmd_done` 计数协议（发送前记录、结果超旧值即回执），会话命令天然串行故一次自增即本任务回执。变量树定容节点池 192（key 单调、跨帧稳定；`parent/first/next/last` 链＋平行 `cui_tree_node` 数组）。展开机分级：WAIT_CREATE（`dv<key>`）→BFS（先列根直接子级，再后代扫描补链，至多 12 条命令）→SIZE（`sizeof(T)` 求元素宽）→`fc_stl_render`→ARRAY_EXPR 成功则建 `va<key>` 伪数组挂元素，否则 RAW 子级回落；任一阶段失败或超时（约 6 秒）标退避态，用户再点即重试。容器类局部变量在停止重建时急展开（≤24 个）自动展开显示，其余懒展开；折叠只关开合态不清数据。恢复运行/会话终止整池作废。断点双表：预置表（未启动会话即可点线号槽设断，READY 后自动下推）与会话表合并去重（`fc_dbgui_bkpt_lines`，基名等价比对、升序）。绘制本体：控制行（继续/步过/步入/停止＋状态文本）＋水平分栏，左变量两列树表（`tree_gen` 交替表 id 防旧开合态残留）、右调用栈列表；树展开/折叠/激活与栈点击回投模块。
- `src/debugger.h/c`：补 `fc_debug_eval`（`-data-evaluate-expression`，结果落 `st.eval_value/eval_state`）与 `st.cmd_done`（每条匹配结果与随 `*stopped`/`*running` 终结的执行命令各＋1）；`FC_DBG_MAX_VAROS` 48→128；断点回填改 fullname 优先、无则 file，upsert 与删除按"全等→基名等价"匹配且命中时保留本地全路径（UI 下断点为绝对路径，gdb 回执常给基名）。
- CUI 本地补丁（`third_party/cui/cui.h/c`）：编辑器 opts 增 `bkpts/bkpt_count`（1-based 行号表，线号槽红点，优先于诊断点绘制）、result 增 `gutter_click/gutter_line`（点在行号槽区时回传 1-based 行）；共六处改动，新增字段依赖既有 memset 清零分配路径默认安全。
- `src/main.c` 接线：底部工具窗口标签改 `0=构建 1=运行 2=调试 3=提交记录`（调试固定 index 2，提交记录相关判断全部移 3；旧快照存的 2 下次进入自然覆盖，无害）；工具栏第二组增 CUI_ICON_BUG 启动按钮；执行菜单增启动调试/继续 F8/步过 F10/步入 F11/停止 Shift+F5；编辑器右键菜单增"设置／移除断点"；draw_editor 喂 `bkpt_lines` 并消费 `gutter_click` 切换断点；`close_folder`/`apply_workspace` 先 `fc_dbgui_stop`；`debug_start_action` 解析 kit gdb（无则提示）与产物：项目模式 `fc_project_binary(_exists)`、单文件模式当前标签 `execution.build_dir`＋`program[.exe]`，均未构建时提示先编译运行。
- `src/shortcuts.h/c`：增 `FC_ACTION_DEBUG_*` 五枚举与 F8/F10/F11/Shift+F5 绑定（启动不设快捷键——需已构建产物，误触即提示）。
- `src/i18n_keys.inl`＋`src/i18n_en.c`：新增 26 个调试文案键（标签、按钮、状态、停止原因、错误提示）。
- `tests/debug_ui_test.c`：假 gdb 罐头脚本按 varobj 名动态回显（`dv*` 列 `_M_impl`、`*_M_impl` 列起止指针、`va*` 列 `.[i]` 元素、eval 回 4）驱动真实 worker：预置断点表与命令拒绝、启动→READY 自动下推且合并去重、运行→STOPPED 后栈/根重建、vector 急展开全链（value→"size=4"＋4 元素挂载）、折叠不丢数据、非法 key 拒绝、切帧、断点删除两侧同步归零、停止收尾 alive=0。
- `tests/debugger_test.c`：假 gdb 补 eval 分支；新增 5c 段——`sizeof(int)` 成功落 `eval_value="4"`（state 1→2）、`boom(x)` 走 `^error`（state→3）、含引号/空串判 FC_INVALID。
- 测试暴露的实现/脚本修正：① 假脚本 `printf 'name="%2"'` 非法格式符致 varobj 名回显为空、急展开链卡在 WAIT_CREATE——改 `%s` 传参；② 假脚本 `^error` 文案里的 `\"` 被 sh printf 吞成裸引号，MI 记录解析错位令牌不匹配——改 `\\"` 输出合法 MI 转义；③ 断点回填按全等匹配在 UI 绝对路径口径下重复登记且删除失配——upsert/删除改基名等价并保留本地路径。
- `Makefile`：`debug_ui.o` 规则（`-I$(CUI) -pthread`）并入链接清单、`main.o` 依赖补 `debug_ui.h/debugger.h/stl_render.h`；`.temp/run_tests2.sh` 含 CUI 链接组加 `debug_ui.o`、测试列表加 `debug_ui_test`。

## 验证结果

- 全量 `make`：通过，新模块零警告（重编 `mi_parse.o/debugger.o` 复核；第三批重编 `debug_ui.o/debugger.o/main.o` 复核）。
- 回归套件（.temp/run_tests2.sh）：首批 **22 PASS / 2 FAIL**；第二批（stl_render＋varobj）后 **23 PASS / 2 FAIL**；第三批后测试数增至 26：**23 PASS / 2 FAIL＋1 项随修随过**——`panel_close_id_test` 因提交记录标签 index 2→3 断言失效，改测试常量后单独以同链接行重跑 PASS（该轮日志里记的是修正前的旧源编译结果）；FAIL 仍为基线既有的 `i18n_test`、`ui_settings_test`。新增 `debug_ui_test` PASS。
- `debug_ui_test` 为假 gdb＋真实 worker 线程的行为等价断言：预置断点、READY 自动下推、STOPPED 重建、vector 急展开全链（size=4＋4 元素）、折叠不丢数据、断点删除双侧同步、停止收尾；`debugger_test` 新增 eval 成功/^error/非法表达式三断言。测试暴露并修复：假脚本 printf `%2` 非法格式符、^error 文案 `\"` 被吞致记录错位、断点回填基名等价匹配（见实施记录）。
- 会话测试为假 gdb 驱动的行为等价断言（macOS，无真 gdb）；`FC_DBG_EXITED/FAILED` 双路径、短写续写、队满拒绝均覆盖。
- 未执行：真 gdb 会话（macOS 未装 gdb；Windows 实机断点命中属门禁③）；stl_render 的真 gdb 取值链（`sizeof(T)` 求值、伪数组 varobj 实际展开）已在假 gdb 下闭环，真 gdb 行为待联调；UI 批消费 `fc_debug_state` 已完成接线，`fc_dbgui_draw_body` 与线号槽红点的实际渲染效果本机未跑界面 smoke（无头测试仅覆盖数据链）；`make CROSS=win` 交叉构建（本批未跑，见遗留）。

- 回归套件后续收口：`.temp/run_tests2.sh` 补 CUI 链接桩（仅链给不内联 cui.c 的 `i18n_test`/`ui_settings_test`）消除两处既有 BUILD-FAIL；`ui_settings_test` 随之暴露真失败——version 断言按紧凑 JSON 匹配而 `ui_save_settings` 走 `cJSON_Print` 美化格式，改为 `strstr`＋`atoi` 格式无关校验。全量重跑 **26 PASS / 0 FAIL**。

## 遗留问题与下一步

- 第四批（P-b 首段：map/set 红黑树中序展开）目标与验收：
  - stl_render：MAP/SET 识别后输出 `FC_STL_RB_WALK` 展开模式（count=节点数，显示上限 64 截断），并新增纯函数构造导航/取值表达式（`_Rb_tree_node_base*` 平名 varobj 与 `((std::_Rb_tree_node<value_type>*)0xADDR)->_M_value_field`）；value_type 拼写（map＝`std::pair<const K, V>`，set＝K）由布局层给出。
  - debug_ui：expand 机新增 RB 阶段——eval `&dv…_M_header` 取头地址 → 按后继算法（leftmost 起步，右子树最左、经"右孩子则上溯"回退）以地址链逐节点 create+list `nb<key>_<addr>` 导航 varobj（名字嵌地址绕开 varobj 名 96 上限，命令预算与 3× 时限随 RB 任务放宽）→ 中序挂 `[i]` 子节点，子节点懒建取值字段 varobj。急展开仅出摘要（STAGED），用户点开才走树。
  - 失配路径：头地址求值失败/后继链断裂/预算耗尽/池满 → 保留 size 摘要、stage=-1 可再试，不报错。
  - 测试：stl_render_test 增 RB 视图与表达式构造断言；debug_ui_test 假 gdb 增 map 三节点树（0x1000 头、0x2000/0x3000/0x4000 中序），断言摘要先行、点开得 [0][1][2] 且子节点再展开出 first/second。unordered/deque 段仍属 P-b 后续。
- 第四批实施摘要（2026-12-29）：
  - `src/stl_render.h/.c`：MAP/SET 分支输出 `FC_STL_RB_WALK`（expr 承载 value_type 拼写，`> >` 规范收尾）；新增 `fc_stl_rb_node_expr`／`fc_stl_rb_value_expr` 两个纯构造函数，截断与非法入参返回 0。红黑树布局规则系依 libstdc++ 公开结构语义独立推导，未复制任何 GPLv3 printer 代码。
  - `src/debug_ui.c`：新增 XS_RB_STAGED／XS_RB_INIT_W／XS_RB_WAIT／XS_RB_WALK 四阶段与 `nb<key>_<addr>` 平名导航；`rb_walk_step` 采用 ENTER/ASCEND 双相循环——ENTER 相下潜最左并挂 `[i]`，ASCEND 相上溯找后继，祖先行未齐时回环顶按需补 create/list（一拍一命令不变）；RB 任务命令预算 `count*2+12`、时限 3×；急展开止于 STAGED（仅摘要），`fc_dbgui_toggle_expand` 才走树；CUI_TREE_LOADING 排除 STAGED。中途修正：初版后继上溯遇未取回祖先行即回落，测试暴露后重写为双相补行。
  - `src/process.c`：POSIX `fc_proc_spawn` 一次性 `signal(SIGPIPE, SIG_IGN)`——本批 debug_ui_test 停止阶段写已退子进程暴露 SIGPIPE 杀进程（写侧本就按 EPIPE 返回 -1，屏蔽信号防任一工作线程写连坐）。
  - `tests/stl_render_test.c`：map/set RB 视图（含 set 70 节点截断到 64、`std::map<>` 无实参仅摘要）与表达式构造断言，通过。
  - `tests/debug_ui_test.c`：假 gdb 增 map 局部 `m`、`nb*` 平名回表（四地址树）、`_M_header` 叶子行、按 dv 编号记录 kind（vector/map/pair）分表输出；新断言覆盖 STAGED 不预挂、点开后中序 `[0][1][2]`、[1] 点开经值域 varobj 出 first/second。首跑暴露三处假脚本缺陷（响应行尾引号缺失、pair 模式引号交替错配、无 `_M_header` 分支致急展开递归歧途）逐一修正后通过。
  - 已知名令冗余：CHILDREN 形态（pair）BFS 列根后 `expand_render` 会再列一次同 dv，一次额外往返，语义无害。
  - 验证：stl_render_test／debug_ui_test 单跑通过；全量回归 `.temp/run_tests2.sh` **26 PASS / 0 FAIL**（macOS，假 gdb 驱动）。真 gdb 与 Win7 行为未测，随 VM 批次。
  - 提交与推送：按 `feat(stl_render)`／`feat(debug_ui)`／`fix(process)`／`docs(tasks)` 四组提交（`3eed8f0`、`aa323f9`、`5a1bddb`、`dd122b7`），2026-12-29 三端 `main` 均快进 `4de5508..dd122b7` 成功（origin／gitee／gitcode）。

- UI 批已落地（第三批）：变量视图/调用栈/断点标记经 debug_ui 消费 fc_debug_state 与 stl_render；界面渲染效果与真 gdb 联调待 VM 批次。
- map/set 已走红黑树中序展开（第四批 P-b 首段，用户点开触发）；unordered 家族回落原始成员视图；伪数组元素名若为 gdb 方括号形态（`va1.[0]`）已兼容，其他方言形态未测。
- stl_render P-b 余量：unordered 家族桶链、deque 分段映射未做（现按回落处理）。
- 调试要求 `-g` 构建联动（§10.4 构建配置概念）未在本批。
- 本批各新模块未跑 `make CROSS=win` 交叉编译验证（纯 C99 无平台代码，风险低），随下一批补核。
- Win7 上真 gdb 会话行为属 VM 批次；macOS 无 gdb，会话测试仅假脚本驱动，真实行为不外推。

## 第五批（P-b 余段：unordered 桶链＋deque 分段映射，2026-12-30）

**目标**：P-b 收尾——unordered 家族（unordered_map/multimap/unordered_set/multiset）按哈希单链中序展开，deque 按分段映射展开，两者失配路径全部回落原始成员视图；承接 0005 §十一渲染层与第四批走链框架。

**实施摘要**：

- `src/stl_render.h/.c`：
  - 新增 kind `FC_STL_UMAP/USET/DEQUE` 与展开模式 `FC_STL_HB_WALK/DEQ_WALK`；哈希族按"实参表有无键值对"拆 UMAP/USET（set 型第二实参是 hash，绝不进 pair）。`fc_stl_render` 新增 `ptr_size` 参数（deque 的 slot 距离换算需要，两遍 `sizeof(void *)` 求得）。
  - UMAP/USET 布局：规模取 `_M_h._M_element_count`（必需），`_M_bucket_count` 可选入摘要（"size=N buckets=M"），空表 count=0 RAW；超 `FC_STL_WALK_MAX_NODES`（64，原 `FC_STL_RB_MAX_NODES` 更名通用化）截断；模板实参不全仅出摘要。
  - DEQUE 布局：start/finish 两迭代器七叶子行经新增 `row_find2` 按 "._M_start._M_cur" 双段后缀区分（单段 `row_find` 分不开同名叶子）；跨块规模＝`(e-off0)+(dslot-1)*e+offF`，同块＝`offF-off0`，任何倒挂/失配 ok=0 回落；`deq_sf/deq_sn/deq_e/deq_off0` 四走块参数随视图带出。
  - 表达式族：`fc_stl_hb_first_expr`（`dv._M_h._M_before_begin._M_nxt`——中途核对 GCC 14.2 bits/hashtable.h 修正：`_M_before_begin` 是 `_Hashtable` 直属成员，初版误写双层路径）、`hb_next_expr`（`_Hash_node_base->_M_nxt`）、`hb_value_expr`（`_M_storage` 取值，无 `>>` 合并问题不需补格）、`deq_slot_expr`（`*((char**)slot0+k)` 解引用取块基址）、`deq_value_expr`。
- `src/debug_ui.c`：
  - 新增 XS_HB_STAGED/INIT_W/WALK/WAIT 与 XS_DEQ_STAGED/WALK/WAIT 八阶段；`rb` 位更名 `walk` 三链共用收尾与时限放宽；`needed_leaves` 增哈希族（`_M_element_count`×1）与 deque（`_M_cur`×2、`_M_node`×2）。
  - 哈希链走法：eval 首节点（幽灵节点 `_M_nxt`）→ 一拍一命令挂 `[i]`＋发后继 `_M_nxt` 求值；断链 0/预算（count*2+12）/池满即 `walk_finish` 保摘要。
  - deque 走法：块内元素地址直接算（k==0 用 `deq_sf` 零命令），跨块发一次 slot 求值取块基址并缓存最近块（`dq_kcur/dq_base`）；预算 count+8。
  - 两遍 sizeof：先 `sizeof(T)` 后（仅 deque）`sizeof(void *)`，求值失败置 0 走渲染层回落。
  - 标量值回填：`XS_WAIT_CREATE` 对 kind=NONE 且 var-create 回执为非 "{...}" 值的节点直接回填真实值收尾（走链挂出的 `*(T*)0xADDR` 标量元素点开即出值，无须子级往返）。
- `tests/stl_render_test.c`：哈希族识别（含 set 第二实参是 hash 断言）、摘要/截断/回落、deque 七叶子规模折算（跨 3 块 size=9、同块 size=2、空表、78-slot 截断、宽缺失回落）与五表达式族精确串断言；全部调用点补 `ptr_size` 实参（含 `tests/debugger_test.c` 的 vector 用例——首轮全量回归暴露漏改，补 0 后通过）。
- `tests/debug_ui_test.c`：假 gdb 增 `um`/`dq` 局部与哈希表 `_M_h` 成员行（element_count=5、bucket_count=13）、deque 迭代器/`_M_map` 槽位回表（块 0x8000/0x9000/0xA000）、哈希链 0x5000→0x5400 与 `sizeof(void *)`=8 分支；新断言：STAGED 摘要不预挂、点开挂 [0]..[4]/[0]..[8]、um [2] 经值域出 pair first/second、dq [5] 点开回填标量值 21。

**中途修正**：deque 同块用例初稿期望值与折算公式不符（offF-off0 误标 size=2，实为收尾 cur 0x8008 时 size=1），改用例地址为 0x800C 对齐公式；假脚本 `<` 为 shell 重定向记号，case 模式须引号包裹（`*pair'<'const*`）；pair 取值 varobj 的 case 模式（`*(std::pair...`）与哈希值域表达式同形，假脚本 var-list-children 分支按 kind 分表已区分。

**验证结果**：

- `stl_render_test`／`debug_ui_test`／`debugger_test` 单跑通过（macOS，真 worker 线程＋假 gdb）。全量回归 `.temp/run_tests2.sh` **31 PASS / 0 FAIL**（基线 26，本轮全过；首轮 `debugger_test` 因漏补 `ptr_size` 实参 BUILD-FAIL，修正后复跑全绿）。
- `make CROSS=win` 补核（上批挂账）：首轮暴露 `src/toolkit.c` Win32 分支调用 `fc_wide` 漏含 `process.h`（macOS 侧该分支不编译故漏网，kit 批遗留），补包含后 x64 全量对象＋链接通过，产物 `build/win/fangcun.exe`；余警告均为 cui.c 三方库既有项。
- 真 gdb 与 Win7 行为未测（macOS 无 gdb），随 VM 批次；unordered 布局依 GCC 14.2 头文件独立推导（载荷包内 bits/hashtable.h 核对 `_M_before_begin` 直属成员），未复制 GPLv3 printer 代码。
- 提交：按 `fix(toolkit)`／`feat(stl_render)`／`feat(debug_ui)`／`docs(tasks)` 四组本地提交（`e86a976`、`501402e`、`fdf4bb5`、`64c264a`），未推送（待用户明确要求再推三远端）。

## 遗留问题与下一步（当前）

- `-g` 构建联动：仍未做（原 §10.4），排入下一任务（0111，与本仓库 0005 §10.4 对齐）。
- `make CROSS=win`：本批已补核通过（并修复 `toolkit.c` 漏含 `process.h` 的 Windows 分支编译错误），P-b 余量段挂账清零。
- Win7 真 gdb 会话/联调：随 VM 批次。
