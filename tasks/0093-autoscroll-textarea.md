# 任务：输出面板自动滚动完整体验

状态：已完成（实机滚动观感待用户在 macOS/Windows 确认）

## 目标、范围与验收条件

- 目标：清单第 12 条（0081 阶段 C 遗留）——自动滚动目前只在输出文本区持有焦点时注入滚轮事件生效，焦点在编辑器或别处时流式输出不再跟随到底；需 CUI 提供「按 id 滚动只读文本区」的能力。
- 范围：CUI 方寸补丁新增 `cui_textarea_scroll(ui, id, y)`（按控件 id 设置多行文本域垂直滚动，不依赖焦点，越界值由下一帧 edit 逻辑钳制到内容范围）；main.c 的 `job_autoscroll` 改用它，删除焦点门槛。不做滚动悬停检测、不改「自动滚动」复选框语义（关＝可自由回看，开＝流式期间贴尾）。
- 验收条件：
  - 任务运行中，无论焦点在何处，构建/运行输出文本区每帧贴到最后一条输出。
  - 焦点不在文本区、鼠标悬停在编辑器上时，注入的滚动不再影响编辑器（旧实现经全局滚轮通道，存在误伤风险）。
  - 复选框关闭时不再自动滚动；`cui_textarea_scroll` 对不存在的 id 无副作用。
  - 回归 16 PASS 不劣化；新用例 autoscroll_test 通过；CROSS=win 编译通过。

## 实施记录

- 2026-12-29：cui.h/cui.c 增 `cui_textarea_scroll`（经 `cui__state_lazy` 取 `cui_edit_state.scroll_y`，不创建状态；绘制端既有钳制见 `cui__edit_follow_caret` 的 `scroll_y > total - area.h` 分支）。main.c `job_autoscroll` 去掉 `cui_focused_id` 门槛，直接 `cui_textarea_scroll(ui, textarea_id, 1e9f)`。
- 2026-12-29：实现修正——只读文本区不走 `cui__edit_follow_caret`，钳制不会发生；改为补丁字段 `scroll_req`/`scroll_req_y`，`cui_textarea_scroll` 只挂起请求，`cui__text_field` 在滚轮结算后按当帧布局 `cui__edit_lines` 算内容高度并钳制落位（同帧生效，无延迟）。新增 tests/autoscroll_test.c：伪造 g_job 流式任务，扫描 `cui__paint_scrollable_edit` 节点取 paint 结构断言 scroll_y 精确贴底、悬停滚轮上滚后关闭开关不再贴回、未知 id 无副作用。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | 补丁：cui_textarea_scroll 声明 | 已修改 |
| `third_party/cui/cui.c` | 补丁：scroll_req 挂起＋绘制端钳制结算 | 已修改 |
| `src/main.c` | job_autoscroll 改用新 API | 已修改 |
| `tests/autoscroll_test.c` | headless：无焦点贴尾＋钳制＋开关暂停＋空 id 无害 | 已新建 |
| `tasks/0093-autoscroll-textarea.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 无焦点时输出贴尾、有焦点行为一致 | autoscroll_test（g_job 伪造流式＋扫 paint 结构取 scroll_y，macOS headless） | 通过 | scroll_y=5660.7 精确等于内容底（total 5889−视口 228.3） |
| 越界值被钳制（1e9 → 内容底） | 同上 | 通过 | 断言 |scroll_y−bottom|≤1 成立 |
| 复选框关闭后悬停滚轮上滚不被贴回 | autoscroll_test 第二段（无焦点注入滚轮） | 通过 | 上滚后断言 scroll_y < bottom−1 |
| 不存在的 id 无副作用 | autoscroll_test 调 cui_textarea_scroll("no-such-textarea") 后 frame | 通过 | 无崩溃、状态表不新增 |
| 既有界面行为不劣化 | run_tests2.sh 回归（17 项） | 通过 | pass=17 fail=2；i18n_test、ui_settings_test 两条 BUILD-FAIL 为基线既有 |
| Windows 交叉编译 | make CROSS=win cui.o main.o | 通过 | 仅 1568/7870/75734 三处既有警告（行号因补丁位移） |
| 实机滚动观感 | macOS 实机构建长输出观察 | 待执行 | headless 已验数值贴底，观感需实机 |

## 遗留问题与下一步

- 提交拆分：main.c 的 job_autoscroll 改动被并行会话的 `1e60ae2 fix(path)`（0094 路径分隔符归一）一并提交（该提交自述含 0093 改动）；本任务的 CUI 补丁、测试与记录在 `d92fa5e`。功能完整，但 0093 的 main.c 部分不在 d92fa5e 内，核对时需两个提交一起看。
- 用户在流式期间手动上滚会被下一帧贴回底部；按复选框关闭回看。若后续要「手动滚动即暂停跟随」，需 CUI 再暴露读滚动位置的 API。
- Windows 实机未测，并入既有实机批次。

## 外部参考（如适用）

- 无（CUI 修改为本仓库既有的方寸补丁模式）。
