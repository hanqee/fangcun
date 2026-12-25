# 任务：编辑区与标签栏直角化试验

状态：已完成（macOS 目视与 headless 验证通过；Windows 未测试）

## 目标、范围与验收条件

- 目标：验证 CUI 样式直角化路线的第一步——把代码编辑区域（`cui_code_editor`）与其标题区（编辑器标签条按钮）的圆角彻底改为直角，观察视觉效果。
- 范围：
  - 给 vendored CUI 的 `cui_button_opts`、`cui_code_editor_opts` 增加本地扩展字段 `square_corners`（true 时该实例圆角为 0，否则沿用主题半径）。
  - 方寸侧仅在编辑器标签条按钮（含 Markdown 预览切换按钮）与代码编辑器上启用。
  - 不改动主题全局半径；其余组件（工具栏、底部面板、对话框、菜单、编辑器内查找条输入框等）保持原样。
- 验收条件：
  -  macOS 构建通过，现有测试不回归。
  - 运行界面中代码编辑器外框与标签按钮四角为纯直角，无渲染毛刺；其他区域圆角不受影响。

## 实施记录

- 2026-12-25：定位圆角来源。标签按钮圆角在 `cui__button_impl`（cui.c:74587，`MIN(radius_control, h*0.5)`）；代码编辑器外框在 `cui__code_editor_ex_body`（cui.c:23599，`radius_control`）。两者均无实例级 radius 参数，主题层调整会波及全局，故采用逐实例本地补丁（延续 third_party/cui 既有补丁做法，见其 README.md）。
- 补丁采用 `bool square_corners` 开关而非 radius 数值：CUI 惯例中 opts 结构整体 memset 清零、0 表示“跟随默认”，数值字段无法区分“未设置”与“显式直角”，布尔开关语义唯一。
- 编辑器内 Ctrl+F 查找条的输入框/按钮仍走主题圆角，属编辑区内部控件，本次不动，待观察整体效果后决定。
- 2026-12-25：用户目视确认效果后提交。直角化按 hunk 拆分独立成组 fa3b244 feat(ui)，与同日 ac34633（0065 追加）、b0c00f9（0068）、a2e3bd9（0067）一并推送 origin/gitee/gitcode 三远端（caf64d2..a2e3bd9），三处均成功。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | `cui_button_opts`、`cui_code_editor_opts` 新增 `square_corners` 字段 | 已验证 |
| `third_party/cui/cui.c` | 按钮与代码编辑器按 `square_corners` 取 0 半径（cui.c:74587、cui.c:23599） | 已验证 |
| `src/main.c` | 标签条按钮、MD 预览按钮与代码编辑器启用 `.square_corners = true` | 已验证 |
| `tests/main_layout_test.c` | 直角断言（节点半径为 0） | 已验证 |
| `third_party/cui/README.md` | 补丁记录与 patched SHA-256 更新 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 构建与测试 | `make`（本机 macOS x86_64 / clang 17） | 通过 | 构建无新告警；`main_layout_test` 新增直角断言（标签按钮与 `source` 编辑器节点四角半径为 0）PASS；`workspace_tabs_test`、`editor_wrap_test`、`cjk_editor_width_test` 回归 PASS |
| 编辑区/标签栏直角目视确认 | 启动方寸C，打开文件编辑，观察编辑器外框与标签按钮四角 | 通过 | 用户 2026-12-25 目视确认（"很好"），无毛刺反馈 |
| 其他组件不受影响 | 观察工具栏、对话框、菜单圆角保持 | 未执行 | 补丁仅在 `square_corners = true` 实例生效，待用户确认 |

## 遗留问题与下一步

- 主题半径减项（如 `radius_control - 3`）在全局设 0 时会产生负半径，尚未统一 clamp；若后续要全局直角需先处理。
- 编辑器查找条控件、标签条 hover 焦点环以外的衍生圆角未处理，视本次效果再定。
- Windows 7/10/11 未测试。

## 外部参考（如适用）

- 无新增外部参考；CUI 为本仓库既有 vendored 依赖，本次为本地补丁扩展。
