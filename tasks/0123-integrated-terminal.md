# 任务：0123 内嵌终端 v1——libvterm 仿真核心＋底部面板终端页

状态：实施完成（macOS 验证通过；Windows 运行时未测）

依据：本会话 2027-01-01 方案讨论（用户拍板：内嵌终端为主、Win7 也要能用）；决策文档 docs/decisions/0008-integrated-terminal.md（随本任务落档）；AGENTS.md 第四节外部源码约束。

## 目标、范围与验收条件

- 目标：在底部工具窗口新增「终端」标签，提供可用的内嵌命令行终端（敲命令、跑脚本、看流式输出），支持用户配置的 shell。
- 范围：
  - vendor `third_party/libvterm`（v0.3.3，MIT，纯 C99）作 VT 解析层；
  - 新模块 `src/terminal.c/h`：统一网格会话接口——POSIX 走 BSD `openpty`＋子 shell（macOS 无 posix_openpty；spawn 时显式设回 cooked termios）；Windows 走 `fc_proc_spawn` 管道＋同一 libvterm 解析（隐藏控制台抓取列为 v2 升级路线，见决策文档）；
  - 输入为行模式（复用 0081 已验证的「输入行＋worker 队列」模式，天然带 IME/CJK），控制键仅补 Ctrl+C；
  - main.c 接线：bottom_tab 第 5 页、worker 泵、i18n 中英键、执行菜单开关；
  - `tests/terminal_test.c`：POSIX 真 pty＋/bin/sh 无头断言。
- 不含：全屏 TUI 程序承诺、ConPTY/隐藏控制台（v2）、多终端实例（v2）、历史搜索。
- 验收条件：
  - macOS：打开终端页→`echo`/`ls` 命令执行、输出含颜色序列正确入网格、Ctrl+C 可中断；
  - 全量回归绿；`make CROSS=win` 交叉编译通过（运行时行为属 VM 批次，不宣称）；
  - libvterm 许可记录进 THIRD-PARTY-NOTICES，版本锁定可追溯。

## 实施记录

- 2027-01-01：会话内完成方案研究与体积评估（libvterm 核心 208 KB/6482 行；exe 约 +0.2~0.4 MB）。开工。
- 2027-01-01：vendor libvterm v0.3.3（tarball sha256 校验，`.inc` 表预生成入库，UPSTREAM.md 记账）；`src/terminal.c/h` 落地（双后端、worker 环队列、200 行彩色历史环、CUI 绘制路径）。
- 2027-01-01：main.c 接线：bottom_tab 页序调整为 构建/运行/调试/终端/提交记录（提交记录索引 3→4，布局持久化按旧值迁移）；Alt+T（`FC_ACTION_TERM`）；工作区切换/关闭/退出路径统一 `fc_term_stop()`。
- 2027-01-01：修复两处关键缺陷：
  - macOS `openpty` 从端为近原始态（`-icanon -echo -icrnl`），命令行无回显且不换行——spawn 时显式设回 cooked termios；
  - 环队列 head 语义在 append（写指针）与 peek/consume（读指针）间混用，导致写入子进程的是全零字节——统一为写指针语义（peek 从 `head-len` 读，consume 仅收缩长度）。
- 2027-01-01：i18n 十键（中英）入表；Makefile 接入 LV 源集与 terminal.o 规则；`.temp/run_tests2.sh` 增独立终端链接块，并给内联 main.c 的用例分组补链 `terminal.o`＋libvterm 对象。
- 2027-01-01：`tests/panel_close_id_test.c` 两处 `bottom_tab` 期望值随页序迁移 3→4；全量回归收口 pass=39 fail=0。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/libvterm/` | vendored VT 解析库 v0.3.3（含 UPSTREAM.md） | 已完成 |
| `src/terminal.h` / `src/terminal.c` | 终端会话层（网格、泵、双平台后端） | 已完成 |
| `src/main.c` | 底部面板终端页接线（含提交记录页索引迁移） | 已完成 |
| `src/shortcuts.h/.c` | `FC_ACTION_TERM` 与 Alt+T 绑定 | 已完成 |
| `src/i18n_keys.inl` / `i18n_zh.c` / `i18n_en.c` | 终端页十键文案 | 已完成 |
| `tests/terminal_test.c` | 无头会话测试 | 已完成 |
| `Makefile` / `.temp/run_tests2.sh` | 构建与测试接入 | 已完成 |
| `docs/decisions/0008-integrated-terminal.md` | 终端架构决策 | 已撰写 |
| `assets/licenses/THIRD-PARTY-NOTICES.md` | libvterm 许可条目（§一.4） | 已补 |
| `README.md` | 当前状态与已知限制两处更新 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| terminal.c 本机编译零警告 | macOS clang -std=c99 -Wall -Wextra | 通过 | make build/terminal.o |
| 无头会话测试 | macOS 真 PTY＋/bin/sh，`tests/terminal_test.c`（启动互斥/回显执行/ANSI 颜色入网格/清屏/Ctrl+C 存活/exit 重启/stop 收尾） | 通过 | `terminal_test OK` exit=0 |
| 全量回归 | macOS `.temp/run_tests2.sh`（2027-01-01 收口轮） | 通过 **pass=39 fail=0** | 套件末行；首轮曾 fail=19（链接清单缺终端对象）→ 修 `.temp/run_tests2.sh` 补链；次轮 fail=1 为 `panel_close_id_test` 按旧页序写死 `bottom_tab=3`，随页序迁移改 4 后绿 |
| Windows 交叉编译＋链接 | `make CROSS=win`（llvm-mingw x86_64） | 通过（terminal.o 与 LV 零警告，fangcun.exe 链接成功） | build/win/fangcun.exe |
| Windows 运行时（管道回显/cmd 颜色/chcp） | 无实机环境 | **未测试** | 挂 VM 批次，README 已知限制如实标注 |

## 遗留问题与下一步

- Windows 运行时行为（管道/cmd 回显/编码）全部属 VM 批次，本机只保交叉编译。
- 提交记录页索引 3→4 的迁移依赖 `show_bottom`/恢复逻辑按新序换算，实机回归时抽查旧布局文件打开后页签不串位。
- v2：Windows 隐藏控制台抓取（全屏 TUI 支持）、原始按键捕获（替代行模式）、多终端实例、历史搜索。

## 外部参考（如适用）

- libvterm（neovim/libvterm，v0.3.3，MIT）：拟 vendoring 复用；winpty（rprichard/winpty，MIT）：仅作路线参考不搬运；st/wayst/xterm/VTE：仅作行为参考。详见决策文档与本记录引用。

## 提交与推送记账（2027-01-01）

- 提交三笔：`f8347d1` feat(terminal)（vendor libvterm＋terminal.c/h＋Makefile＋main.c/shortcuts/i18n 接线）、
  `bc18b7e` test(terminal)（terminal_test 新增＋panel_close_id_test 页序断言迁移）、
  `0deb1b8` docs(terminal)（决策 0008＋THIRD-PARTY-NOTICES §一.4＋README＋本记录）。
- 推送区间 `9602590..0deb1b8` 至 origin（GitHub）、gitee、gitcode 三端，均快进成功；
  `git ls-remote refs/heads/main` 逐端核对 tip 一致为 `0deb1b8`。
