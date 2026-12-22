# 任务：Markdown 文件编辑与分栏预览（阶段二）

状态：已完成（headless 自动化已验证；GUI 实测未做）

## 目标、范围与验收条件

- 目标：打开 `.md` 文件可编辑，并提供"编辑 + 实时预览"左右分栏；预览复用 CUI 内置 `cui_markdown` 渲染器；预览中点击链接、任务复选框可写回文档。
- 范围：
  - `fc_language` 增加 `FC_MD`，`.md/.markdown` 扩展名映射；编辑器语言键仍用 `"text"`（CUI 词法表无 markdown，阶段三另议）。
  - 新建页面增加 Markdown 文件种类；模板一行式骨架。
  - 标签页级预览开关（会话态，不持久化）；编辑器与预览用 `cui_split` 分栏，比例会话态。
  - 预览链接：`http/https/mailto/file` 协议经 `fc_process_run` 调系统打开（argv 方式，无 shell 字符串拼接）；其余仅状态栏提示。
  - 任务复选框：经 `cui_markdown_apply_task` 写回缓冲区并标 dirty。
- 不包含：编辑器内 markdown 语法高亮（阶段三，涉及 CUI 词法表）；导出 HTML/PDF；WYSIWYG。
- 验收条件：
  - 新建 Markdown 文件：标签页出现、模板内容正确、可保存。
  - 打开现有 `.md`：识别为 FC_MD、预览开关出现。
  - 预览开关：分栏出现/消失，编辑器仍可编辑。
  - 任务复选框点击 → 文档对应字符写回、dirty 置位。
  - 链接点击：系统浏览器打开；非 http(s)/mailto/file 的链接不打开。
  - 构建/运行对 md 文件给出"不支持"。

## 实施记录

- 2026-12-23：
  - 语言层：`fc_lang_of` 映射 `.md/.markdown`（大小写敏感，与既有扩展名一致）；`fc_template_text` 加 FC_MD 骨架；`fc_editor_lang(FC_MD)` 返回 `"text"`。
  - 状态：`editor_tab` 加 `md_preview`（每标签页独立）；`app_state` 加 `md_ratio`（会话态）。
  - 渲染：抽出 `draw_editor`（两处编辑器调用点共用）；`draw_md_preview` 用 `cui_scroll` 包 `cui_markdown` 每帧直读缓冲区；链接与任务框结果回写。
  - 开关入口三处：标签页行 ghost 按钮、视图菜单勾选项、预览面板标题栏 X。
  - 新建入口：新建页面导航项（new_kind=4）、模板预览、欢迎页快捷按钮。
  - 文案：`UI_NEW_MD/UI_UNTITLED_MD/UI_MD_FILE_DESC/UI_MD_PREVIEW` 四键，zh/en 词表末尾追加（不重排既有词条）。
  - 取舍：输出面板打开时隐藏预览，避免分栏嵌套；预览比例首次开启时初始化为 0.5（`set_md_preview`），之后保留用户拖动结果。
  - 踩坑记录：`cui_split` 宏的变参是字段初始化器列表（`.min_first = …`），不能传 `&(cui_split_opts){…}` 结构体指针——后者会静默按默认值渲染成纵向分栏。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/single_file.h` | fc_language 增加 FC_MD | 已验证 |
| `src/single_file.c` | 扩展名映射、模板、editor lang 键 | 已验证 |
| `src/ui_settings.h` | 新增 4 个文案键 | 已验证 |
| `src/ui_settings.c` | zh/en 文案表末尾追加 | 已验证 |
| `src/main.c` | 预览开关、分栏渲染、链接/任务框回写、新建种类、欢迎页按钮 | 自动化已验证 |
| `tests/md_preview_test.c` | headless：标签名、模板、分栏几何、每标签页开关 | 通过 |
| `tests/single_file_test.c` | md 扩展名识别、打开/保存、不构建 | 通过 |
| `tasks/0050-markdown-preview.md` | 本记录 | — |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 编译通过 | macOS clang 全量 make | 通过 | build/fangcun 生成，无新增警告 |
| md 扩展名识别/模板/打开/保存/不构建 | `tests/single_file_test.c`，macOS clang，临时目录含 CJK 子目录 | 通过 | PASS（含 `.md/.markdown` 映射、`.MD` 不识别、md 不构建） |
| 预览分栏几何与开关 | `tests/md_preview_test.c` headless（CUI_NO_APP 帧驱动） | 通过 | 编辑器 576px 左栏、预览 576px 右栏、开关逐标签页独立 |
| 既有布局回归 | `main_layout_test`/`dialog_layout_test`/`panel_close_id_test`/`workspace_tabs_test` | 通过 | 四个全部 PASS |
| 任务复选框写回、链接打开 | GUI 交互（headless 无法注入复选框点击） | 未执行 | 需用户实测：预览中点 `- [ ]` 复选框、点击 http 链接 |
| Windows 构建 | llvm-mingw 交叉编译 | 未执行 | 本轮仅 macOS |
| 新建页面 md 种类 UI | GUI 交互 | 未执行 | headless 未覆盖新建页面渲染 |

## 遗留问题与下一步

- 任务复选框写回与链接打开已在代码路径实现并编译通过，但无自动化覆盖，需 GUI 实测确认。
- 输出面板打开时预览隐藏（v1 取舍），后续可改为嵌套分栏。
- CUI 词法表无 markdown，编辑器内暂无 md 语法着色（阶段三，需给 third_party/cui 打补丁并记录来源）。
- 本次改动未提交（用户未要求提交）。
