# 任务：0114 “最近打开”子菜单键盘导航（Step 5 评估落地）

状态：已完成

依据：2026-12-30 Step 5 评估结论。菜单栏顶层与普通菜单项的键盘导航（Alt/F10、助记符、左右切换、UP/DOWN 移高亮、Enter 选中）CUI 已备，零开发；唯一断点是文件菜单“最近项目”嵌套子菜单（0106 悬停实现）：键盘高亮不触发展开（悬停信号 `cui_last_hovered` 只认鼠标 hot）、触发行上 Enter 走 menu_item 选中路径直接关菜单、子层是 popover（`menu=false`）不吃 UP/DOWN 键分发。本任务按评估方案 B 落地，与鼠标行为一比一。

## 目标与验收条件

1. **库补丁（popover 键分发＋配套 API，全部 opt-in）**：
   - `cui_popover_opts.menu`：开此开关的浮层获得与菜单体相同的 UP/DOWN 高亮循环分发（走既有 `cui__popup_begin` 的 `if (menu)` 分支）。
   - `cui_kbd_highlighted(ui, label)`：键高亮正落在该 label 条目上（本帧或前一帧记录；帧戳防跨开残留；`cui_menu_item_ex` 记录，排除鼠标 hover 清 keyboard 的情形）。
   - `cui_key_take`/`cui_key_post`：宿主侧键事件改道（清待决按下/补一个按下）。
   - `cui_popover_key_prime(ui, id)`：把具名 popover 的菜单 nav 置为首个条目键高亮。
2. **应用层（draw_menubar 文件菜单块）**：
   - 键高亮停留触发行达 2 帧（与鼠标 dwell 同阈值）→ 子层展开且同帧 prime；`recent_submenu_item` 的 inside 判定补键高亮通道（键盘导航期间子层续命）。
   - 子层打开期间：Enter 在触发行绘制前被 take（子层块内 post 回放给键高亮条目）；Esc/Left 收子层（关 "body" 槽，须在 FC_RECENT_SUBMENU_ID 作用域内解析，否则解析成幻影槽），父菜单保持打开。
3. **验收**：无头键注入测试（menus_rework_test J 段）覆盖——键高亮 dwell 展开并 prime 首项、Enter 定向子层首条（清空生效、菜单全收）、Esc 收子层而父菜单体在、帧戳防残留；全量回归 ≥34 PASS / 0 FAIL；`make CROSS=win` 双架构过；CUI 补丁台账与 SHA 同步。

## 明确不做

- Enter/Right 在触发行上的“立即展开”快捷键（评估时已降级为不做）。
- 子层内 LEFT/RIGHT 的进一步语义、菜单栏助记符文案调整。
- 其他 popover（右键菜单、select 等）开 `menu` 开关：仅本子层 opt-in。
- 实机键盘验证并入 Win7 VM 批次。
- 0106 既有 `cui_popover_close(FC_RECENT_SUBMENU_ID)` 字符串作用域问题：chosen 路径靠 `cui__close_all_popups` 兜底且为既有行为，本任务只修 0114 拦截自己的 close，不扩大改动面。

## 实施切分与结果

### ① 库补丁（third_party/cui/cui.h、cui.c）

- ctx 增字段 `fc_kbd_hl_label`/`fc_kbd_hl_frame`（帧戳）。
- `cui_popover_opts` 增 `bool menu`；`cui_popover_begin` 把它传给 `cui__popup_begin`（原传 false）。
- `cui_menu_item_ex` 在既有 0106 last_id 补丁后追加记录：`hl && nav->keyboard` 时写 label＋帧号（P2）。
- 公开 API 四件：`cui_kbd_highlighted`、`cui_key_take`、`cui_key_post`、`cui_popover_key_prime`（`cui_state(pid^0x4E4156)` 置 `highlight=0, keyboard=true`）。
- 台账 [third_party/cui/README.md](third_party/cui/README.md) 追加 0114 段并换算 Current patched SHA-256（cui.c `a1e4274a…`、cui.h `88dee4ad…`）。

### ② main.c 接线（src/main.c）

