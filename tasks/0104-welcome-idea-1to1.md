# 任务：欢迎页 1:1 复刻 IDEA 空态布局

状态：已完成（macOS 已验证；Windows 7 未测试）

## 目标、范围与验收条件

- 目标：按用户提供的 IntelliJ IDEA 2026.1.3 欢迎页截图（空态），1:1 复刻其样式与布局结构，内容全部替换为方寸C 自有（参考方向仍守 AGENTS.md 第四节：只借鉴布局与交互模式，不搬运像素、图标与品牌素材）。
- 范围（用户已确认的六项口径）：
  1. 左侧导航分组仅保留：项目、自定义、插件、学习 四项（无折叠分组）。
  2. Logo 位置先放占位图形，未来由用户提供正式素材后替换（仅改一处）。
  3. 右侧标题：中文"欢迎访问 方寸C/C++"，英文"Welcome to Fangcun C/C++"。
  4. 左导航列与右侧内容区配色按 IDEA 截图对齐（仅浅色主题；深色沿用现有 token，用户已确认）。
  5. 原欢迎页"新建单文件"快捷行一律不再显示（`UI_QUICK_SINGLE` 键保留不删，遵守键只追加约定）。
  6. 启动欢迎窗口高度相应缩小：960×640 → 1100×720。
- 交互口径（用户已确认）：自定义 → 直接打开选项对话框（导航选中态不变）；插件／学习 → 切换选中并在右侧显示"即将推出"占位。
- 验收条件：
  - 无头测试断言：导航列宽 280、四个导航项文本与顺序、空态标题/两行说明/三卡片（首卡 selected 描边）、"新建单文件"行不再渲染、插件页占位文本存在。
  - 现有回归：i18n_test、panel_close_id_test、startup_last_project_test、workspace_context_menu_test 全部通过。
  - 列表态（有最近项目）行为不回退。
  - Windows 7：未测试（本机为 macOS），发布前按 AGENTS.md 补实机验证。

## 实施记录

- 2026-12-29：方案定稿。关键发现：`cui_card_opts` 上游已带 `selected`（accent 描边）与 `bg/border_color` 选项，卡片选中态无需 CUI 本地补丁；配色用 `CUI_RGB` 显式色按 `cui_get_theme_mode` 分流浅/深，不改主题 token，欢迎帧外零副作用。版本号经 Makefile `-DFC_VERSION_STRING` 注入（唯一真源仍是 VERSION 文件）。

## 验证记录

| 项目 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 新布局与交互断言 | macOS，`tests/welcome_page_test.c`（无头直驱 draw_frame） | 通过 | PASS：280px 导航列、四导航项顺序、空态标题/两行说明、三张 140×112 卡片（首卡 accent 描边）、单文件行消失、插件/学习占位、自定义直开对话框、列表态搜索框与行卡片、欢迎帧后 5 个主题 token 原样还原 |
| 视觉确认 | macOS 实机启动干净副本（隔离 HOME 与 config），截图比对 | 通过 | 与 IDEA 空态截图布局一致；首轮发现说明文字贴标题，补 `cui_gap 8` 后复拍通过 |
| 回归 | `i18n_test`（425 键完整性）、`panel_close_id_test`、`startup_last_project_test`、`workspace_context_menu_test` | 通过 | 四项均 PASS |
| 全量构建 | `make -j8`（含 `-DFC_VERSION_STRING` 注入） | 通过 | 无警告无错误 |
| Windows 7 兼容 | 无对应环境 | 未测试 | 待实机验证欢迎窗口 1100×720 与导航交互 |

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 欢迎页重绘（导航列/空态/占位页）、`app_ui.welcome_nav`、启动窗口几何 | 已验证（macOS） |
| `src/i18n_keys.inl` / `src/i18n_en.c` | 标题与说明改写、导航与占位新键（末尾追加） | 已验证 |
| `Makefile` | 注入 `FC_VERSION_STRING` | 已验证 |
| `tests/welcome_page_test.c` | 新欢迎页几何与交互断言 | 已验证 |

## 验证记录

| 项目 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| （待填） | | | |

## 遗留问题

- Logo 正式素材待用户提供。
- 两套欢迎页并存（启动窗口 vs 主窗口内嵌）未在本次统一，归 0083；本次保证新视觉两处渲染一致。
