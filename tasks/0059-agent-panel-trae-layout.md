# 任务：Agent 面板布局按 TRAE 风格重构

状态：部分完成（代码与 headless 验证通过；GUI 手动回归归门禁④）

## 目标、范围与验收条件

- 目标：把右侧 Agent 面板从“标题＋会话操作行在底部”的布局，改为 TRAE CN Agent 窗口的三段式：顶部栏（标题＋工具按钮）、中部对话记录、底部输入区（输入框内可附图、框底一排按钮）。
- 范围：
  - 顶部栏左侧显示“方寸智能体”／“Fangcun Agent”；右侧图标按钮：新建任务、历史任务、搜索任务、保存会话、关闭面板（分享暂不做，无对应后端能力）。
  - 历史任务、搜索任务改为顶栏按钮触发的 popover 浮层；底部原“保存/新会话/历史下拉/删除”会话操作行移除。
  - 输入区保持现状并核对：附件缩略图在输入框卡片内、模式/模型/+图片/发送按钮在输入框下方。
  - 不包含：会话存储结构改动、分享功能、富文本输入（仍为单行输入＋附件卡片）。
- 验收条件：
  - `make`（adam）与 `make CROSS=win`（self）零新增告警。
  - 顶栏五个按钮可用：新建清空面板、历史浮层可恢复/删除会话、搜索浮层可按关键词过滤并恢复、保存写入存储、关闭隐藏面板。
  - 状态提示（已保存/已恢复/已删除/不支持）仍可见一次。
  - GUI 手动回归由门禁④执行，本次以代码审查＋构建验证为准。

## 实施记录

- 2026-12-24：确认 CUI 提供 `cui_popover`（锚定前一组件的浮层，`cui_popover_toggle/close` 控制）与 `CUI_ICON_PLUS/HISTORY/SEARCH/SAVE/X` 图标，可支撑顶栏方案；会话缓存 `agent_sess_ids/names`（≤16 条）与 `agent_sessions_refresh` 复用为浮层数据源，无需新增存储调用。
- 2026-12-24：`ui_settings.h/.c` 末尾追加 7 个键（标题、新建任务、历史任务、搜索任务、空列表、搜索占位、无匹配），zh/en 同步；新增 `app_state.agent_sess_query` 作为搜索浮层输入缓冲；`draw_agent_panel` 顶栏重写为标题＋5 图标按钮＋历史/搜索 popover，删除底部会话操作行，恢复入口统一走浮层（点击即恢复并关闭浮层）。

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | Agent 面板顶栏重构、历史/搜索浮层、按条删除辅助（删除旧 `agent_delete_session`） | 已改，构建与 headless 验证通过 |
| src/ui_settings.h | 新增 7 个界面文案键 | 已改 |
| src/ui_settings.c | zh/en 文案 | 已改 |
| tests/main_layout_test.c | 顶栏标题/五图标/旧行移除断言＋历史、搜索浮层开合冒烟 | 已改，PASS |

## 验证结果

| 项 | 环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| `make`（adam） | macOS Intel | 通过 | 仅既有 2 条 `-Wmissing-braces`（main.c:2857/2862），无新增告警 |
| `make CROSS=win`（self） | llvm-mingw 交叉 | 通过 | 同上 2 条既有告警，无 error |
| `main_layout_test` | macOS headless（CUI_NO_APP） | 通过 | 顶栏标题＋5 图标按钮位置、旧会话操作行移除、历史/搜索 popover 点击开合断言，输出 PASS |
| `panel_close_id_test` / `dialog_layout_test` / `menu_dialog_close_test` | macOS headless | 通过 | 各输出 PASS，无 id 冲突回归 |
| `ui_settings_test` | macOS（临时 HOME） | 通过 | 含 zh/en 文案目录一致性检查 |

踩坑记录：

- `cui_popover_opts.width` 是 `float`，不是 `cui_size`，不能写 `CUI_PX(300)`。
- 图标字形（`CUI_ICON_X` 等）会以文本节点出现且与标签页关闭按钮重名，headless 断言须限定在面板矩形内查找。
- `cui_input` 的 placeholder 不产生可匹配的文本节点，浮层内容冒烟改用 `cui_popover_is_open`。
- 测试链接命令中 `-x objective-c` 会作用到后续 `.o`，需 `-x none` 复位；zsh 里变量存对象列表不会展开通配符，需内联 `build/adam/*.o`。

## 遗留问题

- 分享当前会话：TRAE 有此按钮，方寸暂无导出/分享能力，未实现。
- 富文本输入（输入框内嵌图片混排）：CUI 输入为纯文本单行，本次以“卡片内缩略图行”近似，不做混排。
- 历史浮层仅缓存最近 16 条，无分页/滚动加载。
- GUI 实机回归（浮层弹出位置、窄面板下按钮排布）待门禁④执行后补记。

## 推送记录

- 2026-12-24：本地三组提交 `3e7efb4`（feat）、`2dda417`（test）、`e10681b`（docs）分别推送三远程，全部快进 `797a6e1..e10681b main -> main`；推送后 `git ls-remote` 核对三处 main 指针一致为 `e10681b`，gitcode 钩子 PASSED。
