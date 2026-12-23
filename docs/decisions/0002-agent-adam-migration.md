# 决策 0002：Agent 核心迁移到 Adam 库（会话持久化／记忆／结构化输出）

状态：方向已定；迁移未实施。门禁① Spike 已于 2026-12-23 在 macOS（Intel）通过六项（证据见 tasks/0055）；其余验证门槛未执行。

## 背景与决定

方寸C 的 Agent 能力（0039–0044、0051）由自研 `src/agent.c`（约 1400 行）实现：BYOK、NSURLSession/WinHTTP、cJSON、工作线程＋事件队列，覆盖云 API 流式对话、工具审批、多模型管理、上下文截断与图片附件。仓库记录中缺少"评估 Adam 后选择自研"的决策文档，本文件一并补上这段历史：2026-12-21 曾对 sqliteai/adam 做过适配性评估并拟定集成设计（线程隔离、工具即权限边界、patch 先提议后写盘、v1 砍持久化），12-22 落地时按该设计自研实现，未引入 Adam 代码。

现用户明确需要三项自研补齐代价高或做不动的能力：**会话持久化、长期记忆、结构化输出**。据此决定：

- **将 Agent 核心迁移到 Adam 库**（sqliteai/adam，MIT），以 `third_party/adam` vendor 最小源集方式引入。
- **对外 API 不变**：`src/agent.h` 的 `fc_agent_*` 符号保持原样，新增适配层 `src/agent_adam.c`；`src/main.c` 面板、工具审批卡片、图片附件 UI 不改动。
- **过渡期双后端并存**：Makefile 开关 `AGENT_BACKEND=self|adam` 切换，自研版保留为回退路径；Adam 路线稳定后删除自研版另记提交。
- **分两期**：一期＝会话持久化＋结构化输出＋现有能力平移（会话依赖 sqlite-vector＋sqlite-memory 扩展，见下节修正）；二期＝长期记忆（嵌入模型选型与检索链路先验证再开）。

此决定限定技术方向，不表示迁移已完成、Windows 依赖已打通、或任何目标系统已通过验证。

## 依据及边界

对 Adam 0.7.0（本地 clone 提交 `d1b1d19`）的接口核实（2026-12-23）：

- **可直接映射**：`adam_settings_set_provider/set_base_url`（Anthropic/OpenAI/Gemini）；`adam_settings_set_stream`＋`adam_stream.c` 真流式 SSE；`adam_settings_add_tool` 回调可承载"提议＋审批"握手；`adam_abort` 支持任意线程中断（自研版没有的能力）；`adam_history_attach` 承担图片 base64 与双协议序列化；`adam_run_json`（schema 约束的结构化输出）；`adam_settings_set_llm_callback`（已实现，headless 测试可注入假响应绕开网络）。
- **会话依赖修正（Spike 门禁①核实）**：`adam_session_*` 全部以 `adam_memory_t*` 为参数，`adam_memory_open` 内部调用 `sqlite3_vector_init` 并加载 sqlite-memory 扩展。会话持久化**不是仅 sqlite3 单文件**，一期必须一并 vendor sqlite-vector＋sqlite-memory 两个扩展（含其依赖 md4c）；sqlite-memory 在缺失 llama 时可用 `DBMEM_OMIT_LOCAL_ENGINE`＋`DBMEM_OMIT_REMOTE_ENGINE` 编译，剔除 `dbmem-lembed.c` 即可，会话读写不依赖嵌入引擎。
- **硬约束一（Windows 网络层）**：`http_fn` 自定义传输回调在 adam.c:1043 为 "not yet implemented"，无法注入方寸现成的 WinHTTP 层。Windows 使用 Adam 必须交叉编译 curl＋mbedTLS 静态链入。反向收益：mbedTLS 自带 TLS 栈，不依赖系统 Schannel，可绕开 Win7 需系统更新才支持 TLS 1.2 的已知痛点（见 0002 前置验证记录：llvm-mingw `-static` 无法消除 UCRT 依赖，运行库问题另行处理）。
- **硬约束二（历史不透明）**：`adam_history_t` 无迭代/删除接口，自研的预算式滚动截断（0040）与 image-aware token 估算（0051）没有直接等价物；只有 `adam_history_estimate_tokens` 与 `adam_history_summarize`（LLM 摘要，额外 API 调用）。截断策略需实测选择：计数重建历史，或给 Adam 打本地补丁（参照 CUI 本地补丁先例记账）。
- **安全边界**：Adam 内置 shell 与裸文件系统工具必须经编译开关关闭（`ADAM_NO_SHELL`、`ADAM_NO_FILESYSTEM`），工具一律由方寸注册、审批卡片放行后由 IDE 执行，"agent 不直接碰文件系统"的既有原则不变。会话文件存放于 `<安装目录>/config/agent/`，遵守配置存储规范。
- **许可与来源**：MIT，LICENSE 随 vendor 保留；引入时按 AGENTS.md 第四节记录仓库、提交、文件范围。`references/adam` 继续作为研究参考，`third_party/adam` 为引入副本，两者分开记账。
- **上游风险**：Adam 仍属早期项目（0.7.0，API 可能变动）；锁定提交 vendor，升级视为显式变更另行验证。

