# 任务：工作区目录树迁移到 CUI 树表并启用拖拽移动

状态：已完成（macOS 验证通过；Windows 真机未测试）

## 目标、范围与验收条件

- 目标：工作区目录树支持拖拽——把文件（或文件夹）拖到另一个目录即完成磁盘移动。CUI 轻量树 `cui_tree_begin` 无内部拖拽能力，唯一带行拖拽的是 `cui_tree_table`，因此把工作区面板的目录树迁移到树表，并新增 `fc_ws_move` 完成跨目录移动。
- 范围：
  - `third_party/cui`：本地补丁为 `cui_grid_opts`/`cui_tree_table_opts` 增加 `bare` 选项（无粘性列头、无外框、无 "No rows" 占位），保持侧边栏内嵌树的观感；记录进 `third_party/cui/README.md`。
  - `src/workspace_files.*`：新增 `fc_ws_move(root, path, dest_dir, out_path, out_cap)`，POSIX `renameat` 跨父目录、Windows `MoveFileExW`（允许跨卷），沿用越界校验、符号链接不逃逸、同名冲突拒绝；同目录视为无操作成功。
  - `src/main.c`：`draw_folder` 立即模式逐帧枚举改为应用持有的 `cui_tree_node[]` 节点数组（惰性加载、噪音过滤、0060 排序与图标保留）；接线 `activated`（双击/Enter 打开文件或展开目录）、`expanded/collapsed/load` 事件、`can_drop` 仅允许目录的 `DROP_INSIDE` 落点、drop 后调用 `fc_ws_move` 并同步标签页路径／展开状态／Git 选择／`workspace.json`；右键菜单改用 `cui_tree_table_menu_begin`；`src/i18n_keys.inl`＋英文表新增移动完成与"移入自身"错误文案。
  - 交互变化：树行为向资源管理器/IDEA 靠拢——单击选中、双击或 Enter 打开文件、目录用箭头或双击展开折叠（旧轻量树是单击即打开、整行点击切换展开）；编辑器活动标签变化时树选中跟随。
- 不包含：从系统文件管理器拖入工作区（`cui_dropzone`/OS drop，另议）、拖到目录条目前后（BEFORE/AFTER，磁盘无此语义，can_drop 直接拒绝）、多选批量拖拽的体验优化（drop 事件天然携带选区，逐个移动但 UI 反馈不单独打磨）、Windows 真机验证。
- 验收条件：
  1. 树表显示与工作区磁盘内容一致：目录优先 a→z、普通文件、点文件末尾（0060 规则）；噪音过滤（0059 规则）；文件类型图标；懒展开的目录在展开后显示内容；空目录展开后不再显示箭头。
  2. 双击/Enter 打开文件生成标签；对 Git 仓库行为与旧版一致（打开、状态栏）。
  3. 右键菜单条目与原 `workspace_tree_menu` 等价：文件（打开/重命名/删除/复制绝对路径/复制相对路径/在文件管理器中显示）、目录（新建文件/新建文件夹/重命名/删除/复制路径×2/reveal/刷新）；右键不改变展开状态、不打开标签。
  4. 拖拽文件到目录行中部：磁盘完成移动，树刷新且目标目录展开可见，已打开标签的路径前缀重写（含脏标记保留）、Git 差异选择路径重写、`workspace.json` 落盘；状态栏提示完成。
  5. 拖拽拒绝：落点为文件或条目前后缘不产生 drop；拖到自身子目录提示专用错误且不移动；磁盘同名冲突提示已存在且不移动；工作区外路径（符号链接逃逸）在模块层被拒。
  6. 根行折叠/展开、刷新按钮（滚动回顶、清理失效目录）、关闭文件夹流程与旧版行为一致。
  7. `fc_ws_move` 模块测试（tests/workspace_files_test.c）覆盖：跨目录移动文件/目录、同目录无操作、冲突、移入自身子目录、越界符号链接、含空格与非 ASCII 名；macOS 通过。
  8. 真实帧测试（tests/workspace_context_menu_test.c + 新增 workspace_drag_test.c）覆盖：双击打开、双击展开/折叠、右键菜单各入口、拖拽成功与冲突/移入自身失败；全部 PASS。
  9. `make -j4` 与 `make CROSS=win -j4` 编译通过；既有 workspace 回归（context_menu、refresh、state_flow、files）与新测试通过；既有失败（single_file/log）状态不变并如实标注。

## 实施记录

