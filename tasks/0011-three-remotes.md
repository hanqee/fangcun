# 任务：增加 GitCode 远程与三平台推送约定

状态：已完成

## 目标、范围与验收条件

- 目标：在已有 GitHub、Gitee 远程的基础上配置 GitCode SSH 地址，更新未来三平台推送规则。
- 范围：本地 remote 配置、`AGENTS.md` 和本任务记录；不推送远端，不改动已有其他未提交文件。
- 验收条件：三个远程的 fetch/push 地址准确；规则覆盖同一提交与分支、分别核验以及部分失败处理；文档回读且仅本轮文件按职责分组提交。

## 实施记录

- 初始核对：`origin` 为 `git@github.com:hanqee/fangcun.git`，`gitee` 为 `git@gitee.com:azureroots/fangcun.git`，尚无 `gitcode`；当前 `main` 跟踪 `origin/main` 且领先两个本地提交。编号 `0011` 未占用；其他未跟踪文档和任务记录保留原状。
- 添加 `gitcode` 指向 `git@gitcode.com:azureroots/fangcun.git`；`git remote -v` 核对三个远程各自的 fetch/push URL。将 `AGENTS.md` 原有双远程条目改为三远程约定并回读。
- `97df904` 仅提交 `AGENTS.md`，本任务记录按职责另组；不推送远端。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `.git/config`（本机） | 新增 GitCode 远程 | 已配置、已核对（不入库） |
| `AGENTS.md` | 三平台推送规则 | 已回读并单独提交 `97df904` |
| `tasks/0011-three-remotes.md` | 本轮任务与证据 | 已回读，作为第二组提交 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 远程配置 | `git remote -v` | 通过 | `origin`、`gitee`、`gitcode` 的 fetch/push 地址均与约定一致 |
| 规则与提交范围 | 回读文件、核对暂存和提交清单 | 通过 | `AGENTS.md` 第六节明确同一分支、分别核验及部分失败处理；`97df904` 仅含该文件，任务记录待单独提交 |
| 远端实际同步 | 不执行 | 未执行 | 本轮只添加地址并约定将来的推送 |

## 遗留问题与下一步

- GitCode SSH 权限与远端分支历史未核验；首次推送前应检查，不覆盖独立历史。

## 外部参考（如适用）

- 无；GitCode 地址由用户直接提供。