## 验证门槛（未执行）

- **Spike（macOS，门禁①）**：vendor 最小源集编译通过；50 行控制台程序验证六项——流式回调、工具循环、图片 attach、abort、会话存取、`run_json`。任一不通则停止并记录，不进入适配层。**2026-12-23 macOS 实测：六项全部通过**；附带发现见上节"会话依赖修正"。Windows 侧同源集未测。
- **行为等价（门禁②）**：现有 `agent_test`、`agent_img_test` 的断言语义在 Adam 后端等价通过（用 `llm_fn` 注入假响应重写）；截断行为对照 0040 验收项。
- **Windows 接线（门禁③，最大不确定项）**：Makefile 增加 curl＋mbedTLS 交叉构建；`make CROSS=win` 通过；Win7/10/11 真机验证启动、TLS 连接、会话读写。此门禁未过则 Adam 后端限 macOS/Linux，Windows 继续用自研后端，不得伪称三平台支持。
- **GUI 回归（门禁④）**：面板对照 0042–0044、0051 验收清单逐项实测（真实服务商 key）；会话列表 UI 为新增项，随一期功能一并验收。
- **体积与打包**：记录 `make package-win` 前后 zip 体积差，纳入发布说明。

## 后续决策

- 一期完成后评估二期记忆链路：嵌入模型来源（服务商 embedding API 或本地 GGUF）单独写决策或任务记录；sqlite-vector 交叉编译在一期会话门禁（Windows 门禁③）已覆盖。
- 若上游后续实现流式 `http_fn`，重新评估"注入方寸 HTTP 层、去掉 curl/mbedTLS"的简化路径，届时另记。
- 双后端并存期间，任何 Agent 新功能只写 Adam 后端；自研后端仅修缺陷不做增强，避免分叉扩大。

## 参考与追溯

- 任务记录：[`tasks/0055-agent-adam-migration.md`](../../tasks/0055-agent-adam-migration.md)（本决策与后续迁移实施）；历史：[`tasks/0039-byok-agent-core.md`](../../tasks/0039-byok-agent-core.md)（含自研核心 Git 锚点）、0040–0044、0051。
- 上游仓库：<https://github.com/sqliteai/adam>（SSH `git@github.com:sqliteai/adam.git`）；研究副本 `references/adam`，锁定提交 `d1b1d19`（0.7.0），MIT。本文件撰写时未引入任何外部代码。
- 接口证据（撰写时核实）：`src/adam.h` 619–821（settings/history/run/pool）、`src/adam.c:1028`（llm_fn 已实现）、`src/adam.c:1043`（http_fn TODO）、`src/adam_stream.c:539–606`（SSE 解析与 stream:true 注入）、`src/adam_net_apple.m:281`（NSURLSession 流式）、Makefile 210–255/619–628（平台传输与最小源集）。
