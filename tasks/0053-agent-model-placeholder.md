# 任务：Agent 面板模型选择器未配置时的灰色占位

状态：完成（headless 验证通过；灰显效果随 GUI 复测顺带确认）

## 目标、范围与验收条件

- 目标：Agent 面板底部模型下拉在用户尚未配置任何模型时不再整体隐藏，改为显示灰色禁用的"模型"占位，让用户知道这里可以选模型、且当前不可用是因为还没配置。
- 范围：仅 `draw_agent_panel` 的模型选择器分支与 i18n 文案；配置入口仍走 设置 → 模型 页，本次不加跳转按钮。
- 验收条件：
  1. 未配置模型：模型下拉显示灰色"模型"（placeholder + disabled，CUI 按 TEXT_MUTED 与 0.45 透明度渲染），点击无响应；Chat/Agent 模式下拉同步禁用。
  2. 已配置模型：行为与原先一致（显示选中模型名，切换即重建会话）。
  3. 既有套件全绿；mac 与 CROSS=win 编译零新增警告。

## 实施记录

- 2026-12-23：核实 `cui_select_ex`（third_party/cui/cui.c:52524）对 `count==0、*index==-1` 安全：`has` 为假时显示 placeholder（TEXT_MUTED），disabled 叠加 0.45 透明度且不响应点击。据此把原 `if (can_chat)` 包裹的模型下拉改为始终渲染：`model_count<=0` 走占位分支，否则原逻辑（顺带修复了"有模型但选中索引失效导致下拉消失"的边角，现在仍可从列表重选）。
- 2026-12-23：新增文案键 `UI_AGENT_MODEL_NONE`（zh "模型" / en "Model"，追加于两表尾部）。
- 2026-12-23：按用户要求统一禁用态——未配置模型时 Chat/Agent 模式下拉同样置为 disabled（`agent-mode-pick` 传 `.disabled = model_count <= 0`），与模型占位、输入框、发送按钮一致；已配置后恢复可用。复验：双平台仅基线 2 警告，套件 16/16。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 模型下拉未配置时渲染灰色禁用占位 | 已验证（headless） |
| `src/ui_settings.h` / `src/ui_settings.c` | `UI_AGENT_MODEL_NONE` 文案键（zh/en） | 已验证（随套件） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 占位分支安全性 | 阅读 `cui_select_ex` 实现（index=-1/count=0 路径） | 通过 | placeholder 走 TEXT_MUTED，disabled 时不响应交互 |
| 既有套件回归 | `.temp/run_tests.sh`（16 项） | 通过 | pass=16 fail=0 |
| 双平台编译 | `make` 与 `make CROSS=win` | 通过 | 仅 main.c 基线 2 条 -Wmissing-braces，无新增 |
| 灰显视觉效果 | macOS/Windows GUI 目测 | 未执行 | 随 0051 的 GUI 复测顺带确认 |

## 遗留问题与下一步

- 占位状态下可考虑点击提示"去设置添加模型"或直达设置页，本次未做。

## 外部参考（如适用）

- 无。
