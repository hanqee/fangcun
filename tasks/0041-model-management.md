# 任务：多模型管理与 Agent 面板门控（阶段二增强）

状态：完成（macOS 验证通过；GUI 端到端待用户实测）

## 目标、范围与验收条件

- 目标：用户反馈单配置不合理——大模型属于"模型管理"而非 Agent 配置，需要支持多个模型；未配置模型前 Agent 面板不可输入不可发送；对话窗口布局向通用 Agent 聊天面板（输入卡片 + 底部模型选择 + 发送）靠拢。
- 范围：
  - 设置 v12：`ui_settings` 用 `fc_model models[8] + model_count + default_model` 取代 v10/v11 的单 Agent 四字段；v10/v11 旧配置自动迁移为一个模型条目（provider=NONE 迁移为空列表）。
  - 选项对话框：导航第 4 页由 "Agent" 改为 **"模型"**；列表行（默认标记/编辑/删除）+ 行内添加/编辑表单（显示名、提供方、接口地址、密钥掩码、模型 ID、上下文窗口）。
  - Agent 面板：底部改为带边框圆角输入卡片，卡片下行左为模型选择下拉、右为发送按钮；无可用模型（列表为空或所选模型无密钥）时输入框与发送禁用，中央提示改指"工具 → 选项 → 模型"。
  - 会话绑定模型：面板切换模型即销毁重建会话；选项应用后重建并重置选择为默认。
  - 真实端点排错（用户截图 "stream ended without a completion marker"）：
    1. HTTP 层此前直接 POST 到 base_url，未拼接聊天端点——新增 `fc_agent_endpoint()`：OpenAI 兼容按 `/v1` 后缀补 `/chat/completions`、裸主机补 `/v1/chat/completions`、已含端点原样；Anthropic 补 `/v1/messages`；
    2. macOS 分支 Authorization 头缺 `Bearer ` 前缀；
    3. macOS 分支不检查 HTTP 状态码，非 200 响应被当空流——现缓冲错误体并以 "HTTP <code>: <body>" 报 ERROR；
    4. 流结束时 SSE 行缓冲未冲刷（末行无换行则丢 `[DONE]`）——工作线程在请求结束后强制喂一个换行。
- 不包含：图文（vision）配置（维持暂缓结论）。
- 验收条件：
  - v11/v10 文件升级不丢配置；v12 往返；非法列表拒绝。
  - 端点映射单测覆盖 SiliconFlow/OpenAI/Anthropic/完整端点/尾斜杠/空串。
  - 空模型列表时面板输入与发送禁用。
  - macOS 与 Windows 交叉构建通过；全部既有测试不回归。

## 实施记录

- 2026-12-22：任务建立并当日完成。设置 v12、模型页、面板门控与输入卡片、会话按模型重建、HTTP 层四项修复全部落地。UI 细节：CUI 按钮无 ghost 变体（属 chip），默认标记按钮用普通小按钮实现。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h/.c` | fc_model 结构、v12 读写与 v10/v11 迁移、9 条新文案键（zh/en 同步） | 已完成 |
| `src/agent.h/.c` | fc_agent_endpoint、Bearer 前缀、状态码检查、流尾冲刷 | 已完成 |
| `src/main.c` | 模型页 UI、面板输入卡片与门控、模型切换重建会话 | 已完成 |
| `tests/agent_test.c` | 端点映射 7 断言 | 已完成，通过 |
| `tests/ui_settings_test.c` | v12 往返、v11/v10 迁移、非法拒绝 | 已完成，通过 |
| `tasks/0041-model-management.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 设置 v12 | `ui_settings_test`（HOME=.temp/fakehome） | 通过 | 双模型往返（含中文显示名、空 base_url）、v11→单模型迁移、v10→默认窗口迁移、provider 0→空列表、count/default 非法组合拒绝、保存越界拒绝，全 PASS |
| 端点映射 | `agent_test` 直接调用 `fc_agent_endpoint` | 通过 | siliconflow /v1、裸 openai、尾斜杠、完整端点、anthropic 裸主机与 /v1/messages、空串，7 项断言 PASS |
| macOS 构建 | `make` | 通过 | build/fangcun 2439448 字节 |
| Windows 交叉构建 | `make CROSS=win` | 通过 | build/win/fangcun.exe 2930176 字节，0 错误 |
| 既有测试不回归 | 15 个 headless 测试统一脚本 | 通过 | pass=15 fail=0 |
| 面板门控与卡片布局 | 需 GUI 交互 | 未测试 | 禁用逻辑为 `active_model()==NULL`（代码审查 + 编译通过）；布局按 cui_box border/radius 实现，待用户实际打开确认 |
| 真实端点流式对话 | 需真实 key 与 GUI | 未测试 | 四项 HTTP 修复针对用户截图报错逐项排查所得；mock 无法完全复现真实网关行为，请用户用 SiliconFlow 端点复测 |

## 遗留问题与下一步

- 用户截图中的 SiliconFlow 报错在修复后需实测确认；若仍失败，错误事件现在会带 HTTP 状态码与响应体片段，便于定位。
- 面板模型下拉在 model_count==1 时仍显示（便于将来多模型一致体验），未做隐藏优化。
- 会话按模型销毁重建，切换模型丢失服务端上下文（本地对话块保留）；跨模型上下文迁移不在本期。
- token 估算仍为 4 字节≈1 token 粗粒度（见 0040 遗留）。

## 外部参考（如适用）

- 不适用，未引入外部内容。

## 提交

- 2026-12-22：与 0040/0042/0043 因同文件改动交织，合并为四组提交：`7bb76d1` Agent 核心、`0d1dd0d` 设置层、`b591a0b` 面板 UI、`8cb1155` 任务记录（含本节）。未推送远端。
