# 任务：交互整改第一批——数据安全点修

状态：代码完成，macOS 无头回归全绿；实机点击路径未测（见验证结果）

依据：docs/interaction-review-2026-12.md（第一、六、八章相关条目）

## 目标、范围与验收条件

- 目标：消除五处会丢用户代码或展示错误数据的定点缺陷，不等 0004 结构重构。
- 范围（均为既有结构内的定点修复）：
  - 8.1 `create_from_page` 收敛到 `apply_workspace` 单一入口（持久化旧区、记录最近、刷新 Git 状态、恢复布局）
  - 8.2/8.3 切换工作区前先处理脏标签（保存/丢弃/留确认），清空后再恢复新工作区标签，杜绝跨项目污染 workspace.json
  - 6.1 `ide_apply_patch` 写盘后同步已打开标签（重载或标脏提示）；保存冲突 `FC_CONFLICT` 时给出"重新载入/保留我的版本"选择，并提供"从磁盘重新载入"命令
  - 1.2 欢迎页取消"打开文件夹"复位 `welcome_choice` 回欢迎循环，不再静默退出
  - 1.4 欢迎窗口"新建 MD"与其余快捷按钮语义统一；关闭前检查脏标签并提示
  - 夹带小修：4.5 空提交信息文案、4.6 `-m` 参数拆分为两个 argv
- 不含：欢迎页双轨统一（1.1/1.5）、设置对话框语义重做（3.x）、菜单重排（2.x）——见任务 0083；运行 stdin/流式（5.x）——见任务 0081。
- 验收条件：
  - 新建项目后 Git 面板显示新仓库状态而非旧仓库；含空格与非 ASCII 路径
  - 项目 A 脏标签切到项目 B 后，B 的 workspace.json 不含 A 的路径；切换时脏标签有明确处置交互
  - Agent 打补丁后编辑器内该文件立即可见新内容或收到冲突选择；保存不再静默覆盖
  - 欢迎页取消打开文件夹回到欢迎页；欢迎窗口关窗时脏内容弹出保存提示
  - 全量 `make test` 绿；上述路径在 macOS 实操验证并记录，Windows 未测项如实标注

## 实施记录

- 8.1：`create_from_page` 项目分支不再直改工作区字段，改为解析出项目根后写回
  `wizard_dir/wizard_name/wizard_lang`，统一走 `request_switch_workspace(a, root, post=1)`；
  切换完成后由 `open_created_project` 按语言打开入口文件（库项目含 `examples/usage.*`）。
- 8.2/8.3：新增切换守护层 `request_switch_workspace`（同路径无操作；有脏标签挂起
  `confirm_ws_switch` 弹窗：取消/全部放弃并切换/全部保存并切换），执行体
  `do_switch_workspace` = 关闭全部标签 + `apply_workspace` + 后续动作。`open_folder`/
  `open_workspace` 全部改走该入口。脏标签先落盘或清空，`ws_persist` 不再把旧项目
  路径写进新项目 workspace.json。
- 6.1：`agent_execute_tool` 的 ide_write/ide_apply_patch 成功分支后调用
  `agent_sync_tab`：干净标签 `reload_tab` 立即重载；脏标签保留编辑并提示
  `UI_AGENT_PATCHED_DIRTY` 让用户在保存时裁决。`save_file` 遇 `FC_CONFLICT` 且有路径
  时挂起冲突弹窗（重新载入＝`reload_tab`；保留我的版本＝新接口 `fc_save_over`）。
  文件菜单新增“从磁盘重新载入”（`request_reload`，脏标签先确认）。
- `fc_save` 重构为 `fc_save_impl(doc, path, ignore_conflict)`，POSIX 两处磁盘哈希核对与
  Windows `win_save_source` 的大小/哈希核对均受 `ignore_conflict` 门控；截断写入保持必经。
- 1.2：欢迎页“打开文件夹”卡片与搜索行处理器只在真正选中目录时离开欢迎页；取消后
  工作区为空即留在欢迎循环，删除了原先 `welcome_choice==3 && 无工作区 → return 0` 的
  静默退出。
- 1.4：新增“新建 MD”快捷按钮（`welcome_choice=2`），与 C/C++ 快捷按钮同轨进入主窗口。
- 4.5/4.6：`git_do_commit` 空说明改用 `UI_GIT_MSG_REQUIRED` 文案；`fc_git_commit` 的
  `-m` 与说明拆为两个 argv 元素，不再拼接参数串。
