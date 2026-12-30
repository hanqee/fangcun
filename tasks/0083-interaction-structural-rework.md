# 任务：交互整改结构批——欢迎页统一、设置语义、菜单重排

状态：S1–S6 全部完成（2026-12-30；路线图 M3；0004 P1–P3 已随 0097 落地；设置语义与欢迎页口径已于 2026-12-29 定案；0005 R1 kit 选项页并入已随 S5 落地）

## 决策记录

- 2026-12-29 用户定案：设置对话框采用 **IDEA 草稿式**语义（3.1/3.2/3.6 二选一出口），并确认方寸C 整体按 IDEA 的操作逻辑设计。要点：
  - 所有设置项先入草稿，点"应用"或"确定"才生效并落盘；"取消"须完整回退——现有外观/编辑器/运行类"改了即生效即落盘"与 CMake/Git/生成器/模型"仅草稿"的混用状态统一为前者服从后者。
  - 即时生效例外路径一并收编：编译器目录"浏览"回调点完即写 `preferences.compiler_root` 并触发工具链重扫，草稿式下须改为随"应用"生效。
  - "应用"按钮无条件 `fc_agent_destroy` 重建 Agent 的副作用维持 3.4 既定整改：仅模型/后端真实变更时重建，且先弹确认。
  - 本决策不改变范围外条目：3.3 版本控制独立设置页、3.5 离线降级保存、3.7 API key 遮蔽、2.x 菜单重排、1.x 欢迎页统一照旧。
- 2026-12-29 用户补充前提与口径（同日问答定案）：
  - **欢迎页"项目／自定义"两个子页版式为冻结基线**（以用户确认的实机截图为准）：本任务所有操作只允许改宿主、事件接线与变量，不得改动这两页的任何布局、尺寸、文案位置；`tests/welcome_page_test.c` 的版式几何断言升级为冻结守卫，只许更严不许放宽。
  - **启动流程学 IDEA 两阶段**：已打开过项目（沿用现有"打开上次项目"设置开关判定）则直接进主窗口，否则一律先停在独立欢迎窗口；仅在新建、打开、克隆真正完成后进入主界面。据此 1.x 的统一方向修订为"欢迎窗口是唯一欢迎态"，删除主窗口内嵌欢迎覆盖层；"关闭文件夹"对应 IDEA Close Project，回到欢迎阶段。1.6 口径改为"有明确闭环出口"，欢迎态不加菜单栏（与定案截图一致）。
  - "帮助→开发者模式/日志级别"为设置窗外的菜单开关，维持即时生效，不收进草稿模型。
  - 3.3 按已满足收口：Git 路径已是选项窗内独立导航页（0101 产物），本批仅接入草稿管线，不再另做独立窗口。
  - 页脚第三钮文案：中文"确定"／英文 "OK"。

依据：docs/interaction-review-2026-12.md 第一、二、三、七章结构类条目；docs/decisions/0004-main-c-refactor-plan.md

## 目标、范围与验收条件

- 目标：在 0004 的 app_state 拆分（P1）与对话框栈（P2）落地后，以顺水推舟的方式重做三块结构性交互，避免在 5000 行 main.c 上逆结构硬改造成二次返工。
- 范围：
  - 1.1/1.3/1.5 欢迎页统一为独立欢迎窗口单一形态（IDEA 两阶段生命周期），删除主窗口内嵌欢迎覆盖层；新建/打开/克隆在欢迎窗内完成后才进主窗口；1.6 口径为闭环出口（欢迎态不加菜单栏，版式冻结）
  - 3.1/3.2/3.6 设置对话框语义定案（IDEA 草稿+确定/应用/取消，或 VSCode 全即时生效，实施前向用户确认二选一）；3.3 版本控制独立设置页；3.4 模型变更才重建 Agent 会话且先确认；3.5 离线降级保存标"未验证"；3.7 API key 输入遮蔽与共用环境风险提示；3.8/7.3 i18n 破口
  - 2.1–2.5 顶层菜单按功能域重排（文件/编辑/视图/运行/Git/工具/帮助），Git 独立顶层菜单（有仓库时启用），快捷键文案主修饰键跟随平台
  - 7.1 Agent 面板默认收起；7.2 模型切换确认
- 不含：0004 重构本身（另立任务记录）；4.x Git 异步化与冲突引导（另批评估）；5.4 运行目标配置。
- 验收条件：
  - 全量测试绿；0004 门禁④级别手工回归（黄金路径逐项对照基线）
  - 欢迎→新建/打开/取消的完整闭环不出现中间态主窗口闪烁与静默退出
  - 设置页任一改动在"取消"后可完整回退（若选 IDEA 模式）
  - 菜单动作与快捷键经 `perform_action` 单路径，双路径抽测 8 项一致
  - 简体中文与英文语言包下界面无硬编码残留

## 实施方案（2026-12-29 定稿，基于 HEAD 7e8b32a 现状调查）

现状核账（相对审查文档已修/已变，本批不再重复施工）：1.2 取消即留欢迎循环已随 0080 修；1.4 新建单文件快捷行已随 0104 删除；3.3 Git 已独立导航页；3.7 API key 遮蔽已实现（`main.c:5641` `.password=true`）；6.1 从磁盘重载已有；8.1 `create_from_page` 已走 `request_switch_workspace` 单入口。审查文档行号整体漂移，以本方案引用的现行行号为准。

