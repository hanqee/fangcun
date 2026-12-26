# 任务：编辑区行号常显（解除设置开关依赖）

状态：进行中（待用户目视确认）

## 目标、范围与验收条件

- 目标：代码编辑区域必须显示行号。此前 `draw_editor` 将行号 gutter 绑定到偏好设置 `show_line_numbers`，配置文件里该值为 false 时行号整体消失；产品决定编辑区行号常显，不再可关。
- 范围：
  - `src/main.c`：`draw_editor` 删除 `.no_line_numbers` 传参；设置页移除"显示行号"开关。
  - `src/i18n_keys.inl` / `src/i18n_en.c`：删除不再使用的 `UI_SHOW_LINE_NUMBERS` 文案键。
  - `src/ui_settings.h`：`show_line_numbers` 字段标注废弃；读写与往返逻辑保持原样，确保旧配置文件（JSON 与 v8 文本格式）仍能正常解析，不改版本号、不做迁移。
- 不包含：Markdown 预览、Agent 面板等其他文本区；方案二（doc tabs）与方案三（编辑器右键菜单）另立任务。
- 验收条件：
  - 旧配置 `showLineNumbers:false` 启动后编辑区仍显示行号。
  - macOS 构建通过，现有测试不回归；设置往返测试不因字段废弃而失败。

## 实施记录

- 2026-12-26：定位原因。行号绘制链路（`cui__paint_editor` gutter 分支）无 bug，消失系 `.no_line_numbers = !a->preferences.show_line_numbers` 跟随了被关闭的设置；仓库内 `build/config/ui-settings.json` 即为 `false` 的实例。
- 按"必须显示"的产品要求直接从编辑器解除依赖（CUI 默认渲染 gutter），而不是修默认值，避免用户配置再次隐藏行号。
- 字段保留在 `ui_settings` 结构并继续往返读写，`tests/ui_settings_test.c` 的 v8 断言不动；文案键删除前经 grep 确认无测试引用。
- 2026-12-26：经用户准许提交并推送。代码分组 `51dfb30 feat(editor): 编辑区行号常显，移除设置中的显示行号开关`，本记录 `530c514 docs(tasks)`；连同此前未推送的 0070～0074 共 17 个提交，`git push <remote> main` 分别推送 origin（GitHub）、gitee、gitcode，三处均快进成功 `15670c6..530c514`，无部分失败。
- 历史脚本 `build/run_tests.sh`、`.temp/run_tests2.sh` 的对象清单未包含 0070 引入的 `i18n.o/i18n_zh.o/i18n_en.o`，属既有陈旧问题，与本次改动无关；本次用修正后的临时脚本 `.temp/run_tests2.sh` 验证。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | 删除编辑器 `.no_line_numbers` 传参与设置页开关 | 已验证（构建+测试） |
| `src/i18n_keys.inl` | 移除 `UI_SHOW_LINE_NUMBERS` 键 | 已验证 |
| `src/i18n_en.c` | 移除对应英文文案 | 已验证 |
| `src/ui_settings.h` | `show_line_numbers` 注释标注废弃 | 已更新 |
| `.temp/run_tests2.sh` | 修正对象清单后的临时测试跑批脚本 | 未纳入版本管理 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建 | `make`（本机 macOS x86_64 / clang 17） | 通过 | 无新增告警，链接成功 |
| 测试回归 | `zsh .temp/run_tests2.sh`（16 项 UI/设置/布局测试） | 通过 | 16/16 PASS，含 `i18n_test`、`ui_settings_test`、`main_layout_test`、`workspace_tabs_test`、`editor_wrap_test`、`cjk_editor_width_test` |
| 旧配置仍显示行号 | 代码走查：编辑器不再读取该设置 | 通过 | `src/` 内已无 `show_line_numbers` 消费点（grep 确认） |
| 运行界面目视确认 | 启动方寸C，用 `showLineNumbers:false` 的配置打开文件 | 未执行 | 待用户确认 |
| Windows 7/10/11 | — | 未测试 | 无对应环境 |

## 遗留问题与下一步

- 待用户目视确认编辑区行号显示正常后提交。
- 设置页"显示"分区少了行号开关，布局是否需要微调待观察。
- 后续方案二（`cui_doc_tabs` 标签融合）与方案三（编辑器右键菜单，需 vendored CUI 补丁）按既定计划另开任务。
