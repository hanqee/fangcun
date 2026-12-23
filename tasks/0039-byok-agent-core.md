# 任务：BYOK Agent 核心（阶段二）

状态：代码完成，macOS 验证通过；Windows 路径未测试

## 目标、范围与验收条件

- 目标：在阶段一面板壳子上接入 BYOK（Bring Your Own Key）Agent 对话能力。用户自带 API key，方寸直连模型服务（进程内纯 C，不引入 sidecar）。工具调用以"提议 + 用户批准"方式执行，IDE 自己执行被批准的操作，agent 不直接碰文件系统。
- 范围：
  - 设置 v10：`ui_settings` 新增 Agent 字段（provider、base_url、api_key、model），随既有设置文件一起写入 `<安装目录>/config/ui-settings.txt`（用户约束：配置一律存安装目录，不存别处）；选项对话框新增 Agent 配置页（key 掩码显示）。
  - 网络核心：新建 `src/agent.c`，跨平台 HTTP+SSE 流式（macOS NSURLSession / Windows WinHTTP，均为系统库），工作线程 + 事件队列，UI 每帧轮询。
  - Agent loop：上下文注入（当前文件、工作区结构、最近编译错误）；流式文本增量；工具提议卡片（读文件、apply_patch 提议、触发编译运行），批准后才由 IDE 执行，结果回填对话。
  - JSON 解析：vendor cJSON v1.7.18（MIT，third_party/cjson，来源记录见下）。
- 不包含：MCP、本地模型、语音、会话持久化、多 agent。
- 验收条件：
  - 设置 v9 文件升级到 v10 不丢既有字段；v10 往返读写正确；key 为空时保存不炸。
  - 选项页 Agent 配置可编辑、可保存，key 掩码显示。
  - SSE 流解析：用本地 mock SSE 服务（python3）验证 OpenAI 兼容格式的事件抽取（文本增量、工具调用、完成、错误），无需真实 key。
  - Agent 对话：发送消息后流式追加回复；工具提议出现批准/拒绝按钮；批准后由 IDE 执行（apply_patch 走编辑器 buffer 并标 dirty）。
  - 全程不阻塞 UI：网络在独立线程；UI 线程零 CUI 调用来自工作线程。
  - macOS 构建通过；新增 headless 测试通过；现有测试不回归。

## 实施记录

