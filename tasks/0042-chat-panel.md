# 任务：Agent 面板对话化改造（气泡布局、Markdown、Chat/Agent 模式）

状态：完成（macOS 验证通过；GUI 端到端待用户实测）

## 目标、范围与验收条件

- 目标：用户实测反馈三点：① 用户消息与模型回复应像聊天一样左右分开显示；② 至少提供 Chat 模式（仅对话）与 Agent 模式（可改代码、执行操作）；③ 两种模式都要流式输出并解析模型返回的 Markdown。另用户截图反馈长回复把输入卡片挤出面板，需修复。视觉参考 VSCode / Trae CN，交互逻辑参考 OpenIDEA（Composer 模式切换 + markdown 回复渲染）。
- 范围：
  - `agent.c/h`：
    - 新增 `fc_agent_set_mode(s, tools_enabled)`：Chat 模式请求体不带 `tools` 数组；模型仍返回 tool 调用时不弹提议、不推 TOOL 事件（防御）。
    - 修复会话历史缺陷：此前 assistant 回复从不写回 `messages`（模型看不到自己的历史发言）。现在流结束时把本轮 assistant 消息（纯文本，或含 tool_calls 的调用请求）追加进历史，多轮上下文成立。
  - `main.c`：
    - 消息区包进 `cui_scroll`（高度 CUI_FILL），输入卡片固定在底部——修复长回复挤出输入框的布局 bug；新事件到来自动滚到底。
    - 气泡布局：用户消息右对齐圆角边框气泡（纯文本）；模型回复左对齐，用 CUI 自带 `cui_markdown`（`.compact` + `.fit_content`，最后一块在忙时置 `.streaming` 防闪烁）渲染标题/加粗/列表/代码块/表格/链接；工具提议与错误条左对齐卡片。
    - 输入卡片底行新增模式下拉（Chat / Agent），会话级状态、默认 Chat；切换调用 `fc_agent_set_mode`，不重建会话、保留上下文。
  - 测试：`agent_test` 覆盖 Chat 模式不产 TOOL 事件、assistant 文本/工具调用写回历史、trim 在新历史形态下仍不产生孤儿 tool 结果。
- 不包含：Tab/Shift+Tab 快捷键切模式（后续加）；代码块语法高亮主题定制；消息复制按钮（CUI markdown 代码块自带复制）；跨模式上下文裁剪策略差异。
- 验收条件：
  - Chat 模式请求体无 tools；Agent 模式行为不回归。
  - assistant 消息进入历史后多轮请求体角色序列正确（user→assistant→user…）。
  - 长回复时输入卡片始终可见（滚动区约束）。
  - macOS 与 Windows 交叉构建通过；全部既有测试不回归。

## 实施记录

- 2026-12-22：任务建立。
- 2026-12-22：当日完成。`fc_agent_set_mode` 与 Chat 模式丢弃 tool 提议落地；发现并修复既有缺陷——assistant 回复从不写回会话历史（多轮上下文里模型看不到自己的发言），现由 `agent_finalize_stream` 在 `[DONE]`/`message_stop` 时把纯文本或含 tool_calls 的 assistant 消息追加进 `messages`，OpenAI 与 Anthropic 两种线格式分别构造。面板：消息区包进 `cui_scroll`（修复长回复挤出输入卡片），用户消息右对齐边框气泡、模型回复 `cui_markdown(.compact,.fit_content,.streaming)`、工具卡片与提示条靠左，新事件自动滚底；输入卡片底行新增 Chat/Agent 下拉（会话级，默认 Chat，切换不重建会话）。`agent_block.text` 2048→4096 缓解长回复截断。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/agent.h/.c` | fc_agent_set_mode、assistant 历史回填、Chat 模式防御、历史测试钩子 | 已完成 |
| `src/main.c` | 滚动消息区、气泡布局、markdown 渲染、模式下拉 | 已完成 |
| `tests/agent_test.c` | Chat 模式丢工具、assistant 历史回填（双 provider）、Agent 模式 tool_calls 入历史 | 已完成，通过 |
| `tasks/0042-chat-panel.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| Chat 模式不产 TOOL 事件、历史仅 system | `agent_test` | 通过 | feed tool_calls+finish+[DONE] 后 TOOL 计数 0、history_count==1 |
| assistant 文本回填历史 | `agent_test`（openai 与 anthropic 各一路） | 通过 | 角色序列 system→assistant / assistant，计数正确 |
| Agent 模式 tool_calls 入历史 | `agent_test` | 通过 | TOOL 事件 1 条 + assistant 消息追加，不回归 |
| 既有测试不回归 | 15 个 headless 测试统一脚本 | 通过 | pass=15 fail=0 |
| macOS 构建 | `make` | 通过 | 链接成功 |
| Windows 交叉构建 | `make CROSS=win` | 通过 | build/win/fangcun.exe 2932224 字节 |
| 气泡布局 / markdown 渲染 / 滚动贴底 / 输入卡片不再被挤出 | 需 GUI 交互 | 未测试 | 布局为 cui_scroll + cui_markdown 标准用法；请用户实测确认 |
| 多轮上下文真实生效（模型引用自己上一轮回复） | 需真实 key 与 GUI | 未测试 | 历史回填已由单测证明进入 messages；实际网关效果请复测 |

## 遗留问题与下一步

- 会话历史中的 assistant 文本上限 `reply_acc` 8192 字节，UI 块上限 4096 字节，超长回复会被截断显示与存储（后续可分块）。
- 模式切换快捷键（Tab/Shift+Tab 循环，OpenIDEA 交互）未做，先保留下拉。
- Chat 模式下模型若坚持调用工具会被静默丢弃，模型可能困惑；后续可在 Chat 模式系统提示词中声明"无工具可用"。

## 外部参考（如适用）

- references/openidea（https://github.com/l0ng-ai/openidea）：研究问题"AI 对话面板的输入卡片模式切换与回复渲染交互"；观察：Composer 输入卡片内含模式循环（Tab/Shift+Tab）与模型选择，AgentReply 以 Markdown 渲染。仅研究交互模式，未复制任何代码/素材。状态：仅作研究。

## 提交

- 2026-12-22：与 0040/0041/0043 因同文件改动交织，合并为四组提交：`7bb76d1` Agent 核心、`0d1dd0d` 设置层、`b591a0b` 面板 UI、`8cb1155` 任务记录（含本节）。未推送远端。
