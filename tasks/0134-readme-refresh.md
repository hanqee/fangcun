# 任务：README 与仓库现状重新对齐

状态：已完成

## 目标、范围与验收条件

- 目标：按仓库实际状态重梳 README.md，纠正滞后描述并补记近期落地能力，使文档与代码、任务台账一致。
- 范围：仅改 README.md 与本任务记录；不改代码、配置或模板。
- 验收条件：
  1. README 中可核对的客观数字与实际一致（测试数、决策文档编号范围、目录结构条目、版本号）。
  2. 已落地功能（macOS 系统菜单栏、Windows 自绘标题条、集成终端 v1）在 README 中有准确表述，未落地的仍如实标注"未测试"。
  3. `git diff` 仅涉及 README.md 与本记录，无其他文件。

## 实施记录

- 2027-01-03：逐项核对仓库实际（VERSION、tests/ 计数、docs/decisions/ 清单、src/ 与 third_party/ 目录、tasks/ 台账状态行）后修订 README：
  - 测试数 54 → 56（`ls tests/*_test.c` 实测）；
  - 决策文档范围 0001–0007 → 0001–0010；
  - 目录结构补 src/terminal.c（集成终端）、src/fc_chrome*（跨平台标题栏），third_party 补 libvterm（许可段同步补，THIRD-PARTY-NOTICES 已含该条目）；
  - 功能列表补「跨平台自绘标题栏」与「集成终端 v1」两节（依据 0123、0129、0130、0133 任务记录）；
  - 集成终端功能描述按源码核实：多终端标签（main.c `session.tabs`）、清屏（`fc_term_clear`）、输出历史环形缓冲（`hist_*`）；未证实的「面板状态随工作区记录」表述已删除；
  - 「尚未实现」中移除已实现的 macOS 全局菜单表述，改为如实标注遗留实测项；标题栏相关表述改为自绘标题条口径。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `README.md` | 项目主说明，与现状对齐 | 已验证 |
| `tasks/0134-readme-refresh.md` | 本任务记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 客观数字一致 | `cat VERSION`、`ls tests/*_test.c \| wc -l`、`ls docs/decisions/`、`ls src/`、`ls third_party/` | 通过 | v0.1.1-alpha；56 个测试；决策 0001–0010 |
| 已落地功能表述 | 对照 tasks/0123、0129、0130、0133 状态行 | 通过 | 四任务均已完成（Linux 标题栏阶段 3 暂缓如实标注） |
| 改动范围 | `git status`／`git diff --stat` | 通过 | 仅 README.md 与本记录 |

## 推送结果

- 2027-01-03：本地提交 `a8a3aac` 快进推送三远端 main（`2e8bcd0..a8a3aac`），`git ls-remote` 核对三端指针与本地一致；gitcode 钩子检查 PASSED。

## 遗留问题与下一步

- 无。

## 外部参考（如适用）

- 无。
