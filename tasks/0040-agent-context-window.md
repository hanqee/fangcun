# 任务：Agent 上下文窗口配置与滚动截断

状态：完成（macOS 验证通过；真实服务商端到端未测试）

## 目标、范围与验收条件

- 目标：延续 0039 的遗留项"会话历史无上限截断策略"。允许用户按模型声明的上下文窗口配置 token 预算；超限时滚动丢弃最旧消息，并在对话区显示"已省略较早的 N 条消息"提示块。
- 范围：
  - 设置 v11：`ui_settings` 新增 `agent_context_window`（token 数，默认 200000，合法 0..100000000），仍写入安装目录 `config/ui-settings.txt`；选项 Agent 页新增数字输入框。
  - `src/agent.c`：新增公开纯函数 `fc_agent_trim_json()`——按 4 字节≈1 token 估算每条消息序列化大小，从最旧的可删消息开始丢弃；保留 system 提示与至少最后一条消息；丢弃后若队首是孤立工具结果（OpenAI `role:"tool"`、Anthropic 仅含 tool_result 的 user 消息）或开头 assistant（Anthropic 拒绝首条 assistant），一并丢弃。每次构建请求前执行，丢弃数经 `FC_AGENT_EV_NOTE`（文本 `trim:<n>`）上报 UI。
  - `fc_agent_start()` 增加 `context_window` 参数（<=0 用 `FC_AGENT_CTX_DEFAULT`）。
- 不包含：图文（vision）支持配置——当前面板无图片入口，等有实际消费方再加（与用户讨论后决定暂缓）。
- 验收条件：
  - v10 文件升级 v11 不丢既有字段且得到默认窗口；v11 往返正确；非法窗口值加载/保存均拒绝。
  - 截断函数单测：宽预算不丢、紧预算丢最旧且队首为普通 user、末尾消息保留、零预算不动。
  - UI：超限后对话区出现本地化提示块；选项页可编辑并持久化。
  - macOS 与 Windows 交叉构建通过；全部既有测试不回归。

## 实施记录

- 2026-12-22：任务建立并当日完成。设置升级 fangcun-ui-v11；agent.h 新增 FC_AGENT_EV_NOTE / FC_AGENT_CTX_DEFAULT / fc_agent_trim_json 声明；main.c 选项页加输入框、应用时解析校验（非法回退 200000）、pump 处理 NOTE 事件渲染本地化提示；agent.c 顺带修复 Windows 分支缺 `#include <stdio.h>`（snprintf/sscanf 隐式声明，仅 mingw 暴露）；Makefile win 分支补 `-lwinpthread`（agent 工作线程依赖 pthread，此前 exe 为旧产物）。
- 交叉编译发现并修复的两个真问题：`stdio.h` 缺失、win 链接缺 winpthread。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h/.c` | v11 字段、读写校验、两条新文案键（zh/en 同步） | 已完成 |
| `src/agent.h/.c` | NOTE 事件、窗口参数、截断实现 | 已完成 |
| `src/main.c` | 选项页输入、会话传参、提示块渲染 | 已完成 |
| `Makefile` | win 分支 -lwinpthread | 已完成 |
| `tests/agent_test.c` | 新增历史截断用例（7 项断言组） | 已完成，通过 |
| `tests/ui_settings_test.c` | v11 往返、v10 升级默认值、非法值拒绝 | 已完成，通过 |
| `tasks/0040-agent-context-window.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 设置 v11 | `ui_settings_test`（HOME=.temp/fakehome） | 通过 | v11 往返（128000 保留）、v10→v11 默认 200000、ctx 非数字/缺行拒绝、保存越界拒绝，全 PASS |
| 截断逻辑 | `agent_test` 直接构造 11 条消息数组 | 通过 | 宽预算 0 丢弃；紧预算(400) 丢弃 6 条后队首 system→user、末尾为"final question"；零预算不动 |
| macOS 构建 | `make` | 通过 | build/fangcun 2426448 字节 |
| Windows 交叉构建 | `make CROSS=win`（llvm-mingw） | 通过 | build/win/fangcun.exe 2924032 字节；修复 stdio.h 与 winpthread 后 0 错误 |
| 既有测试不回归 | 15 个 headless 测试（.temp/run_tests.sh 统一脚本） | 通过 | pass=15 fail=0 |
| UI 提示块与选项页 | 需 GUI 交互 | 未测试 | 按用户要求静默开发未弹窗口；渲染路径为既有 note 块复用，逻辑经 pump 分支代码审查 |
| 真实服务商端到端 | 需真实 key | 未测试 | 同 0039 遗留项 |

## 遗留问题与下一步

- token 估算为 4 字节≈1 token 的粗粒度近似，中文文本会低估（UTF-8 每字 3 字节≈0.75 token 估算 vs 实际≈1+ token）；预算应留余量，后续可按字符类型加权。
- Anthropic 路径的 system_prompt 走独立字段，不计入预算；提示词最长 4096 字节，影响很小。
- 截断只发生在请求构建前，UI 侧对话块不删除，用户仍能看到完整本地历史（有意为之）。
- 选项页输入非法数字时静默回退 200000，未做行内报错提示。

## 外部参考（如适用）

- 不适用，未引入外部内容。

## 提交

- 2026-12-22：与 0041~0043 因同文件改动交织，合并为四组提交：`7bb76d1` Agent 核心、`0d1dd0d` 设置层、`b591a0b` 面板 UI、`8cb1155` 任务记录（含本节）。未推送远端。
