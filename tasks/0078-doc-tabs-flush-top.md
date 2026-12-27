# 任务：文档标签条顶到工具条下方

状态：已实现并提交（macOS headless 验证通过），推送结果待补记，观感待用户目视确认

## 目标、范围与验收条件

- 目标：消除编辑区标签条上方恒存的空白带（方案见 2026-12-27 讨论）：
  1. 有标签时，标签按钮与工具条之间仍有 4pt 间距——来自 `cui_doc_tabs_ex` 条容器写死的 `pad[0] = 4`（cui.c:7787）；
  2. 无标签时，`editor-tabs` 行仍构建空标签条（4pt 顶距＋底边线），空白依旧出现。
- 范围：
  - vendored CUI 一处补丁：`cui_doc_tabs_opts` 新增 `flush_top` 布尔，为 true 时条容器 `pad[0] = 0`（与既有 `square_corners` 同模式，不改上游默认语义）。
  - `src/main.c`：`cui_doc_tabs` 调用追加 `.flush_top = true`；`state.count == 0` 时整个 `editor-tabs` 行不构建（if 包住块宏，不提前 return，避免容器栈错位）。
  - 不包含：标签按钮 32pt 高度与文字垂直居中留白（点击热区，保留）；工具条自身 3pt 下内边距（属工具条样式，不动）。
- 验收条件：
  - macOS 构建通过、无新告警；全量回归（含 `main_layout_test` 新增断言）PASS。
  - headless 实测：标签按钮 rect.y == editor-tabs 行 rect.y（无缝），行高 36 → 32；无标签时 `editor-tabs` 节点不存在。
  - Windows 7/10/11 无环境，标注未测试。

## 实施记录

- 诊断：布局链 main-area → content-area → workspace-layout → editor-workspace → editor-tabs 各级 pad=0、gap=0，行顶 y=72 本已贴工具条底；空白全部来自上述两处（headless 探针 .temp/gap_probe 截图像素核对：工具条分隔线 198px@2x，按钮顶 208px，差 4pt）。
- CUI：`cui.h` `cui_doc_tabs_opts` 增 `flush_top`；`cui.c:7787` 改 `rn->pad[0] = o->flush_top ? 0 : 4;`。
- main.c：`draw_frame` 中 `editor-tabs` 行以 `if (state.count > 0)` 包住；`cui_doc_tabs(..., .square_corners = true, .flush_top = true)`（OPTS 宏传裸设计器初始值，勿传指针）。
- `main_layout_test`：0076 块内新增按钮顶沿==行顶沿断言；`remove_tab` 后新增空态 `editor-tabs` 节点不存在断言。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | `cui_doc_tabs_opts.flush_top` 字段 | 已验证（macOS headless） |
| `third_party/cui/cui.c` | 条容器顶距按 `flush_top` 归零 | 已验证（macOS headless） |
| `third_party/cui/README.md` | 补丁记录与新 SHA-256（cui.c `3a35800b…`，cui.h `4b27341b…`） | 已更新 |
| `src/main.c` | `.flush_top = true` 与空态跳过标签行 | 已验证（macOS headless） |
| `tests/main_layout_test.c` | 贴齐断言＋空态无标签行断言 | PASS |
| `tasks/0078-doc-tabs-flush-top.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建 | `make -j8` | 通过 | 仅既有告警（4 条 CUI macOS 补丁告警＋font_support 既有 winroot 未用告警），无新增 |
| headless 几何 | gap_probe 探针 | 通过 | editor-tabs 行 rect=(48,72,380,32)，标签按钮 y=72 与行顶沿一致；无标签时 editor-tabs 节点不存在，空态提示居中于全高区域 |
| 全量回归 | `zsh .temp/run_tests2.sh`＋i18n/ui_settings 单独带 `build/cui.o` 链接 | 17/17 PASS | 脚本 15 PASS（2 FAIL 为脚本不链 cui.o 的已知限制）；`i18n_test`、`ui_settings_test` 单独链接后均 PASS |
| 实际观感 | 启动方寸C 目视 | 未执行 | 待用户确认：标签贴工具条、深浅色主题、join_tabs 融合线、空态顶格 |
| Windows 7/10/11 | — | 未测试 | 无对应环境 |

## 遗留问题与下一步

- 待用户目视确认标签条与工具条贴合后的观感（含 Markdown 预览眼睛按钮所在行）。
- Windows 7/10/11 兼容性未验证。

## 交付与提交

- `51cfb62` feat(cui)：文档标签条新增 flush_top 顶距选项（cui.c／cui.h／README）。
- `c98ceb7` feat(ui)：标签条顶到工具条下方且无标签时不建标签行（main.c／main_layout_test）。
- `0469d8a` docs(tasks)：本记录。
- 推送 `8051928..0469d8a`（main，快进）：origin（GitHub）、gitee（Gitee）、gitcode（GitCode）三处均成功，`git ls-remote refs/heads/main` 核对 tip 一致（`0469d8a`）。