六刀串行，每刀出口＝全量测试绿（基线 26 过 0 失败）＋独立提交组＋可回退；Windows 特有路径一律标"未测试"。

### S1 设置对话框 IDEA 草稿模型（3.1/3.2/3.6）

- `app_dlg` 新增 `ui_settings draft` ＋ `bool draft_dirty`；`open_options()`（main.c:2538）深拷贝 preferences（recent_folders 等运行时字段除外），现有 `dialog_compiler_root/dialog_kit_id/dialog_cc/dialog_cxx/dialog_cmake*/dialog_generator/dialog_git/dialog_model_*` 散草稿字段全部收编进 draft。
- 重绑控件：外观页（5216-5249）、编辑器页（5444-5511）、运行页（5512-5551）由"直写 preferences＋persist"改为"写 draft＋置 dirty"；编译器"浏览"（5263-5285）只写 `draft.compiler_root`，不 persist、不即时重扫；"重新检测"按 draft 预览扫描（结果进 `session.toolchains`，运行时态）。
- 页脚三钮：取消／应用／确定。`ui_save_settings` 校验段（ui_settings.c:522-541）提为 `fc_ui_validate(&draft)` 复用。取消＝丢弃 draft 零回写（含按 draft 重扫还原预览污染）；应用＝校验→diff 副作用→`preferences=draft`→`persist_preferences()` 一次，失败保持开窗；确定＝应用成功才关窗。
- 副作用按真实变更触发（替换 5746-5787）：语言/主题/soft_wrap（复位 `ui.wrap_view`）/工具链参数各自变化才动作；`models[]/default_model` 真实变更才 `fc_agent_destroy` 且先弹确认（对话框栈新增 `FC_DIALOG_AGENT_REBUILD`），取消确认则中止本次应用。
- 测试：`dialog_layout_test.c:98-100` 页脚断言改三钮；新增 `tests/options_draft_test.c`（内联 main.c 模式）覆盖取消回退、应用落盘、无变更不 destroy 不写盘、模型变更触发确认；`ui_settings_test` 补 `fc_ui_validate` 断言。
- 提交分组：draft 基建＋重绑 → 应用/取消/确定语义＋Agent 条件重建 → 测试与断言修正。

### S2 欢迎页 IDEA 两阶段生命周期（1.1/1.3/1.5/1.6）

- 删除主窗口内嵌欢迎分支（`ui.welcome_page`、draw_frame 6236-6246、`FC_ACTION_TOGGLE_WELCOME`）；欢迎态只存在于独立欢迎窗口（1100×720，项目/自定义版式冻结）。
- `fangcun_main` 重排为阶段循环：欢迎阶段（独立窗口）→ 工作区阶段（主窗口）；"打开上次项目"开关有效则跳过欢迎阶段直达工作区阶段（`startup_last_project` 时序护栏必须绿）。
- 新建向导、文件夹选择、克隆对话框全部在欢迎窗内完成，workspace 真正确定后才销毁欢迎窗、创建主窗——消除"中间态主窗口闪烁"；取消选择留在欢迎页，无选择关窗即退出（脏守卫沿用 0080）。
- "关闭文件夹"＝回欢迎阶段：销毁主窗口、落盘工作区状态、重入欢迎循环（对应 IDEA Close Project）。要求状态复位（agent/ui/dlg/session）走单入口。
- `welcome_choice` 静态变量拆除：欢迎窗内点击接线直接驱动对话框与 `open_workspace`/`request_switch_workspace`。
- 测试：`welcome_page_test` 版式断言不动（冻结守卫），宿主/接线断言随改；`startup_last_project_test`、`main_layout_test` 连带回归；手工回归冷启→新建/打开/关窗闭环。

### S3 顶层菜单重排（2.1–2.5）

- 目标结构：文件／编辑／视图／运行／Git／工具／帮助。
- 新增"编辑"菜单（撤销/重做/剪切/复制/粘贴/查找），先为编辑器右键菜单中直调 `cui_code_editor_exec` 等项（2677-2736）补 `fc_action` 枚举，再双入口共用。
- "工具"页 Git 五项（4637-4650）平移为独立 Git 顶层菜单，沿用 `is_repo` 禁用条件。
- 重复项归一：关标签/关全部只留一处；"显示输出/隐藏输出"合并为 `FC_ACTION_TOGGLE_OUTPUT` 单切换项；文件菜单补最近项目与另存为（如键表已有）。
- 文案平台化残留：`Ctrl PageUp/Down`（4628-4629）改走 `build_action_hints` 的 Cmd/Ctrl 分支。
- 旁路收编：工具栏输出钮 `.toggle=&bottom_visible`（4702）、左侧窄条四钮（2870-2899，含新增 `FC_ACTION_TOGGLE_AGENT`）改经 `perform_action`。
- 测试：`ui_settings_test:102-114` 键文案断言、`editor_context_menu_test`、`panel_close_id_test`；双路径抽测 8 项留痕。

### S4 Agent 面板＋i18n 破口（7.1/7.2/3.8/7.3）

