# 任务：编辑器 gutter 诊断行标记

状态：已完成（gutter 圆点目视确认待用户在实机执行）

## 目标、范围与验收条件

- 目标：0081 阶段 E 第二步——诊断行点击跳转已可用（5.3），但编辑器行号槽没有 error/warning 标记；用户改完代码后看不出哪些行仍有诊断。
- 范围：CUI 方寸补丁为 `cui_code_editor` 新增 `diags`/`diag_count` 选项（行号槽画圆点，不要求排序、允许同行多条）；main.c 新增 `collect_diag_marks` 纯函数把构建输出中属于当前文档的诊断行喂给编辑器。不做悬停提示、不做 gutter 点击跳转（输出面板已有）、不动诊断解析本身。
- 验收条件：
  - 构建失败后，含 error 的行在行号槽左侧显示红色圆点，warning 显示黄色（CUI 主题 DANGER/WARNING 色）。
  - note 级不标记；相对路径（以 workspace 或 workspace/build 为基准）与绝对路径都能匹配到当前标签。
  - 既有编辑器行为（行号、marks、右键菜单、wrap）不受影响；diag_parse_test 通过；回归 16 PASS。

## 实施记录

- 2026-12-29：cui.h 增 `cui_diag_mark` 类型与 opts 两个字段；cui.c 的 `cui__ed_paint` 增 diags 拷贝（仅视口内行），gutter 数字循环内按行取最高严重级画 `cui_draw_circle`。main.c 增 `collect_diag_marks(build_text, workspace, doc_path, out, cap)`（不依赖 app_state，便于 headless 测试），`draw_editor` 按项目/单文件模式取构建输出并传入。
- 2026-12-29：diag_parse_test 补收集/匹配用例；editor_context_menu_test 补 gutter 绘制集成段（设置 doc.path＋build_output → collect 断言 → 连续 draw_frame 不崩、编辑区节点仍在）。`make CROSS=win build/win/cui.o build/win/main.o` 仅剩既有警告。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | 补丁：cui_diag_mark＋opts 字段 | 已修改 |
| `third_party/cui/cui.c` | 补丁：gutter 圆点绘制 | 已修改 |
| `src/main.c` | collect_diag_marks＋draw_editor 接线 | 已修改 |
| `tests/diag_parse_test.c` | 收集/路径匹配用例 | 已修改 |
| `tests/editor_context_menu_test.c` | gutter 绘制集成段 | 已修改 |
| `tasks/0092-gutter-diag-marks.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 收集与匹配（abs/rel/workspace/build、note 跳过、error+warning） | diag_parse_test headless（macOS） | 通过 | `.temp/rt0092b.log`：PASS diag_parse_test |
| 渲染不影响既有编辑器行为 | run_tests2.sh 回归（含 editor_context_menu/wrap/cjk 用例） | 通过 | 16 PASS／0 FAIL；i18n_test、ui_settings_test 两条 BUILD-FAIL 为基线既有 |
| Windows 交叉编译 | `make CROSS=win build/win/cui.o build/win/main.o` | 通过 | 仅 1566/7868/75717 三处既有警告 |
| gutter 圆点目视确认 | macOS 实机：故意写错→构建→看行号槽 | 待执行 | headless 已验绘制路径不崩，圆点位置/颜色需实机 |

## 遗留问题与下一步

- Windows 实机未测（与其余界面项一致，并入 0082 清单实机批次）。
- 诊断行号在编辑后不会自动平移/失效，重编译才刷新——与 VSCode 保存前保留旧标记的行为一致，暂不处理。

## 外部参考（如适用）

- 无（CUI 修改为本仓库既有的方寸补丁模式）。
