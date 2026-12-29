# 任务：0004 主模块重构 P1→P2→P3

状态：进行中（P1 实施中）

依据：docs/decisions/0004-main-c-refactor-plan.md

## 目标、范围与验收条件

- 目标：将 src/main.c 的 app_state（~150 字段平铺）拆分为子结构，对话框布尔位收敛为注册式栈，draw_frame 按面板分层并统一菜单/快捷键动作路径。
- 范围：三阶段，每阶段行为零变化，可独立提交独立回退：
  - P1：app_state 按面板拆子结构（纯数据搬家）
  - P2：对话框布尔位收敛为注册式对话框栈
  - P3：draw_frame 按面板拆分 + 菜单/快捷键单路径
- 不含：不改事件驱动架构；不抽通用框架；不碰 agent.c/single_file.c/git.c 等模块内部；不重命名用户可见文案；不趁重构顺手修功能缺陷。
- 验收条件：每阶段全量测试绿 + 手工黄金路径对照无视觉差异；draw_frame 签名与全局 state 符号保持公开，14 个测试文件零 include 结构改动。

## 实施记录

### P1：app_state 拆分

- 2026-12-29 创建字段映射表：session/ui/prefs/git/agent/ws/dlg 七组，~150 字段按决策 0004 §P1 归属表归组。
- 2026-12-29 编写 Python 脚本机械替换：main.c 内 `a->field` → `a->sub.field`，tests/ 内 `state.field` → `state.sub.field`。
- 2026-12-29 子结构定义：session（会话生命周期）、ui（面板与视图）、prefs（设置）、git（git_state）、agent（Agent 聊天+会话持久化+图片查看）、ws（工作区树表）、dlg（对话框布尔位+缓冲）。
- 2026-12-29 `agent` 指针字段重命名为 `agent.session`（避免 agent.agent 歧义）。
- 2026-12-29 ws_capture（main.c:391-421）改为从各子结构抄字段，语义不变。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | app_state 拆分为七子结构 | P1 实施中 |
| tests/*.c | 14 个测试文件字段路径更新 | P1 实施中 |
| tasks/0097-main-refactor-p1p2p3.md | 本记录 | — |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| P1 编译通过 | make | 待验证 | — |
| P1 全量测试绿 | zsh .temp/run_tests2.sh | 待验证 | — |
| P1 手工黄金路径 | macOS 实机 | 待验证 | — |

## 遗留问题与下一步

- P1 完成后进 P2（对话框栈），P2 完成后进 P3（绘制分层）。
- 每阶段独立提交，门禁失败即 revert 该阶段。

## 参考与追溯

- 决策 0004：docs/decisions/0004-main-c-refactor-plan.md
- 现状证据：src/main.c app_state（73-204 行）、draw_frame（3746-5057）