- 默认收起：main.c:6036 `agent_panel_visible` 初值改 `false`（工作区状态覆盖逻辑保留）。
- 模型切换（3694-3703）先弹确认（复用 `FC_DIALOG_AGENT_REBUILD`），确认后重建并同步清 `agent_block_count`（现漏清）。
- i18n 收编：`"Chat"/"Agent"`（3675）、Git 页标签 `"Git"`（5715）、`"check start failed"`（5685）入键表；`C:\mingw64` 占位、keymap 名、`✓/✗` 符号判定为无需收编并留痕。

### S5 0005 R1 kit 选项页并入

- `fc_edition_probe`（现仅测试引用）接入工具链页：kit 卡片按 edition 清单显示捆绑组件与就绪态，含 gdb 无 libpython 哨兵。
- 退化门禁：删 `edition.json`＋`compilers/` 后工具链页行为与轻量版基线逐路径一致（0006 M3 出口）。
- 全部走 S1 草稿管线，不新增即时写点。

### S6 3.5 离线降级保存＋收尾回归

- 模型保存强校验链（5658-5688 → 每帧 6280-6297）在 `fc_agent_check_poll` 失败时增加"忽略校验仍保存"降级入口（写草稿、随应用落盘、列表行标警示）；断网场景 macOS 未模拟前标"未验证"。
- 3.7 按已实现收口，仅补共用环境风险提示口径。
- 收尾：全量回归＋0004 门禁④级手工对照＋zh/en 硬编码扫描＋0006 M3 出口勾账。

## 实施记录

### S1 设置对话框 IDEA 草稿模型（2026-12-29 完成）

- 草稿基建：`app_dlg` 新增 `ui_settings draft`／`draft_preview_rescan`／`options_pending_close`；`open_options()` 整表快照，外观／编辑器／运行／工具链／模型五页控件全部改绑草稿字段，原 `dialog_compiler_root/kit_id/cc/cxx/cmake/generator/git/models/model_count/default` 散字段删除（仅留下拉索引 `dialog_cmake_choice`）。
- 范围预检：`ui_settings.c` 的校验段提为公开 `ui_validate_settings()`，`ui_save_settings` 复用它，"应用"前对草稿预检。
- 提交管线（main.c）：`options_preview_rescan()` 按草稿目录预览扫描、只进运行时态并记污染；`options_commit()` 按真实 diff 触发副作用（语言／主题／缩放／字体／soft_wrap／kit 各自变化才动作），模型真实变更才 `fc_agent_destroy` 重建并清 block/sid/附件，回写后 `persist_preferences()` 一次；`options_apply()`＝校验→（模型变更且有活会话）弹 `FC_DIALOG_AGENT_REBUILD` 确认挂起→否则提交；`options_cancel()`＝丢弃草稿、按污染标记还原重扫、关窗零落盘。
- 页脚三钮：取消／应用／确定（`UI_COMPILER_OK`，zh"确定"／en "OK"，与决策口径一致）；确定＝应用成功才关窗。重建确认弹窗按 `UI_AGENT_REBUILD_TITLE/MSG` 渲染，"取消"＝中止本次应用、选项窗与草稿保留；新弹窗纳入快捷键抑制名单。
- 测试：新增 `tests/options_draft_test.c`（取消零回写／应用落盘／模型未变不碰 Agent 哨兵／校验失败零回写／模型变更确认挂起／确定关窗全链路）；`dialog_layout_test` 页脚断言改三钮口径；`startup_last_project_test` 外观页改按草稿语义驱动真实点击；`ui_settings_test` 补 `ui_validate_settings` 断言；`workspace_tabs_test` 散字段迁移。`.temp/run_tests2.sh` 用例清单纳入新测试。

### S2 欢迎页 IDEA 两阶段生命周期（2026-12-29 完成）

- 内嵌欢迎层删除：`app_ui.welcome_page` 字段、`draw_frame` 欢迎分支、`FC_ACTION_TOGGLE_WELCOME`（枚举与视图菜单项）、`UI_WELCOME_PAGE` 双语言键全部拆除；`welcome_choice` 静态变量及其 9 处写入点删除。
- 帧回调三分：`draw_shared_dialogs()`（两阶段共用弹层尾段，相对顺序维持 P3 分层约束）、`draw_welcome_frame()`（job_pump＋欢迎页本体＋共用弹层，无菜单栏/快捷键轮询）、`draw_frame()`（纯主界面）。
- `fangcun_main` 重排为阶段循环：`create_app_window()` 统一建窗配方（摆放/主题/字体/缩放/帧回调，快捷键仅挂主窗）；`run_welcome_window()` 以 `session.workspace` 落定为唯一出口（新建/打开/克隆/最近全部在欢迎窗内完成，取消对话框留在循环＝0080 口径）；`run_workspace_phase()` 返回 0 退出／1 回欢迎／-1 致命；"打开上次项目"与 `FC_SMOKE_WORKSPACE` 直达工作区阶段；回欢迎销毁主窗前 Win32 先 `ShowWindow(SW_HIDE)` 防黑缝（沿用重建路径做法）。
- "关闭文件夹"＝`close_folder()` 置 `session.back_to_welcome`，主循环帧后检测、销毁主窗、重入欢迎窗；状态复位仍走 `close_folder` 单入口。
- 测试适配（版式冻结断言未动）：`welcome_page_test` 帧泵整体切 `draw_welcome_frame`；`panel_close_id_test` 帧内加 `welcome_mode` 分发；`startup_last_project_test` 删 `welcome_page` 标志断言 3 行；`workspace_context_menu_test` 关闭文件夹后改断 `back_to_welcome`＋手动一帧欢迎回调验证标题。

