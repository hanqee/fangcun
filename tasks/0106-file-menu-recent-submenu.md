# 任务：文件菜单"最近打开"改为子菜单并补清空入口

状态：已完成（验收条件经 macOS 无头回归验证，Windows 未测试）

## 目标、范围与验收条件

- 目标：主窗口"文件"菜单里，最近目录不再与"最近打开"表头同级平铺（条目一多就把"退出"挤出可视区），改为悬停展开的子菜单；子菜单首项为"清空打开记录"，其后才是最近目录。
- 范围：`src/main.c` 的 `draw_menubar` 文件菜单段、`src/i18n_keys.inl`/`src/i18n_en.c` 新增一个文案键、`tests/menus_rework_test.c` 段 I 改写。
- 不改：欢迎页最近项目列表、`ui_settings` 的持久化格式与去重逻辑、其他顶层菜单。
- 验收条件：
  1. 展开"文件"菜单后，主菜单体内只有"最近打开"一行（可交互），最近路径不出现在主菜单体中。
  2. 悬停"最近打开"后子菜单出现在其右侧，首项是"清空打开记录"，其后按最新在前列出最近目录。
  3. 点子菜单里的目录仍走 `open_workspace` 单入口，行为与改动前一致。
  4. 点"清空打开记录"后 `recent_count` 归零并落盘（`preferences_ready` 时经 `persist_preferences`）。
  5. "退出"始终紧跟在"最近打开"之后可见，不再被最近条目挤出。

## 实施记录

- 2026-12-30：确认 CUI 1.5.0 无原生子菜单 API（`cui_menu_item_ex` 只有点击态），但 `cui__popup_begin` 支持浮层套浮层：子浮层锚定父菜单体内的条目即可。用公开 API 组合实现——`cui_menu_item` 作触发行（父项不再 `disabled`），`cui_popover_begin` 以 `CUI_PLACE_RIGHT_START` 锚定展开子菜单，`cui_state` 存悬停计数与展开标志（悬停 2 帧才展开，避免扫过即弹）。子浮层只在父菜单体内构建；子浮层内的悬停经 `left_frame` 延迟 2 帧收起，指针离开触发行但仍在子层时不关闭。
- 2026-12-30：CUI 本地补丁一处——`cui_menu_item_ex` 尾部补 `ui->last_id = id; ui->last_node = i;`，否则 `cui_last_hovered()` 对菜单条目恒为假（原实现只更新到 `cui__interact`，条目不是"最近组件"）。
- 2026-12-30：父菜单收起（点条目/Esc/点空白）后的状态回写，最终用子浮层槽自身的可见态：在菜单体顶部以 `cui_push_id(ui, FC_RECENT_SUBMENU_ID)` 作用域查 `cui_popover_is_open(ui, "body")`，为假即清 `open/hold/left_frame`。曾按 `cui_menu_bar_menu_begin` 的 `pid = tid ^ 0x3E40B4u` 用 `cui_last_id()` 反推父浮层 id，但菜单体在收起动画尾帧仍会重建、且 id 作用域随交互计数漂移，实测该判定在悬停期恒为"已收起"，导致子菜单逐帧闪烁，故弃用。
- 2026-12-30：`sub` 指针在菜单体顶部一次取得并传入 `draw_recent_submenu`，不在子浮层作用域内重复 `cui_state`——CUI 的 `cui_make_id` 依赖当前 id 作用域，跨作用域查同名条目会落到不同状态槽。
- 2026-12-30：条目点击后除关闭子浮层外，同步清内部态；"清空打开记录"走 `recent_count = 0` + `persist_preferences` + `welcome_refresh_branches`，目录条目仍走 `open_workspace` 单入口。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 文件菜单最近打开区改为子菜单＋清空首项 | 无头回归通过（macOS） |
| `src/i18n_keys.inl` / `src/i18n_en.c` | 新增 `UI_CLEAR_RECENT`（清空打开记录） | 无头回归通过（macOS） |
| `third_party/cui/cui.c` | Fangcun 补丁：`cui_menu_item_ex` 记录 `last_id`/`last_node` | 无头回归通过（macOS） |
| `tests/menus_rework_test.c` | 段 I 改为子菜单结构、顺序、清空与父菜单体不含路径的断言 | 已跑通（macOS） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 子菜单结构与顺序 | macOS 无头帧测试 `menus_rework_test` 段 I（1200×780，`-O2` 内联 cui.c） | 通过 | 断言主菜单体不含路径、子层在触发行右侧、首项为清空记录、最新在前 |
| 清空生效与落盘 | 同上（点"清空打开记录"后 `recent_count` 归零断言） | 通过 | `tests/menus_rework_test.c` 段 I |
| 目录条目开工作区 | 同上（条目点击后子菜单随主菜单收起、重开不自动弹） | 通过 | 段 I 末组断言（空列表只剩占位＋清空项恒为首项） |
| "退出"紧跟触发行 | 同上（`UI_EXIT.y > 触发行.y` 且无条目挤出） | 通过 | 段 I 首组断言 |
| 全量回归不劣化 | `zsh .temp/run_tests2.sh`（macOS，31 用例） | 通过 | `pass=31 fail=0` |
| Windows 7/10/11 实机 | 无对应环境 | 未测试 | — |

## 遗留问题与下一步

- 子菜单为悬停展开，键盘导航（方向键进入子菜单）未实现，CUI 菜单导航本身不支持子层级；如需再评估。
- 实机截图核对未在 Windows 上进行；macOS 本机亦仅无头验证，未做人工点击核对。

## 外部参考（如适用）

- 无新增外部内容引入；仅使用仓库内已固定的 CUI amalgamation。
