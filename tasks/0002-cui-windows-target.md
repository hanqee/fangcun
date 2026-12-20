# 任务：确定 C＋CUI 技术方向与 Windows 兼容目标

状态：已完成

## 目标、范围与验收条件

- 目标：记录 Fangcun 使用 C 语言与 CUI 构建桌面界面的技术方向，并将 Windows 7、Windows 10、Windows 11 明确为目标系统。
- 范围：只更新约束与决策记录；不引入外部源码、不搭建项目、不声称已完成 Windows 兼容验证。
- 验收条件：`AGENTS.md` 与设计决策说明一致；写明上游 CUI 来源、许可线索、尚待验证的功能与各系统的验收门槛；本记录含产物清单和实际验证证据。

## 实施记录

- 核对现状：已读取仓库的 `AGENTS.md`、`tasks/README.md` 并确认编号 `0002` 未占用。
- 核对上游：阅读用户指定的 CUI 仓库 README、入门文档、组件文档与 LICENSE。README 自述 C99、即时模式 UI、Windows 7+；许可文本为 MIT。上述为上游声明，不等于 Fangcun 兼容性已实测。
- 记录决策：更新 `AGENTS.md` 并新增 `docs/decisions/0001-c-cui-windows.md`，将技术方向与未执行的兼容性验收分开。
- 文档核对：回读三份文件并查看仓库变更清单；本轮未引入 CUI 源码或运行 Windows 平台测试。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0002-cui-windows-target.md` | 本次任务记录 | 已验证 |
| `AGENTS.md` | 长期技术约束与系统目标 | 已验证 |
| `docs/decisions/0001-c-cui-windows.md` | 技术方向、依据、风险和验证门槛 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 文档一致且范围明确 | macOS 会话中回读 `AGENTS.md`、本记录及决策文档 | 通过 | `AGENTS.md` 写明 C＋CUI 与 Windows 7/10/11 为目标；决策文档区分上游声明与 Fangcun 实测，并列出验证门槛；本记录列出产物与未执行项 |
| Windows 7/10/11 实机功能验证 | 对目标系统构建与运行 | 未执行 | 本任务仅记录目标，实施任务另行安排 |

## 遗留问题与下一步

- 待选择 CUI 具体版本或提交并在 Windows 7、10、11 上分别验证；编辑器输入法、中文字体、键盘操作、辅助技术支持、构建工具链最低版本均需评估。

## 外部参考（如适用）

- 仅作研究：<https://github.com/yappologistic/CUI>，查看 `master` 上的 README、`docs/getting-started.md`、`docs/components-more.md` 与 LICENSE；此次未将外部代码或资源引入仓库。研究时未锁定提交，后续正式引入依赖前必须锁定并核对对应版本的许可证及第三方资源。
