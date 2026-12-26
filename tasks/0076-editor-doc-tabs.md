# 任务：编辑区文档标签页（标签与编辑器融合）

状态：进行中（待用户目视确认）

## 目标、范围与验收条件

- 目标：代码编辑区与上方文件标题合二为一，形成 Eclipse/IDEA/VSCode 式文档标签页：选中标签与编辑器内容无缝相接，未保存以圆点表示，悬停变为关闭按钮，支持中键关闭与拖拽重排。
- 范围：
  - vendored CUI 两处本地补丁：`cui_doc_tabs_opts` 新增 `square_corners`（标签直角，延续 0069 观感）；`cui_code_editor_opts` 新增 `join_tabs`（编辑器底色改 `SURFACE`、去外框，与标签条融合）。
  - `src/main.c`：`editor-tabs` 行由自绘按钮条改为 `cui_doc_tabs`；删除标签条与编辑器之间的分隔线；Markdown 预览切换由文字按钮改为标签条右侧的眼睛图标按钮；编辑器传 `.join_tabs = true`。
  - 标签身份：`title = "<显示名>##<tab id>"`，同名文件与未保存标签互不串扰；`dirty` 走组件圆点，不再拼 " *"。
  - 结果处理：选中经 `&state.active` 直接生效；`move_from/move_to` 重排 `state.tabs` 并 `ws_persist`；`close` 走 `request_close`（脏标签仍弹确认）。
  - 不包含：编辑器右键菜单（方案三）；dockspace 停靠/拖出分屏。
- 验收条件：
  - macOS 构建通过、无新告警；16 项回归测试全部 PASS（含更新后的 `main_layout_test` 直角与融合断言）。
  - 界面观感：选中标签与编辑器之间无接缝、无分隔线；标签直角；dirty 圆点悬停变关闭；中键关闭、拖拽重排、溢出横向滚动可用；Ctrl+W/Ctrl+Tab 行为不变。
  - 浅色与深色主题下融合处颜色一致。

## 实施记录

- 2026-12-26：调查确认可复用 CUI v1.5.0 自带的 `cui_doc_tabs`（cui.h 文档标签组件，选中标签以 SURFACE 填充并与下方内容融合），无需自绘。`shortcuts` 保持默认 false：Ctrl+W／Ctrl+Tab 仍由 `fc_shortcut_poll` 统一处理，避免双消费。
- 融合接缝处理：编辑器外框底色（`SURFACE_MUTED`／dark mix）与选中标签的 `SURFACE` 不一致且有 1px 边框，故加 `join_tabs` 本地补丁统一为 `SURFACE` 并去边框；标签直角经 `cui_doc_tabs_opts.square_corners` 补丁实现（`rad = CUI__R_ITEM(ui)` 处取 0），与 0069 的补丁模式一致。
- 重排落地：组件只报告 `move_from/move_to`，方寸侧用 `memmove` 移动指针数组；`*selected` 由组件跟随移动调整，随后 `ws_persist` 持久化标签顺序。
- 测试适配：`main_layout_test` 原按 `"<名称> *"` 按钮 id 断言直角，改为在 `"doc-tabs"` 作用域按 `"<名称>##<id>"` 求标签节点 id，断言四角为 0、编辑器节点 `border == 0` 且底色等于主题 `SURFACE`。
- CUI 补丁记录：`third_party/cui/README.md` 更新补丁清单与 patched SHA-256（cui.c、cui.h），引用本任务。
- 回归暴露的调用点坑：`cui_doc_tabs` 宏最后一参由 `CUI__OPTS` 展开为复合字面量，误传 `&(cui_doc_tabs_opts){ .square_corners = true }` 会把指针按位置初始化进第一个布尔字段 `shortcuts`（隐式转真），既没开直角又误启了组件快捷键。改为直接传 `.square_corners = true` 设计器，`main_layout_test` 断言随之通过。
- `md_preview_test` 适配：预览切换由文字按钮改为眼睛图标后，`UI_MD_PREVIEW` 文案只在预览面板标题出现，三处计数断言由 1/2/1 改为 0/1/0，并新增眼睛图标在位断言。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | `cui_doc_tabs_opts.square_corners`、`cui_code_editor_opts.join_tabs` 字段 | 已验证 |
| `third_party/cui/cui.c` | 两处补丁实现（doc tabs 半径、编辑器底色与边框） | 已验证 |
| `third_party/cui/README.md` | 补丁记录与 SHA-256 | 已更新 |
| `src/main.c` | `cui_doc_tabs` 标签条、去分隔线、眼睛图标预览钮、`join_tabs` | 已验证（回归）／待目视 |
| `tests/main_layout_test.c` | 直角断言迁移至 doc tabs 并新增融合断言 | 已验证 |
| `tests/md_preview_test.c` | 预览切换改眼睛图标后的文案计数与图标在位断言 | 已验证 |
| `tasks/0076-editor-doc-tabs.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建 | `make`（本机 macOS x86_64 / clang 17） | 通过 | 仅既有 4 条 CUI macOS 补丁告警，无新增告警，链接成功 |
| 回归测试 | `zsh .temp/run_tests2.sh`（14 项）+ i18n_test／ui_settings_test 单独链接 `build/cui.o` 运行（2 项） | 通过 | 16/16 PASS |
| 标签交互（选中/关闭/重排/中键） | 启动方寸C 实际操作 | 未执行 | 待用户目视确认 |
| 融合无接缝（浅色+深色） | 启动方寸C 观察选中标签与编辑器衔接 | 未执行 | 待用户目视确认 |
| Windows 7/10/11 | — | 未测试 | 无对应环境 |

## 交付与提交

- `b00b2a8` `feat(cui): 文档标签直角选项与编辑器融合标签条选项`（cui.c、cui.h、README）
- `cdb7b59` `feat(ui): 编辑区改为与编辑器融合的文档标签页`（main.c、main_layout_test、md_preview_test）
- 2026-12-26 三远端推送 `27ce6b9..cdb7b59`：origin（GitHub）、gitee、gitcode 均快进成功，无部分失败；本补记提交随后另行推送。

## 遗留问题与下一步

- 期间并行会话曾重置工作区：曾出现的 0077（编辑器右键菜单）与 0078（中文折行）改动已不在树中，本任务提交范围仅含 0076；此前"全部一起提交推送（含 0078）"的授权范围随之失效。
- 目视确认（标签交互、融合接缝、深浅主题）尚未执行；发现毛刺或深色不一致再迭代补丁。
- 标签高度固定 32px（CUI__DTAB_H），与旧按钮条约 30px 的行高略有差异，观察整体密度。
- 方案三（编辑器右键菜单）另开任务，与本任务的 CUI 补丁批次分开提交。