### S3 顶层菜单重排（2026-12-29 完成）

- `draw_menubar` 重排为 文件／编辑／视图／运行／Git／工具／帮助 七个顶层菜单；"窗口"菜单删除（标签切换项并入视图），`UI_WINDOW_MENU`、`UI_EXECUTE_MENU` 两键拆除（未用键删除，非改值）。
- 新增"编辑"菜单：撤销/重做/剪切/复制/粘贴/粘贴为纯文本/全选/查找，全部经 `perform_action` 挂起 `ui.edit_cmd`/`ui.edit_find`、由 `draw_editor` 在编辑器 id 作用域内回投消费，与右键菜单同路径；撤销/重做禁用态取上一帧 `cui_code_editor_can_undo/redo` 快照（`ui.editor_can_undo/redo`）。新增 `FC_ACTION_EDIT_*` 八个枚举与 `FC_ACTION_TOGGLE_AGENT`。
- Git 六项自"工具"菜单平移为顶层，禁用/选中条件原样保留；"工具"只剩选项。
- 重复项归一：关标签/关全部仅存于文件菜单；"显示输出/隐藏输出"合并为运行菜单单切换项（`FC_ACTION_TOGGLE_OUTPUT`），`FC_ACTION_SHOW_OUTPUT/HIDE_OUTPUT` 死动作连同 perform_action 分支删除（`UI_SHOW_OUTPUT/UI_HIDE_OUTPUT` 键保留作动态标签）。
- 文件菜单补"最近打开"区：禁用表头＋空列表占位＋全路径直开（`open_workspace` 单入口）；菜单项无 tooltip 能力，故用全路径行保证可辨。**"另存为"未做**：键表无此键且方寸C 已定不支持另存为（功能边界），跳过留痕。
- 文案平台化：`Ctrl PageUp/Down` 改走 `build_action_hints` 主修饰键分支（`hint_tab_next/prev`）；键位同步改 `CUI_MOD_PRIMARY`（翻页组合无系统冲突；`Ctrl Tab` 因 Cmd+Tab 系统切换器保留 Ctrl）。
- 旁路收编：工具栏输出钮改帧内局部镜像 `toggle` 显示＋点击回投 `FC_ACTION_TOGGLE_OUTPUT`；左侧窄条四钮（项目面板/Git面板/Git历史/Agent）全部改经 `perform_action`。
- 双路径抽测 8 项留痕（菜单点击与键盘均汇入 `perform_action` 同一 `fc_action`，键盘侧由 `shortcuts_test` 断键→动作，菜单侧由 `menus_rework_test` 断点击→状态变化）：①新建C `Cmd N`↔文件→新建C文件 ②打开文件 `Cmd O`↔文件→打开文件 ③保存 `Cmd S`↔文件→保存 ④关标签 `Cmd W`↔文件→关闭标签 ⑤输出 `Cmd J`↔运行→显示/隐藏输出（兼工具栏钮） ⑥编译 `F9`↔运行→编译 ⑦构建运行 `F5`↔运行→构建并运行 ⑧下一标签 `Cmd Tab`/`Cmd PageDown`↔视图→下一标签。
- 新增 `tests/menus_rework_test.c`（A 顶层结构七菜单横排且"窗口"消失、B 编辑菜单条目与禁用项点击无效、C 全选→剪切→撤销全链路回投、D 查找标志、E 输出单切换项标签翻转、F Git 顶层禁用态、G 工具瘦身、H 视图承接标签切换与 Cmd 文案、I 文件最近项目区）；`shortcuts_test` 翻页两例行改 `CUI_MOD_PRIMARY`；`i18n_test`/`ui_settings_test` 的 `UI_EXECUTE_MENU`"执行"断言改 `UI_RUN_MENU`"运行"（前者补 en "Run"）。

### S4 Agent 面板＋i18n 破口（2026-12-30 完成）

- 7.1 默认收起：`fangcun_main` 初值 `agent_panel_visible` 改 `false`；工作区状态覆盖逻辑（`workspace_state` 的 `agentPanel` 字段）保留，已存可见态的旧工作区重开仍恢复展开。
- 7.2 模型切换确认：Agent 面板 `agent-model-pick` 选新模型时，有活会话（`agent != NULL`）不再即时重建，改挂 `dlg.agent_switch_pending = sel+1` 并复用 `FC_DIALOG_AGENT_REBUILD` 弹窗（新键 `UI_AGENT_SWITCH_MSG` 区分文案，标题共用）；确认＝`agent_switch_apply()`（销毁会话、切 `agent_model_sel`、清 `agent_block_count`——修原路径漏清、清 `agent_sid`），取消＝零改动；无活会话直接落地。`open_options()` 同步复位 pending 防跨窗残留。
- 3.8/7.3 i18n 收编：`"Chat"/"Agent"` 模式下拉 → `UI_AGENT_MODE_CHAT`（zh"对话"）/`UI_AGENT_MODE_AGENT`（zh 保留"Agent"，与既有 zh 口径一致）；选项 Git 页标签 `"Git"` → 复用 `UI_GIT_MENU`；模型可用性检查启动失败文案 `"check start failed"` → `UI_CHECK_START_FAILED`（zh"无法启动可用性检查"）。
- 判定不收编并留痕：工具链页 `C:\mingw64` 占位（路径示例，非文案）、keymap 名 `"Windows"/"macOS"/"Linux"`（专有名）、`✓/✗` 符号（无语言属性图形字符）。
- 新增 `tests/agent_switch_test.c`：真实 `fc_agent_start` 会话＋两轮 `pick_model` 点击，断言弹确认、取消零改动、确认后销毁＋清块＋切模型、无会话直落。选择器点击对残留弹层态做了最靠下同名节点匹配与开合重试（确认弹窗打断收起动画所致）。

