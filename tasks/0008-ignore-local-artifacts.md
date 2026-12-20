# 任务：排除本地构建与会话产物

状态：已完成

## 目标、范围与验收条件

- 目标：在 `.gitignore` 中排除不应纳入仓库的构建产物和本机会话缓存，保留源代码、文档、任务记录与依赖许可文件的可跟踪性。
- 范围：仅调整 `.gitignore` 并创建本任务记录；不删除文件，不改动其他已有工作区变更。
- 验收条件：`build/`、`.box-agent/`、`.box-agent-scratch/` 被忽略；`src/main.c`、`Makefile`、`docs/`、`research/`、`tasks/`、`third_party/cui/` 的交付文件不被本次规则忽略；检查暂存内容后按配置与任务记录分别本地提交。

## 实施记录

- 起始核对：`build/` 已存在于未提交的 `.gitignore` 差异并实际包含编译对象/程序；`.box-agent/` 原由本地 `.git/info/exclude` 忽略，属于本机元数据；`.box-agent-scratch/` 下有截图临时产物，尚未忽略。其余源码、文档与第三方许可是可追溯项目内容，不按未跟踪状态一概剔除。
- 规则核对：`.gitignore` 增加根目录限定的会话元数据和临时截图目录；`git check-ignore -v` 确认三类产物命中，六类应保留文件未命中。
- 配置提交：`04c5190` 仅包含 `.gitignore`；提交后其余已有文件仍留在工作区。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `.gitignore` | 排除构建目录和本机会话目录 | 已核对并单独提交 `04c5190` |
| `tasks/0008-ignore-local-artifacts.md` | 任务记录 | 已核对，作为第二组提交 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 忽略规则精确匹配 | `git check-ignore -v` 和 `git status --short -uall` | 通过 | `build/main.o` 命中 `/build/`，本机目录命中各自根路径规则；`src/main.c`、`Makefile`、`docs/`、`research/`、`tasks/`、`third_party/cui/LICENSE` 未被忽略 |
| 配置提交只含本轮路径 | `git diff --cached --name-status`、`git show --name-only` | 通过 | `04c5190` 仅包含 `.gitignore`；任务记录单独提交后复核 |

## 遗留问题与下一步

- 其他已有未提交项目文件仍保留工作区，由相应任务审核后提交。

## 外部参考（如适用）

- 无。
