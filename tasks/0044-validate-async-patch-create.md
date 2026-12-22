# 任务：模型校验后台化、ide_apply_patch 新建文件、工具结果回显

状态：完成（macOS 验证通过；GUI 端到端待用户实测）

## 目标、范围与验收条件

- 目标：用户实测反馈两点：① 保存模型时的可用性校验是同步阻塞调用，期间界面无反馈，要求加遮罩/状态提示；② Agent 模式让模型"在仓库根目录生成 hello.c"没有生效——截图显示 `ide_apply_patch` 工具卡片（args 为 `{"path":"hello.c","old":"","new":"#include <stdio.h>…"}`）执行后文件未出现。
- 根因与方案：
  - **② 根因**：`agent_execute_tool` 的 `ide_apply_patch` 分支先 `fopen(full,"rb")`，文件不存在即返回 "error: cannot open"，无法表达"新建文件"（old 为空 + 文件不存在正是新建语义）。修复：文件不存在且 old 为空 → 直接以 new 内容创建文件并返回 "created …"；文件不存在且 old 非空 → 明确提示传空 old 新建；文件存在且 old 为空 → 拒绝（原逻辑 `strstr(buf,"")` 会把 new 插到文件头，属误行为）。工具 schema 描述同步补充"empty old creates a new file"。
  - **② 附带**：批准/拒绝后卡片原本无任何结果反馈，用户无从知道执行成败。现在把执行结果写入块文本并回显（error 前缀 danger 色，成功 success 色）。
  - **① 方案**：CUI 无通用 z 序遮罩原语，改为后台线程 + 表单内状态：agent.c 新增 `fc_agent_check_start/poll/free`（detached pthread 跑 `fc_agent_validate`，结果写入堆上 job；UI 提前释放时置 orphaned 由线程完成时自释放，无竞态泄漏）。main.c 保存按钮点击改为发起校验，按钮 `.loading` 转圈（忽略点击），下方灰字"正在校验模型可用性，请稍候…"；每帧在选项对话框前轮询，完成帧提交表单（`model_form_commit`）或显示失败红字；对话框关闭则丢弃结果。UI 全程不阻塞。
  - 顺带修复字体列表构建的未定义行为 `font_items[font_count++] = font_names[font_count - 1]`（同表达式内读写无序），改为先赋值后自增，消除一条编译告警。
- 不包含：真遮罩层/模态弹层（CUI 无该原语）；校验取消按钮。
- 验收条件：
  - `fc_agent_check_*` 对 200 端点轮询得 1、死端口得 2 且带原因、运行中释放不崩溃。
  - `ide_apply_patch` 新建/编辑/拒绝空 old 三分支逻辑经代码审查，GUI 实测由用户复测。
  - macOS 与 Windows 交叉构建通过；全部既有测试不回归；新增告警为零。

## 实施记录

- 2026-12-22：任务建立并当日完成。`.temp/async_test` 对 mock（8099）实跑三路径通过。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/agent.h/.c` | fc_agent_check 异步校验接口与实现；ide_apply_patch schema 描述更新 | 已完成 |
| `src/ui_settings.h/.c` | 新文案键 UI_MODEL_CHECKING（zh/en） | 已完成 |
| `src/main.c` | 保存按钮后台校验与 loading、model_form_commit 提取、结果轮询与丢弃、patch 新建文件、工具结果回显、font_count UB 修复 | 已完成 |
| `tasks/0044-validate-async-patch-create.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 异步校验 | `.temp/async_test` 对 mock（200）、死端口、运行中释放 | 通过 | live=1；dead=2 "Could not connect to the server."；orphan 无崩溃 |
| patch 新建文件 | 代码审查（函数为 main.c 内部 static，无独立单测入口） | 未测试 | 三分支逻辑明确；请用户在 GUI 复测 Agent 建 hello.c |
| 工具结果回显 | 需 GUI 交互 | 未测试 | 请用户实测确认 |
| macOS 构建 | `make` | 通过 | build/fangcun 2453496 字节，新代码 0 告警 |
| Windows 交叉构建 | `make CROSS=win` | 通过 | build/win/fangcun.exe 2937344 字节，0 错误 |
| 既有测试不回归 | 15 个 headless 测试统一脚本 | 通过 | pass=15 fail=0 |

## 遗留问题与下一步

- 校验期间无"取消"入口，只能等最长约 25 秒超时；关闭选项对话框会丢弃结果（不提交、不报错）。
- `agent_execute_tool` 仍是 main.c 内部 static，工具执行逻辑无法独立单测；后续可下沉到 agent.c 或独立模块。
- 校验进行中切到其他设置页再切回，状态仍正确（轮询在对话框绘制前，与页签无关）。

## 外部参考（如适用）

- 不适用，未引入外部内容。

## 提交

- 2026-12-22：分三组提交：`2d9f3a6` Agent 异步校验接口、`82c6554` IDE 校验 UI 与补丁修复、`72d7ad7` 本记录。
- 同日推送三远端 `main`（e75b100..72d7ad7，共 8 个提交，含 0040~0043）：origin（GitHub）、gitee、gitcode 均快进成功，最终提交 `72d7ad7`。