- 过程中修复两处缓冲区自重叠：`reload_tab` 先把 `doc.path` 抄入局部再 `fc_open`
  （否则 `fc_open` 先 `memset` 后 `strcpy` 触发 `__chk_fail_overlap` SIGILL）；
  `fc_save_impl` 落盘后回写路径改用 `memmove`（“保留我的版本”传入的就是 `doc->path`）。
- 新增 13 组 i18n 键（zh/en 平行），完整性由 i18n_test 断言。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | 8.1/8.2/8.3/6.1/1.2/1.4/4.5 修复点与三个新弹窗 | 回归通过 |
| src/single_file.c | fc_save_impl/fc_save_over 与冲突门控 | 回归通过 |
| src/single_file.h | fc_save_over 声明 | 回归通过 |
| src/single_file_win.inc | win_save_source 冲突门控（交叉编译通过） | 待 Windows 实机验证 |
| src/git.c | 4.6 `-m` 拆分 argv | 回归通过 |
| src/i18n_keys.inl / src/i18n_en.c | 13 组新键（zh/en） | i18n_test 通过 |
| tests/switch_guard_test.c | 0080 数据安全点修无头回归 | 通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 切换守护与跨项目污染（8.2/8.3） | macOS 无头 tests/switch_guard_test.c | 通过 | PASS：挂起确认、取消原位、放弃续切、B 的 workspace.json 无 A 路径、同目录重选无操作 |
| 保存冲突裁决与强制覆盖（6.1） | 同上 | 通过 | save_file 置位不落盘、fc_save_over 落盘成功 |
| 脏标签重载确认（6.1） | 同上 | 通过 | request_reload 确认后再 reload_tab 取磁盘内容 |
| Agent 补丁标签同步（6.1） | 同上 | 通过 | 干净标签立即可见补丁、脏标签保留并提示、磁盘仍为补丁结果 |
| 冲突文案与 zh/en 键表（含新 13 键） | tests/i18n_test.c | 通过 | 非空与占位符平行断言 |
| 全量无头回归 | macOS，zsh .temp/run_tests2.sh（17 项）+ i18n/ui_settings 单链 cui.o + agent/log/process_env/workspace_drag 单独配方 | 通过 | run_tests2 pass=15＋补跑 2 项；其余脚本逐项 rc=0 |
| 单文件含空格与非 ASCII 路径 | tests/single_file_test（预建“空 格”目录） | 通过 | rc=0 |
| Windows 交叉编译 | make CROSS=win -j4 | 通过 | 无错误（仅三方既有告警） |
| 三个新弹窗与菜单项实机点击 | macOS 启动实机操作 | 未测试 | 本机当晚出现系统级 exec 卡死（新编译二进制全部 U 态），已恢复并完成无头回归；GUI 手工路径待补 |
| Windows 7/10/11 实机 | 无环境 | 未测试 | 待 0082 工具链验证环境一并覆盖 |

## 遗留问题与下一步

- 1.1/1.5 欢迎页统一的彻底方案留给任务 0083，本任务只止血退出路径。
- 弹窗与菜单项的实机点击验证待补（无头测试已覆盖逻辑分支）。
- `fc_save_over` 的 Windows 分支只做了编译验证，落盘行为待 Windows 实机回归。
- 排查期间发现本机 macOS 会对任何新编译二进制 exec 卡死于内核 U 态，
  `sudo killall syspolicyd amfid` 后恢复；若复发优先怀疑 Gatekeeper 评估链。

## 外部参考（如适用）

- 无。

## 交付与提交

- `0ccf3fd` feat(i18n)：切换守护与冲突裁决十三组中英文案。
- `19f79f7` fix(single_file)：fc_save_impl/fc_save_over 与冲突门控（含 Windows 端，仅交叉编译验证）。
- `eca26bf` fix(git)：提交说明拆为独立 argv 元素。
- `fc2650d` fix(ui)：切换守护、补丁标签同步、欢迎页止血与 reload_tab 自重叠修复。
- `b6ed6f0` test：switch_guard_test 无头回归。
- `a18a689` docs(tasks)：本记录首版。
- 推送 `7fdd092..a18a689`（main，快进）：origin（GitHub）、gitee（Gitee）、gitcode（GitCode）三处均成功，
  gitcode 钩子检查 PASSED；本补记提交随后入档，待下轮推送。
