# 任务：Agent 面板壳子（阶段一，纯 UI 无网络）

状态：进行中

## 目标、范围与验收条件

- 目标：在 IDEA 风格主布局的右侧增加一个可停靠的 Agent 对话面板壳子（图标开关、拖宽、标题行、消息区、输入行），为后续 BYOK Agent 阶段提供真实 UI 载体。参考 TRAE/Zed 右侧对话栏的形态。
- 范围：仅 UI 层。包含：48px 工具条纹上的 Agent 图标开关、右侧 `cui_split` 停靠面板（比例会话内记忆）、面板标题行 + 关闭按钮、占位消息区、单行输入框 + 发送按钮（发送仅提示"尚未接入"）。不包含：任何网络请求、LLM 接入、设置页 provider 配置、工具调用批准流。
- 验收条件：
  - 面板可通过工具条纹图标开合，关闭按钮同样可关；
  - 面板停靠于编辑器右侧，拖拽分隔条可调整宽度，比例在会话内保持；
  - 面板与左侧项目/Git 面板、底部日志面板可同时存在，布局不塌；
  - 欢迎页打开时主布局（含面板）不渲染；
  - macOS 构建通过；现有 headless 布局测试通过并新增面板存在性与位置断言；
  - 实际启动一次确认无崩溃。

## 实施记录

- 2026-12-22：初版实现。`app_state` 新增 `agent_panel_visible`、`agent_ratio`、`agent_input`；`draw_project_entry` 加 Sparkles 图标开关；`workspace-layout` 行内以 `cui_split("agent")` 将编辑器列包为第一窗格、Agent 面板为第二窗格（min 440/320），与左侧 `main` split 对称；`draw_agent_panel` 输出标题行、占位消息、输入行。默认打开（TRAE 形态），比例默认 0.30。文案走 `ui_text` 中英双表。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 面板状态、开关、绘制、布局接入 | 已生成 |
| `src/ui_settings.h` | Agent 相关文案枚举 | 已生成 |
| `src/ui_settings.c` | 中英文案表 | 已生成 |
| `tests/main_layout_test.c` | 面板存在性与几何断言 | 已生成 |
| `tasks/0029-agent-panel-shell.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 构建与现有测试 | macOS clang，`make`；headless 测试套件 | 通过 | `make` 无错误；main_layout、ui_settings、panel_close_id、workspace_tabs、dialog_layout、editor_wrap 全部 PASS |
| 面板几何与开关 | `main_layout_test.c` 新增 `check_agent`（1200×780 与 932×581 两种视口，开/关） | 通过 | 标题、发送按钮位于编辑器右侧、面板贴视口右缘、元素均在面板内；关闭后面板文本消失 |
| 窄窗口不溢出 | 调试程序实测 932 宽下面板 652..932 | 通过 | min 调整为 380/280 后窄窗两窗格恰好贴边 |
| 实际启动 | macOS 启动 `build/fangcun` | 未执行 | 用户上课中，按要求不弹窗；headless 几何断言已覆盖布局正确性 |

## 遗留问题与下一步

- Win7/10/11 未测（本机无环境）；拖拽比例的手感与 IME 待真机验证。
- 中途发现并修复两个问题：英文文案数组漏插 5 条（段错误根因）；窄窗口下 split min 之和超可用宽度导致首帧溢出（CUI 首帧不缩放 min，已把 min 降到 380/280）。
- 提交：`b5d334d`（feat(agent): 新增右侧 Agent 对话面板壳子），已推送到 origin(GitHub)、gitee、gitcode 三远端 main（ec82c6f..b5d334d，均成功）。
- 阶段二（BYOK 网络层、设置页 provider 配置、工具批准流）另行建任务。

## 外部参考（如适用）

- 无外部代码引入。TRAE/Zed 右侧对话栏仅作体验参考，未复制任何素材。