- 拦截块在触发行绘制前执行：Enter→take 记 pending；Esc/Left→take 并进 FC_RECENT_SUBMENU_ID 作用域关 "body" 槽。
- `on_trigger` 扩第三通道 `cui_kbd_highlighted(触发行)`；hold≥2 且该帧才置 open 时记 `kbd_opened`，`cui_popover_open("body")` 之后调 `cui_popover_key_prime("body")`（open 时 `cui__popup_set` 会把 nav 重置为无高亮非键盘态，prime 必须在 open 之后）。
- 子层块内 `took_enter` 先 post 回放再绘条目；`recent_submenu_item` 的 inside 判定加 `cui_kbd_highlighted(ui, label)`。

### ③ 无头测试（tests/menus_rework_test.c J 段）

J1 键盘 dwell 自动展开并 prime 首项；J2 子层出现于触发行右侧；J3 Enter 定向子层首条（recent 归零、菜单全收）；J4 Esc 收子层而父菜单在（有界等待浮层收起）；J5 重开父菜单不因残留帧戳自动展开；PASS 行扩键导航述词。

### 调试定位记录（三轮探针，均已移除）

1. `[sub]/[mi]` 探针证明：take/post 回放链路正常，但子层 nav `highlight=-1`、`keyboard=false`——根因 `cui__popup_set` 在关闭→打开转换时重置 nav（cui.c popup_set 段，库内 `cv_popup_trigger` 两处即此惯用法的宿主侧 prime）。→ 增 `cui_popover_key_prime`（P4），0114 方案在“应用无法访问私有 nav 类型”约束下的必要库扩展。
2. `[disp]` 探针证明：第 10 按把高亮移到触发行后，2 帧 dwell 自动开层并同帧 prime，slot 随即被子层首条占据、其余按键全由子层（topmost）消费——0114 功能在按设计工作，J1 断言错查瞬时 slot 标签。→ J1/J4 循环条件改为语义结果（子层首条键高亮＝已开层且 prime）。
3. 检出 Esc/Left 拦截的 `cui_popover_close(FC_RECENT_SUBMENU_ID)` 解析到作用域外幻影槽。→ 拦截内改 push 作用域＋"body"。

## 验证

- 单测：`zsh /tmp/fc_menutest.sh`（本地脚本；对象 = OBJS＋debug_ui_stub，不链 cui_link_stub）——PASS（测试文件 J 段全过：键 dwell 展开与 prime、Enter 定向子层、Esc 收层保父菜单、帧戳防残留）。
- CROSS=win 双架构：`make CROSS=win`（x86_64，默认）与 `make CROSS=win WINARCH=i686` 均通过、exe 链出（`build/win/fangcun.exe`、`build/win-i686/fangcun.exe`）。备注：中途一次后台构建误传 `WINARCH=x64`，Makefile 会原样拼工具名 `x64-w64-mingw32-clang`（合法值为 `x86_64`），`make | tail` 又掩掉非零退出码——这是调用错误，非构建缺陷；更正命令后 x64 通过。
- 全量回归：`zsh .temp/run_tests2.sh > /tmp/suite0114.log`——pass=34 fail=0，与基线持平（34/0）；menus_rework_test 在套件内随新 J 段一并通过。

## 遗留

- 实机键盘操作验证（Win7/10/11 真键盘 Alt/F10→方向键→Enter/Esc 全链路）并入 Win7 VM 批次，未测试。
- 子层条目 UP/DOWN 循环、触发行停留时长是键高亮 dwell 帧数（2 帧，同鼠标阈值），未做按住方向键连发的调速（库 UP/DOWN 分发每帧至多移一格，CUI 既有行为）。
- 0106 鼠像路径里 `cui_popover_close(FC_RECENT_SUBMENU_ID)` 以整串解析槽 id 的既有写法未一并翻修（chosen 路径有 `cui__close_all_popups` 兜底），如后续整理须单独评估。

## 提交

- `3b82750` feat(cui): 最近打开子菜单键盘导航四件套补丁（0114）——cui.c/cui.h/README.md
- `3e8ba2b` feat(main): 文件菜单最近打开子层接键盘通道（0114）——src/main.c
- `4013f87` test(menus): menus_rework_test 增 J 段键盘导航回归（0114）——tests/menus_rework_test.c
- `1688dff` docs(tasks): 0114 任务记录收口——tasks/0114-submenu-keyboard-nav.md
- 三远端推送（2026-12-31）：origin / gitee / gitcode 三端 `git push <remote> main` 均返回 `cab48ac..76592c0 main -> main`（gitcode 钩子检查 PASSED）；`git ls-remote` 三端 main 指针核对一致 `76592c0`。