### S5 0005 R1 kit 选项页并入（2026-12-30 完成）

- 清单 schema 对齐实发：R0 的 `fc_edition_probe` 按设想字段（`bundle/minKernel/files[]`）解析，与 `tools/package_win_full.sh` 实写结构不符。本次以实发为准重写解析层（`src/edition.h`／`src/edition.c`）：顶层 `edition/platform/abi/version/kernel_min/built_at`＋`kits[]{id,root,abi,libc_flavor,version,source_zip_sha256,has{tool:bool},gdb,gdb_note}`；`edition` 非 "full"、JSON 坏、kits 缺或全坏条目＝轻量形态（清零返回 0）；kit 条目缺 `id`/`root` 整条丢弃；顶层缺 `abi` 回落首个 kit。逐文件 sha256 不在本层（清单只带 `source_zip_sha256`），留待载荷校验层另行规划。
- kit 匹配 `fc_edition_match()`：清单 id（如 `winlibs-gcc-14.2.0-msvcrt-x86_64`）与 `fc_kit.id`（family|target|version）格式不同，按 `root` 目录末段比对，`/`与`\` 分隔符兼容、ASCII 大小写不敏感。
- 零 Python 哨兵 `fc_pe_libpython_imports()`：手工解析 PE（MZ→e_lfanew→COFF→可选头 magic 0x10b/0x20b→数据目录[1]导入表→节表 RVA→描述符 Name），导入 DLL 名含 "libpython" 子串返回 1（误打包，Win7 必挂），干净 0，非 PE／读不了 -1；Windows 下 `_wfopen` 宽字符开路。0005 §六口径。
- 接线（`src/main.c`）：`app_dlg` 新增只读缓存 `edition/edition_matched/edition_gdb_py`，由 `options_probe_edition()` 在 `open_options()` 与 `options_preview_rescan()` 两处刷新；不进草稿、零写点，满足"全部走 S1 草稿管线"。`edition_matched` 记录命中的清单条目下标（-1＝探测表无对应 kit），哨兵仅对命中 kit 且其 `gdb` 路径非空时执行。
- 工具链页只读清单段：kit 卡区之后，`edition.present` 才渲染——每 kit 一行标题 `id · flavor · x64/x86`、版本横幅、组件行 `gcc✓ g++✓ … gdb✓/✗`、缺 gdb 说明（`gdb_note`）；探测表无对应目录＝红色"清单声明的载荷目录未找到"；命中且带 gdb＝按哨兵分色"导入表无 libpython，通过"／"导入 libpython，Windows 7 上不可用（误打包）"。轻量版（无 `edition.json`）整段不出现。
- i18n：新增 `UI_EDITION_TITLE/KIT_MISSING/GDB_CLEAN/GDB_PYTHON` 四键，键数 454→458。
- 测试：`tests/edition_test.c` 重写为实发同构清单全字段解析、缺文件/坏 JSON/非 full/kits 缺或空/坏条目、匹配大小写与分隔符、合成最小 PE 三分支（干净/含 LIBPYTHON3.9.DLL/ELF）；`tests/dialog_layout_test.c` 新增清单段内容矩阵（未命中缺目录／命中干净／命中误打包三措辞互斥、轻量版整段消失＝退化门禁）＋带清单工具链页四档窗口×两档缩放布局复核。
- 0006 M3 出口勾账（S5 落地后）：0083 六段全绿；退化门禁按 macOS 无头等价验证——无 `edition.json` 时 `fc_edition_probe` 返回 0、工具链页渲染路径与 S5 前基线逐节点一致（`dialog_layout_test` 基线用例原样通过＋off 态整段消失断言），清单缓存零写点由 `options_draft_test` 取消/应用全链路兜底。**Windows 完整版整包实机对照未测试**（本机无 Win 环境；现发完整版 `gdb:false`，哨兵出提示行而非通过态，待零 Python gdb 落入载荷后复验）。据此 0006 M3 出口中 0083 侧验收达成，Win 实机项挂遗留清单。

### S6 3.5 离线降级保存＋收尾回归（2026-12-30 完成）

- 3.5 降级保存链路：`app_dlg` 新增 `model_check_failed`；`fc_agent_check_poll` 失败分支在填错误文案同时置位（仅非取消失败），成功分支与降级路径统一走新抽出的 `model_form_commit(a, unverified)`——写草稿、收起表单、复位失败态。表单行在"未通过校验且有失败态、校验未在跑"时出 `UI_MODEL_SAVE_IGNORE`（"忽略校验仍保存"）按钮，点击＝`model_form_commit(&state, true)`。
- unverified 持久化：`fc_model` 补 `bool unverified`（`ui_settings.h` 此前无 bool 用法，补 `<stdbool.h>`）；保存端仅 true 落键（旧文件天然无键＝false 回落，前向兼容）；加载端 `cJSON_IsTrue` 读取。列表行对 `unverified` 模型渲染 `UI_MODEL_UNVERIFIED`（"未验证"）红色徽标（`cui_text_ex` CUI_COLOR_DANGER 12pt）。
- 失败态复位点：`open_options()`、模型"编辑"/"添加"入口、表单"取消"、新一轮校验启动共四处，防跨表单残留。
- 3.7 收口：`UI_AGENT_KEY_HINT` 值改（键允许变更，非插键）——补"共用电脑上同机其他账户仍可读取，建议只用临时或低权限密钥"风险提示；en 同步。
- 收尾回归：zh/en 硬编码扫描——`cui_text/button/label/muted` 与 `.placeholder/.tooltip/.title/.description` 全量 grep，main.c 无裸文案字面量；其余命中为注释、语言自称（i18n.c "简体中文"）、品牌串（"方寸C/C++"/"Fangcun C/C++"，AGENTS.md 定名）、模板内容（single_file.c markdown）、gitignore 注释（workspace_state.c），及 S4 已留痕不收录的技术示例占位（路径示例、gcc/cmake、编译参数、"200000"）——无新增违规。
- 0004 门禁④对照：全量套件绿另记；8 动作菜单/快捷键双路径抽测已随 S3 留痕；S6 改动全部落在选项窗模型页内部（表单＋列表行），不触菜单与布局拖拽，拖拽分屏基线不受本批影响。
- 0006 M3 出口勾账（如实）：0083 验收除 S5 外全绿；S5（kit 选项页并入＋就绪探测哨兵）待用户决策未开工，故 **M3 出口未达**——退化门禁（删 `edition.json`＋`compilers/` 对照轻量版基线）依赖 S5 实施，本批不勾。`fc_edition_probe` 与 kit gdb 位已在库层存在（M2 R0/R3 产物），仅未接选项页。（2026-12-30 S5 落地后更新见 S5 段，本条为 S6 收尾时点的如实记录。）
- 新增 `tests/model_degrade_test.c`：无头点击注入走完整链路——摆失败态→点降级钮（草稿带位/表单收起/失败态复位）→列表徽标渲染→应用提交（prefs 带位）→落盘重载保真→旧式无键文件回落 false→校验通过路径 `unverified=false`。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c（P1/P2 后形态） | 欢迎页、设置、菜单重做 | S1–S6 已落地（各见专属行） |
| src/shortcuts.h | 删 `FC_ACTION_TOGGLE_WELCOME` 枚举项 | 已验证（无键表持久化，索引不残留） |
| src/i18n_keys.inl / i18n_en.c | 删 `UI_WELCOME_PAGE` 键（zh 随 inl 同源） | 已验证（i18n_test 双表一致性） |
| src/ui_settings.c/.h | `ui_validate_settings()` 预检提为公开 API | 已验证（ui_settings_test 断言） |
| src/i18n_keys.inl / i18n_en.c | 重建确认标题/文案、校验失败提示、页脚"确定"键 | 已验证（zh/en 双键） |
| tests/options_draft_test.c | S1 草稿管线回归 | 绿 |
| tests/dialog_layout_test.c | 页脚断言改三钮口径 | 绿 |
| tests/startup_last_project_test.c | 外观页改按草稿语义点击断言 | 绿 |
| tests/ui_settings_test.c | 补 `ui_validate_settings` 用例 | 绿 |
| tests/workspace_tabs_test.c | 散草稿字段迁移至 draft | 绿 |
| .temp/run_tests2.sh | 用例清单纳入 options_draft_test | 已改（.temp 不入库） |
| src/main.c | S3：`draw_menubar` 七菜单重排、编辑菜单延后命令回投、Git 顶层化、输出单切换、最近项目区、窄条四钮与工具栏输出钮收编 | 已验证（套件） |
| src/shortcuts.h / shortcuts.c | S3：`FC_ACTION_EDIT_*`＋`FC_ACTION_TOGGLE_AGENT` 枚举；删 SHOW/HIDE 死动作；翻页键改主修饰键 | 已验证（shortcuts_test） |
| src/i18n_keys.inl / i18n_en.c | S3：删 `UI_EXECUTE_MENU`/`UI_WINDOW_MENU`，追加 `UI_EDIT_MENU`/`UI_RUN_MENU`/`UI_GIT_MENU` | 已验证（i18n_test） |
| tests/menus_rework_test.c | S3 菜单重排无头回归（九段） | 绿 |
| tests/shortcuts_test.c / i18n_test.c / ui_settings_test.c | S3 断言适配 | 绿 |
| src/main.c | S4：面板默认收起、模型切换确认流＋`agent_switch_apply` 漏清修复、三处硬编码收编 | 已验证（套件＋截图） |
| src/i18n_keys.inl / i18n_en.c | S4：追加 `UI_AGENT_MODE_CHAT/AGENT`、`UI_CHECK_START_FAILED`、`UI_AGENT_SWITCH_MSG` | 已验证（i18n_test） |
| tests/agent_switch_test.c | S4 切换确认回归 | 绿 |
| src/main.c | S6：`model_check_failed` 失败态、`model_form_commit()` 统一提交、降级钮、列表"未验证"徽标、四处复位点 | 已验证（套件＋无头点击） |
| src/ui_settings.h / ui_settings.c | S6：`fc_model.unverified` 字段＋序列化（仅 true 落键）＋`<stdbool.h>` | 已验证（落盘重载与旧文件回落断言） |
| src/i18n_keys.inl / i18n_en.c | S6：追加 `UI_MODEL_SAVE_IGNORE`/`UI_MODEL_UNVERIFIED`；改值 `UI_AGENT_KEY_HINT`（3.7 风险提示） | 已验证（i18n_test） |
| tests/model_degrade_test.c | S6 降级保存全链路回归 | 绿 |
| src/edition.h / edition.c | S5：`fc_edition_probe` 对齐实发清单 schema、`fc_edition_match` 目录末段匹配、`fc_pe_libpython_imports` 零 Python 哨兵 | 已验证（edition_test 全分支） |
| src/main.c | S5：`options_probe_edition()` 只读缓存（开窗/重扫两处刷新）、工具链页捆绑载荷清单段 | 已验证（dialog_layout_test 内容矩阵＋布局） |
| src/i18n_keys.inl / i18n_en.c | S5：追加 `UI_EDITION_TITLE/KIT_MISSING/GDB_CLEAN/GDB_PYTHON`（键数 458） | 已验证（i18n_test） |
| tests/edition_test.c | S5 清单解析/匹配/PE 哨兵纯逻辑回归 | 绿 |
| tests/dialog_layout_test.c | S5 清单段四态渲染＋带清单布局复核 | 绿 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| S1 取消完整回退（草稿改动不落盘） | macOS 无头：`options_draft_test` 断言 prefs 与设置文件不变 | 通过 | `build/t_options_draft_test` PASS |
| S1 应用＝校验→回写→落盘一次、不关窗 | 同上（tab/generator 改动＋哨兵指针不碰） | 通过 | 同上 |
| S1 确定＝应用成功才关窗 | 同上（无改动确定、模型变更确认后确定两路径） | 通过 | 同上 |
| 模型真实变更先弹确认再重建 Agent | 同上（确认挂起→取消保留草稿；无会话直接提交） | 通过 | 同上 |
| 校验失败保持开窗零回写 | 同上（tab_size 越界） | 通过 | 同上 |
| 页脚三钮在四种窗口×两档缩放可见 | `dialog_layout_test` 三钮断言 | 通过 | 套件 PASS |
| 外观页开关随"应用/确定"生效 | `startup_last_project_test` 真实鼠标点击链路 | 通过 | 套件 PASS |
| `ui_validate_settings` 口径与保存一致 | `ui_settings_test` 新增越界/model 断言 | 通过 | 套件 PASS |
| S2 冷启动停独立欢迎窗、无菜单栏 | macOS 实机 `CUI_SCREENSHOT` 冒烟（临时 HOME） | 通过 | `/tmp/fc_s2_welcome.png`：1100×720 欢迎版式 |
| S2 关闭文件夹回欢迎窗（闭环出口） | macOS 实机 `FC_SMOKE_WORKSPACE`＋`FC_SMOKE_CLOSE_FOLDER` 截图冒烟 | 通过 | `/tmp/fc_s2_backwelcome.png`：回欢迎窗且最近列表含刚关闭目录 |
| S2 直达工作区阶段主窗无欢迎残留 | macOS 实机 `FC_SMOKE_WORKSPACE` 截图冒烟 | 通过 | `/tmp/fc_s2_main.png`：菜单栏/工具条/状态栏齐全 |
| S2 欢迎窗内最近行点击开工作区 | `panel_close_id_test` `welcome_mode` 帧真实点击 | 通过 | 套件 PASS |
| S2 关闭文件夹→回欢迎请求接线 | `workspace_context_menu_test` 右键菜单真实链路 | 通过 | 套件 PASS |
| S2 欢迎页版式冻结守卫 | `welcome_page_test` 全量几何断言原样通过 | 通过 | 套件 PASS |
| 全量回归无夹带 | `zsh .temp/run_tests2.sh`（macOS，2026-12-29，S2 后重跑） | 通过 | **27 过 0 失败** |
| S3 七顶层菜单结构与编辑菜单回投链路 | macOS 无头：`menus_rework_test` 九段真实鼠标点击注入 | 通过 | 套件 PASS |
| S3 菜单点击与快捷键双路径等价 8 项 | `shortcuts_test`（键→动作）＋`menus_rework_test`（菜单→状态）＋`perform_action` 单入口 | 通过 | 见 S3 实施记录留痕清单 |
| S3 主窗菜单栏实机截图 | macOS 应用内 `CUI_SCREENSHOT` 钩子（临时 HOME，英文界面） | 通过 | `/tmp/fc_s3_menubar.png`：File/Edit/View/Run/Git/Tools/Help 七项、无 Window |
| S3 系统级 `screencapture` 复验 | 本机屏幕锁定期间 `screencapture` 报 could not create image from display | 未执行（受阻） | 已由应用内截图替代；解锁后可补 |
| Windows 7/10/11 草稿管线与两阶段生命周期 | 无对应虚拟机环境 | 未测试 | 待 M0 验证线补 |
| Windows 7/10/11 菜单重排与翻页键位 | 无对应虚拟机环境 | 未测试 | 待 M0 验证线补 |
| S3 后全量回归无夹带 | `zsh .temp/run_tests2.sh`（macOS，2026-12-29，含新增 menus_rework_test） | 通过 | **28 过 0 失败** |
| S4 切换确认/取消/落地与漏清修复 | macOS 无头：`agent_switch_test` 真实会话＋鼠标点击注入 | 通过 | 套件 PASS |
| S4 面板默认收起（无存档工作区） | macOS 应用内 `CUI_SCREENSHOT` 冒烟（临时 HOME＋干净工作区） | 通过 | `/tmp/fc_s4_default.png`：无 Agent 面板、窄条底部图标在位 |
| S4 已存展开态工作区重开恢复（覆盖逻辑） | 本仓库带 `agentPanel=true` 存档重开截图 | 通过 | 首张 `/tmp/fc_s4_default.png` 覆盖前形态：面板恢复展开 |
| Windows 7/10/11 S4 各项 | 无对应虚拟机环境 | 未测试 | 待 M0 验证线补 |
| S4 后全量回归无夹带 | `zsh .temp/run_tests2.sh`（macOS，2026-12-30，含新增 agent_switch_test） | 通过 | **29 过 0 失败** |
| S6 降级保存全链路（点钮→草稿带位→徽标→应用落盘→重载保真→旧文件回落→通过路径不带位） | macOS 无头：`model_degrade_test` 真实鼠标点击注入＋断言 | 通过 | 套件 PASS |
| S6 断网真实场景 | macOS 未模拟真实断网（以检查失败态直接置位代替） | 未验证 | 待有网损环境补 |
| S6 降级保存 UI 实机截图 | 失败态需真实校验计时，截图钩子无法稳定摆拍；文案与徽标由无头文本断言覆盖 | 未执行（受阻） | 无头断言替代留痕 |
| S6 zh/en 硬编码扫描 | 全 `src/*.c` 界面控件与窗口属性字面量 grep 核类 | 通过 | 结论见 S6 实施记录（无新增违规） |
| S6 0004 门禁④对照 | 套件＋S3 双路径 8 项留痕＋改动面核对（仅选项窗模型页） | 通过 | 见 S6 实施记录 |
| Windows 7/10/11 S6 各项 | 无对应虚拟机环境 | 未测试 | 待 M0 验证线补 |
| S6 后全量回归无夹带 | `zsh .temp/run_tests2.sh`（macOS，2026-12-30，含新增 model_degrade_test；单实例脱离会话运行） | 通过 | **30 过 0 失败** |
| S5 清单解析／kit 匹配／PE 哨兵全分支 | macOS 无头：`edition_test`（缺文件/坏 JSON/非 full/kits 缺或空/坏条目/实发同构全字段/大小写与分隔符/合成 PE 三分支） | 通过 | 套件 PASS |
| S5 清单段四态渲染与退化门禁 | macOS 无头：`dialog_layout_test`（未命中缺目录／命中干净／命中误打包措辞互斥；无清单＝整段消失） | 通过 | 套件 PASS |
| S5 带清单工具链页布局约束 | 同上四档窗口×两档缩放×滚动兜底复核 | 通过 | 套件 PASS |
| S5 零新增写点（草稿管线不变） | `options_draft_test` 取消/应用/确定全链路照旧通过（edition 缓存不进草稿） | 通过 | 套件 PASS |
| S5 Windows 完整版整包实机对照（含删 `edition.json`＋`compilers/` 逐项比对） | 本机无 Windows 环境；且现发完整版 `gdb:false` 只出说明行 | 未测试 | 待 M0 验证线补；零 Python gdb 入包后复验哨兵通过态 |
| S5 后全量回归无夹带 | `zsh .temp/run_tests2.sh`（macOS，2026-12-30，含 edition_test 与扩展后的 dialog_layout_test；单实例脱离会话运行） | 通过 | **30 过 0 失败** |

## 遗留问题与下一步

- S1–S6 已全部落地，0083 六段完成；0006 M3 出口的 macOS 无头部分勾账（见 S5 实施记录），Windows 完整版整包实机对照（含删 `edition.json`＋`compilers/` 基线比对、零 Python gdb 入包后的哨兵通过态）仍挂 M0 验证线待补。"打开上次项目"直达主窗沿用现有设置开关，若用户要求无条件直达需另行确认并删除该开关。
- S2 手工闭环中"新建向导/克隆对话框在欢迎窗内点完进主窗"路径由无头测试覆盖接线、实机点击未逐项复验（版式冻结项除外）；发现新的即时生效旁路（S1 清单外），一并收编并在实施记录留痕。
- S3 已知边界：菜单项无 tooltip，最近项目以全路径行呈现；"另存为"因功能边界不做；编辑器撤销/重做禁用态取上一帧快照，首帧菜单若被立即点击可能偏差一帧（与右键菜单既有行为一致）。
- S3 的 `screencapture` 系统级截图在本机锁屏期间不可用，实机复验以应用内 `CUI_SCREENSHOT` 为准；中文界面菜单截图待屏幕可用时补。

## 外部参考（如适用）

- IDEA/VSCode 仅作为交互模式参考（设置对话框语义、菜单组织），不复制代码与文案，遵守 AGENTS.md 第四节。
