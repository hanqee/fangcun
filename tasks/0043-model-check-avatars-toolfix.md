# 任务：模型可用性校验、聊天气泡头像、工具调用流合并修复

状态：完成（macOS 验证通过；GUI 端到端待用户实测）

## 目标、范围与验收条件

- 目标：用户实测反馈三点：① 添加模型时应先校验模型可用（Qoder CN / Trae CN 的做法），可用才能保存并被使用；② 对话记录应像聊天一样给用户和模型加头像（参考 Qoder IDE / Trae CN）；③ Agent 模式让模型创建 hello.c 失败，截图显示工具卡片后报 `HTTP 400: {"code":20015,"message":"Field required"}` 且叠加 "stream ended without a completion marker"。
- 范围与根因：
  - **③ 根因（本地 mock 服务捕获请求体证实）**：OpenAI 流式 tool_calls 分片按 `index` 归属，`id`/`name` 只在首片出现；原合并逻辑只按 `id` 匹配，第二片（无 id）被误建为新累加器，导致提议的 `tool_calls` 名为空、id 为空，回填历史的 assistant 消息与 tool 结果同样残缺，后续请求被 SiliconFlow 以 400 拒绝。改为按 `index` 合并（缺省回退数组下标），`finish_reason=tool_calls` 时优先选有名字的槽位。
  - **③ 附带缺陷**：macOS 分支非 200 时 `agent_http_stream` 仍返回 true，worker 在 "HTTP 400: …" 之后又叠报 "stream ended without a completion marker"。delegate 新增 `failed` 标志，HTTP 失败即返回 false，只报一条错误。
  - **① 校验**：新增 `fc_agent_validate(provider, base_url, api_key, model, err, cap)`——同步发一条 `max_tokens=1` 的非流式 "ping" 请求（Anthropic 走 x-api-key + anthropic-version 头），200 即可用；macOS 用 NSURLSession + 信号量（20/25 秒超时），Windows 用 WinHttpSetTimeouts。选项-模型表单点"保存模型"时先跑校验，失败在表单下方以 danger 色显示"模型校验失败：<原因>"，通过才写入列表。校验为同步调用，会短暂阻塞 UI（数秒内返回）。
  - **② 头像**：`chat_avatar()` 圆形描边小图标（26px，radius 13）；用户气泡右侧 `CUI_ICON_USER`，模型回复左侧 `CUI_ICON_SPARKLES`。
- 不包含：校验的异步化与"校验中"动画；模型列表页独立的"测试"按钮；工具卡片头像。
- 验收条件：
  - mock 捕获证实后续请求 assistant.tool_calls 的 id/name 完整、tool 消息 tool_call_id 匹配。
  - 单测覆盖按 index 分片合并（id/name 仅首片出现）。
  - fc_agent_validate 对 200 端点返回 1、对不可达端口与空 URL 返回 0 且给出原因。
  - macOS 与 Windows 交叉构建通过；全部既有测试不回归。

## 实施记录

- 2026-12-22：任务建立并当日完成。`.temp/mock_sf.py` + `.temp/cap_test.c` 复现并确认根因（修复前捕获到空工具名的 TOOL 事件），修复后捕获的请求体角色序列 system→user→assistant(tool_calls call_1:ide_apply_patch)→tool(call_1) 正确。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/agent.c` | index 分片合并、macOS failed 标志、fc_agent_validate（双平台） | 已完成 |
| `src/agent.h` | fc_agent_validate 声明 | 已完成 |
| `src/ui_settings.h/.c` | 新文案键 UI_MODEL_VALIDATE_FAIL（zh/en） | 已完成 |
| `src/main.c` | 保存模型前校验与错误展示、chat_avatar 头像、表单错误清理 | 已完成 |
| `tests/agent_test.c` | index 分片合并回归断言 | 已完成，通过 |
| `tasks/0043-model-check-avatars-toolfix.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 工具分片合并 | `agent_test` 新块（id/name 仅首片） | 通过 | TOOL 事件名 ide_read_file、args 合并完整；历史含 assistant 轮 |
| 端到端工具回路 | mock SSE 服务 + `.temp/cap_test` 实跑（含真实 HTTP） | 通过 | 修复前 TOOL 名为空；修复后捕获请求体 id/name/tool_call_id 全部正确，history 角色序列 system→user→assistant→tool→assistant |
| 模型校验 | `.temp/val_test` 对 mock（200）、死端口、空 URL | 通过 | live=1；dead=0 "Could not connect to the server."；empty=0 "invalid base URL" |
| macOS 构建 | `make` | 通过 | 链接成功 |
| Windows 交叉构建 | `make CROSS=win` | 通过 | build/win/fangcun.exe 2935296 字节，0 错误 |
| 既有测试不回归 | 15 个 headless 测试统一脚本 | 通过 | pass=15 fail=0 |
| 头像与校验错误的前端呈现 | 需 GUI 交互 | 未测试 | 布局为 cui_row/cui_text_ex 标准用法；请用户实测确认 |
| SiliconFlow 真实 Agent 建文件 | 需真实 key 与 GUI | 未测试 | 400 根因已由 mock 复现并修复，请用户复测 |

## 遗留问题与下一步

- 校验同步阻塞 UI（最长约 25 秒超时）；后续可改为后台线程 + "校验中" 状态。
- 编辑已有模型时若只改名/上下文也会重新校验（需再次联网）；可接受。
- 并行多工具调用仍只提议其中一个（FC_AGENT_TOOL_MAX 内合并存储，逐个提议待后续）。
- Anthropic 分支的 content_block 归属仍按到达顺序，未按 index 对齐（当前单工具流不受影响）。

## 外部参考（如适用）

- Qoder CN / Trae CN 的"添加模型先校验可用性"与聊天气泡头像：仅产品行为参考，未引入外部代码或素材。状态：仅作研究。

## 提交

- 2026-12-22：与 0040~0042 因同文件改动交织，合并为四组提交：`7bb76d1` Agent 核心、`0d1dd0d` 设置层、`b591a0b` 面板 UI、`8cb1155` 任务记录（含本节）。未推送远端。
