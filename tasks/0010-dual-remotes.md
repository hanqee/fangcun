# 任务：配置 GitHub 与 Gitee 双远程

状态：已完成

## 目标、范围与验收条件

- 目标：保留 GitHub `origin`，新增用户指定的 Gitee SSH 远程，并约定未来获准推送时分别推送两个平台。
- 范围：修改本地 Git remote 配置和 `AGENTS.md`，记录任务；本轮不向任何远端推送，也不改变已存在的其他未跟踪文件。
- 验收条件：`git remote -v` 显示 `origin` 和 `gitee` 的目标 URL；规则说明分支一致性与部分推送失败的处理；文档与任务记录回读通过。

## 实施记录

- 初始核对：`origin` 的 fetch/push 均为 `git@github.com:hanqee/fangcun.git`，当前仅有该远程，`main` 跟踪 `origin/main`；编号 `0010` 未占用。`docs/`、`research/` 和若干较早任务记录未跟踪，本轮不代为提交。
- 添加 `gitee` 指向 `git@gitee.com:azureroots/fangcun.git`，`git remote -v` 确认两个远程的 fetch/push 地址；回读 `AGENTS.md` 的双远程条目。
- `43bc175` 仅提交 `AGENTS.md` 的双远程约定，任务记录另作一组；未向任何远程推送。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `.git/config`（本机） | Gitee remote 配置 | 已配置、已核对（不入库） |
| `AGENTS.md` | 双远程推送规则 | 已回读、单独提交 `43bc175` |
| `tasks/0010-dual-remotes.md` | 任务记录 | 已回读、作为第二组提交 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 本地远程配置 | `git remote -v` | 通过 | `origin` 为 `git@github.com:hanqee/fangcun.git`；`gitee` 为 `git@gitee.com:azureroots/fangcun.git`，均显示 fetch/push |
| 双推送规则及范围 | 回读文档、核对提交清单 | 通过 | `AGENTS.md` 第六节写明仅在明确要求时双推送、分支核对与部分失败处理；`43bc175` 仅含 `AGENTS.md` |
| 远端实际推送 | 不执行 | 未执行 | 本轮用户要求配置未来推送方式，未要求立即推送 |

## 遗留问题与下一步

- Gitee SSH 权限和远端分支历史未核验；首次推送前先检查并遵守非快进等冲突，不强推。

## 外部参考（如适用）

- 无；远程地址由用户直接提供。
