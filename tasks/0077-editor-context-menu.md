# 任务：代码编辑器右键菜单

状态：已实现（macOS headless 验证通过），待用户目视确认与提交

## 目标、范围与验收条件

- 目标：在代码编辑区支持右键上下文菜单（方案三），内容为编辑核心操作：撤销／重做／剪切／复制／粘贴／全选，加分隔的查找与软换行开关；观感与文件树右键菜单一致（`cui_context_menu_begin` + `cui_menu_item_ex`）。
- 范围：
  - vendored CUI 三处本地补丁：
    1. `cui_code_editor_ex_body` 末尾：右键命中行区时把 `ui->last_id` 锚到行节点 `f.lid`，使标准 `cui_context_menu_begin`（要求 `ui->hot == last_id`）可直接在编辑器后使用；
    2. 新增公开 API `cui_code_editor_exec(ui, id, cmd)`（pending 命令通道，模式同 `cui_code_editor_select`），在 `cui__edf_requests` 内复用键盘同款实现执行撤销／重做／剪切／复制／粘贴／全选（剪贴板走 `ui->platform`，无选区时复制整行，与 Ctrl+C 行为一致）；
    3. 新增 `cui_code_editor_can_undo/can_redo(ui, id)` 查询，用于菜单项禁用态。
  - `src/main.c`：`draw_editor` 在 tab id 作用域内、编辑器调用后新增 `editor_context_menu()`；软换行项复用 `UI_SOFT_WRAP_LABEL` 与 `state.wrap_view` 切换逻辑；查找项用既有 `cui_code_editor_find(ui, "source", "")` 打开查找条。
  - i18n：新增 `UI_CTX_UNDO/REDO/CUT/COPY/PASTE/SELECT_ALL/FIND` 七个键（zh＋en）。
  - 不包含：粘贴为纯文本的二次处理、右键选择单词/行语义、Go to line 菜单项（无导出 API）、剪贴板跨标签共享。
- 验收条件：
  - macOS 构建通过、无新告警；全量回归（含新 `editor_context_menu_test`）PASS。
  - 右键文本区弹出菜单且锚定鼠标位置；菜单项动作与键盘等价（撤销/重做/剪切/复制/粘贴/全选/查找/软换行）。
  - 无历史时撤销/重做项为禁用态；切换标签或点空白处菜单关闭且不残留。
  - Windows 7/10/11 无环境，标注未测试。

## 实施记录

- （计划）先补 CUI，再 i18n，再 main.c，最后 headless 测试。
- 关键事实：`cui__ed_state` 以 `cui_make_id(id_str) ^ CUI__ED_SALT` 存取，`cui__edf_requests` 每帧处理 pending；编辑器行区交互节点 id 为 `f.lid`，`cui__interact` 悬停后 `ui->hot == f.lid`，但 `cui_code_editor` 收尾把 `ui->last_id` 置为外框 `f.id`（23618），这是标准右键菜单此前接不上的原因。
- CUI 补丁实际落为四处：①`cui_code_editor_result` 新增 `context_menu` 标志，右键命中正文（非行号槽/滚动条）时把 `ui->last_id` 锚到 `f.lid`，并把光标挪到点击处（选区内点击保留选区，VSCode 语义）；②`cui_code_editor_exec` 走 `pend_cmd` 通道，`cui__edf_requests` 内复用键盘路径执行六命令（无选区复制/剪切整行，剪贴板走 `ui->platform`）；③`cui_code_editor_can_undo/can_redo` 查询历史状态；④`cui__popup_begin` 的 `at_mouse` 弹窗不再继承锚点宽度作为 `min_w`——否则锚到编辑器时菜单会被拉成约一个编辑区宽（headless 实测 1152px 宽、条目偏移到 (82,307)，点击不命中即此因）。
- main.c 踩坑修正：`cui__popup_begin` 会 `cui_push_id_int(pid)` 再压一层 id 作用域，菜单体内调用 `cui_code_editor_exec/can_undo("source")` 解析到的是弹窗作用域下的另一个状态实例，命令永远投不中。改为：`can_undo/can_redo` 在 `cui_context_menu_begin` 之前（编辑器同作用域）读取，点击项只记 `cmd`，在 `cui_context_menu_end` 之后回投。
- 测试要点：条目点击后弹窗走退出弹簧动画，须再等约 15 帧才能断言菜单节点消失；条目 rect 也须等浮层动画落位后再取。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | `cui_editor_cmd` 枚举、三个新 API 声明、`context_menu` 结果字段 | 已验证（macOS headless） |
| `third_party/cui/cui.c` | 锚点与光标落位、pending 命令、can_undo/redo、at_mouse 弹窗宽度补丁 | 已验证（macOS headless） |
| `third_party/cui/README.md` | 补丁记录与新 SHA-256（cui.c `14c6177e…`，cui.h `908145df…`） | 已更新 |
| `src/i18n_keys.inl` / `src/i18n_en.c` | 右键菜单七个键（zh＋en） | 已验证（i18n_test PASS） |
| `src/main.c` | `editor_context_menu()` 与 `draw_editor` 接线（作用域安全写法） | 已验证（macOS headless） |
| `tests/editor_context_menu_test.c` | 右键弹出、全选回投、禁用撤销、行号槽/区外抑制 | PASS |
| `tasks/0077-editor-context-menu.md` | 本记录 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建 | `make -j8` | 通过 | 仅既有 4 条 CUI macOS 补丁告警，无新告警 |
| 新回归测试 | `tests/editor_context_menu_test.c`（headless，1200×780） | PASS | 弹出七项且纵向排列；全选后 anchor=0/cursor=len；选区内右键保留选区；无历史时撤销禁用且点击无效；行号槽与编辑区外右键不弹 |
| 全量回归 | `zsh .temp/run_tests2.sh`＋i18n/ui_settings 单独带 `build/cui.o` 链接 | 17/17 PASS | 脚本 15 PASS（2 FAIL 为脚本不链 cui.o 的已知限制）；`i18n_test`、`ui_settings_test` 单独链接后均 PASS |
| 实际右键体验 | 启动方寸C 操作 | 未执行 | 待用户目视确认（弹出位置、条目图标/快捷键提示、深浅色主题观感） |
| Windows 7/10/11 | — | 未测试 | 无对应环境 |

## 遗留问题与下一步

- 用户目视确认右键菜单实际交互与观感后，方可视为方案三完成。
- 粘贴一项目前按纯文本插入（kind 3），未做缩进智能处理；`Ctrl+Shift+V` 类“粘贴为纯文本”未提供独立项，均不在本次范围。
- Windows 端剪贴板行为（`ui->platform.set_clipboard/get_clipboard`）未在目标系统验证，标注未测试。

## 交付与提交

- `91b2492` feat(cui)：编辑器右键菜单补丁与命令回投通道（cui.c／cui.h／README）。
- `d122a07` feat(ui)：代码编辑区新增右键上下文菜单（main.c／i18n 两文件／新测试）。
- `353ae08` docs(tasks)：本记录。
- 推送 `4fae834..353ae08`（main，快进）：
  - origin（GitHub hanqee/fangcun）：成功，tip `353ae08`；
  - gitee（Gitee azureroots/fangcun）：首次推送因网络缓慢 10 分钟被中断，重试返回 Everything up-to-date，tip `353ae08`；
  - gitcode（GitCode azureroots/fangcun）：成功，Git Hooks `[PASSED]`，tip `353ae08`。
- 三远端 `git ls-remote refs/heads/main` 核对一致（`353ae08`）。