- 2026-12-22：任务建立。cJSON v1.7.18 已 vendor（SSH 克隆自 github.com/DaveGamble/cJSON，LICENSE 随附，MIT）。
- 2026-12-22：设置 v10 完成。`ui_settings` 增加 agent_provider / agent_base_url / agent_api_key / agent_model 四字段，文件格式升级 fangcun-ui-v10，v9 文件按缺省值加载不丢既有字段；选项对话框新增 Agent 配置页（提供方下拉、Base URL、Key 掩码、模型名、清除密钥）。
- 2026-12-22：`src/agent.c/.h` 完成。工作线程 + 互斥锁事件队列（TEXT/TOOL/DONE/ERROR），会话历史在锁内维护；OpenAI 兼容与 Anthropic 两套 SSE 归一化（文本增量、tool_calls 按 id 合并、finish_reason、content_block_start/tool_use、input_json_delta、message_stop、[DONE]）；工具批准握手（tool_cond 挂起工作线程直到 UI 批准/拒绝，结果以 tool 消息回填后自动续流）。系统提示仅在 fc_agent_start 注入一次。
- 2026-12-22：HTTP 层完成。macOS 用 NSURLSession + ARC delegate（阻塞等待 done_cond，不抢 UI）；Windows 用 WinHTTP（URL 解析 scheme/host/path、443/80、auth 头按提供方区分 x-api-key 或 Authorization: Bearer、WINHTTP_FLAG_SECURE 按 https）。
- 2026-12-22：`src/main.c` 集成完成。右侧 Agent 面板流式渲染（每帧最多泵 32 个事件；user/assistant/tool/note 四类块）；工具卡片批准/拒绝按钮由 IDE 执行 ide_read_file / ide_build_run / ide_apply_patch（越界路径、绝对路径、盘符、".." 段一律拒绝；patch 后提示已打补丁或失败原因）；上下文注入当前工作区、活动文件与最近一次编译结果；工具应用（选项页保存）与程序退出时销毁会话并清空对话块。
- 2026-12-22：Makefile 接线完成（agent.o、cJSON.o 规则，Darwin 链接 -pthread，win 分支 -lwinhttp）；新增 tests/agent_test.c（用 cJSON 构造 SSE 载荷避免手写转义错误）。
- 2026-12-22：修复自审发现的问题——worker 循环在工具结果回填后未重新发起请求（原逻辑 turn_over 恒真）；Anthropic message_stop 未提交待议工具；fc_agent_send 双重加锁；agent.c 中死代码与垃圾行清理；main.c 中 Agent 面板注释缩进对齐。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cjson/cJSON.c/.h/LICENSE` | JSON 解析 | 已引入 |
| `src/ui_settings.h/.c` | v10 Agent 字段与读写、Agent 配置页文案键 | 已完成 |
| `src/agent.c/.h` | 网络核心与事件队列 | 已完成 |
| `src/main.c` | 选项页、对话面板、工具批准集成 | 已完成 |
| `Makefile` | 编译新模块 | 已完成 |
| `tests/agent_test.c` | SSE 解析、工具合并、缺密钥错误断言 | 已完成，通过 |
| `tasks/0039-byok-agent-core.md` | 本记录 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 设置 v10 | `tests/ui_settings_test`（HOME=.temp/fakehome 无 GUI 运行） | 通过 | v9→v10 升级不丢字段、v10 往返、空 key 保存均 PASS |
| SSE 解析 | `tests/agent_test`（feed_sse 注入构造载荷，无需真实 key） | 通过 | OpenAI 跨 feed 文本分裂×2、tool_calls 按 id 合并成 1 个 TOOL 事件、Anthropic 文本与 tool_use、畸形行忽略、缺 key 报 "no API key configured"，全部断言 PASS |
| macOS 构建 | `make`（Darwin 分支） | 通过 | build/fangcun 生成（约 2.43 MB） |
| 现有测试不回归 | 全部 13 个 headless 测试逐个构建运行 | 通过 | agent_test、cjk_editor_width、dialog_layout、editor_wrap、git_status_parse、font_support（从 build/ 内以参数 1 运行）、main_layout、menu_dialog_close、panel_close_id、shortcuts、single_file（预建"空 格"目录）、toolchain、ui_settings、workspace_tabs、project 全 PASS。single_file/project/workspace_tabs 首跑失败经与 HEAD 提交 a3c76f0 的干净 worktree 对照，确认均为调用姿势问题（cui.o 需 -x objective-c 编译、workspace_tabs 需 -Ithird_party/cui、字体测试需特定参数），非本任务回归；对照 worktree 已删除 |
| 流式对话与批准（真实服务商） | 需真实 API key 与 GUI 交互 | 未测试 | 本机未持有任何服务商密钥；批准/执行路径已由 agent_test 的事件流与 main.c 集成逻辑覆盖，端到端待用户配置 key 后验证 |
| Windows WinHTTP 路径 | 交叉编译 + Win7/10/11 真机 | 未测试 | 仅按 WinHTTP API 编写并通过 macOS 端语法审查（win 分支 Makefile 已加 -lwinhttp）；无 Windows 环境 |
| UI 不阻塞 | 代码审查 + 线程模型 | 通过（结构性） | 网络与 SSE 解析全部在工作线程；UI 线程仅经 fc_agent_pump 轮询取事件、经 submit/destroy 加锁投递；工作线程不调用任何 CUI 接口 |

## 遗留问题与下一步

- Win7/10/11 未测；WinHTTP 与 TLS 1.2 行为待真机验证（Win7 需确认系统是否启用 TLS 1.2）。
- 真实服务商端到端（发送→流式→批准工具→回填→续流）待用户配置密钥后手动验证。
- API key 明文存安装目录 config（单用户本地场景；文档告知用户）。
- 会话历史无上限截断策略（超长对话可能超出请求体预期），后续加滚动窗口。
- 已提交（2026-12-22，main 分支）：`6463ee5` chore(deps) 引入 cJSON、`a9eb3d4` feat(settings) v10、`9cee8f9` feat(agent) 核心、`7c1ab30` feat(ide) 面板集成、`9258425` docs(tasks) 本记录。三远端均已推送 `a3c76f0..9258425`：origin（GitHub hanqee/fangcun）、gitee（azureroots/fangcun）、gitcode（azureroots/fangcun），GitCode 钩子检查 PASSED。

## 外部参考（如适用）

- 引入外部内容：cJSON v1.7.18（MIT），来源 github.com/DaveGamble/cJSON，SSH 克隆，LICENSE 随附至 third_party/cjson/LICENSE。仅作 JSON 解析库，未复制其他内容。

## Git 锚点（自研 Agent 核心定位，2026-12-23 记录）

- 自研范围文件：`src/agent.c`、`src/agent.h`（核心）；面板集成在 `src/main.c` 的 `draw_agent_panel` 等函数；配置在 `src/ui_settings.*` 的 `fc_model`。
- 引入提交：`9cee8f9` feat(agent): 新增 BYOK Agent 核心，SSE 流式解析与工具批准握手。
- 关键演进提交：`7bb76d1`（上下文截断/双模式/模型校验）→ `2d9f3a6`（异步校验/补丁新建文件）→ `ae004bd`（图片附件多模态，任务 0051）。
- 记录时 HEAD：`c52292fc3c8aeef4f2ad5acd0d95e898c4b12473`（main，已推三远程）。
- 该 HEAD 下文件 blob：`src/agent.c` = `76eb97e3e65cfeeb1508c81215d947c253175e75`，`src/agent.h` = `d7bfbbd4f859e97d03373bb6806924fd97c4f6c8`。
- 取回方式：`git show c52292f:src/agent.c`，或 `git checkout c52292f -- src/agent.c src/agent.h`（后者会改动工作区，慎用）。