- 2026-12-25：确认 CUI 轻量树无内部拖拽；`cui_tree_table`（cui.c:70217 起）具备 draggable 行、drop 事件、can_drop、悬停自动展开、拖拽幽灵与落点指示，但其底座数据网格固定渲染 40pt 粘性列头与外框（cui.c:35537 起），需要本地补丁提供无表头内嵌形态。
- 2026-12-25：设计确定——节点数组归应用所有（`MAX_TREE_NODES 4096`，路径按父链即时拼接不单独存储）；`a->folders[]` 仍是展开状态与 `workspace.json` 持久化的唯一来源；刷新按钮通过切换表 id（gen 交替）重置网格内部滚动/光标，替代旧的 `cui_scroll_to`；增量重建（create/rename/delete/drop）按旧光标与选中路径在新数组中还原位置。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h`、`third_party/cui/cui.c` | `bare` 网格/树表选项补丁 | macOS/交叉编译与帧测试通过 |
| `third_party/cui/README.md` | 补丁记录与 SHA-256 更新 | 已更新 |
| `src/workspace_files.h`、`src/workspace_files.c` | `fc_ws_move` | macOS 通过；Windows 仅交叉编译 |
| `src/main.c` | 树表迁移 + 拖拽接线 | macOS 帧测试通过；Windows 真机未测试 |
| `src/i18n_keys.inl`、`src/i18n_en.c` | 移动完成/移入自身文案 | i18n_test 通过 |
| `tests/workspace_files_test.c` | `fc_ws_move` 模块用例 | PASS |
| `tests/workspace_context_menu_test.c`、`tests/workspace_refresh_test.c`、`tests/workspace_drag_test.c` | 真实帧回归与新用例 | PASS |

## 验证结果

- 2026-12-25，macOS Intel（darwin 24.6.0，clang，`make -j4`）：构建通过，无新增警告（仅 CUI 既有 3 条与 `src/main.c` 既有 `-Wmissing-braces`）。
- 2026-12-25，`make CROSS=win -j4`（llvm-mingw，自研 agent 后端）：交叉编译链接通过，同样仅既有警告。Windows 真机运行未测试。
- 测试全部 PASS（2026-12-25 本机重编重跑）：
  - `workspace_files_test`：新增移动段共 14 个场景断言——跨目录移动（含空格与中文文件名、内容完好）、同目录无操作、目标同名冲突且不覆盖、目录连同嵌套内容移动、移入自身/自身子目录拒绝、逃逸符号链接源拒绝、目标越界拒绝、移动根拒绝、源不存在 FC_IO。
  - `workspace_drag_test`（新增，真实 CUI 帧）：拖文件到折叠目录行中部——磁盘移动、标签路径重写且脏标记保留、目标目录自动展开、树重建、`UI_WS_MOVE_DONE` 消息；拖到同名冲突目录——`UI_WS_ERR_EXISTS` 且两侧原样；拖到文件行与目录行上缘 BEFORE——can_drop 拒绝、无任何移动；合成 drop 事件验证目录移入自身子目录报 `UI_WS_ERR_INTO_SELF`（可见子孙由 CUI 树自行拦截）与非法落点忽略。
  - `workspace_context_menu_test`（更新）：树表语义下双击打开/展开、右键不改变展开与选中、创建/重命名/删除/刷新/根折叠/关闭文件夹全部照旧通过；磁盘侧写入后需显式 `refresh_workspace` 的既有断言路径已按新交互调整。
  - `workspace_refresh_test`（更新）：刷新按钮经 `ws_tree_gen` 交替表 id 重置滚动（`CUI__GRID_SCROLL` 状态断言）、清理失效目录、保留展开状态；`fresh.c` 可见性断言改为树模型层（网格行虚拟化后不再保证绘制全部行）。
  - 回归通过：`workspace_state_flow_test`、`workspace_tabs_test`、`main_layout_test`、`md_preview_test`、`dialog_layout_test`、`panel_close_id_test`、`startup_last_project_test`、`statusbar_gitlog_test`、`agent_patch_test`、`menu_dialog_close_test`、`editor_wrap_test`、`cjk_editor_width_test`、`i18n_test`、`workspace_state_test`、`project_test`、`git_status_parse_test`、`shortcuts_test`、`toolchain_test`、`process_env_test`、`font_support_test 1`、`log_test`、`ui_settings_test`（临时 HOME＋独立目录）、`agent_test`、`agent_img_test`（self 后端单独链接）。
- 手工可视化检查（侧栏内嵌无表头观感、拖拽幽灵/落点指示实机效果）：未执行，待真机确认。

## 提交记录

- 2026-12-25 本地提交五组，未推送远端：
  - `920cace` feat(cui): 网格与树表新增 bare 内嵌渲染选项
  - `e388136` feat(workspace): 文件操作层新增 fc_ws_move 跨目录移动
  - `71cceed` feat(workspace): 目录树迁移到 CUI 树表并启用拖拽移动
  - `cd67e8f` test(workspace): 新增拖拽移动测试并适配树表交互回归
  - `455527c` docs(tasks): 新增 0074 工作区树表拖拽任务记录与验证结果

## 遗留问题与下一步

- Windows 真机未测试；仅交叉编译验证。
- POSIX 跨卷移动返回失败（EXDEV→FC_IO），不做复制回退；Windows 允许跨卷（MOVEFILE_COPY_ALLOWED）。

## 外部参考（如适用）

- CUI v1.5.0（vendored）`cui_tree_table` 行拖拽机制：仅作依赖能力核对，未复制外部代码。
- 交互语义参考 IntelliJ IDEA / Windows 资源管理器项目树（单击选中、双击打开、拖入目录即移动）：仅研究行为，不逐像素复刻。
