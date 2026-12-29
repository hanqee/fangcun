# 任务：编辑器粘贴智能缩进与粘贴为纯文本

状态：已完成（实机右键菜单与键盘粘贴的目视确认待用户在 macOS/Windows 执行）

## 目标、范围与验收条件

- 目标：清单第 13 条（0077 遗留）——右键菜单与键盘粘贴目前按纯文本原样插入，把带缩进的代码块贴到不同缩进的行时会错位；需要粘贴时按目标行缩进调整，同时保留原样插入的「粘贴为纯文本」。
- 范围：CUI 方寸补丁——`cui_editor_cmd` 增 `CUI_EDITOR_PASTE_PLAIN`（append-only）；键盘 `Ctrl+V` 改为智能缩进粘贴，`Ctrl+Shift+V` 为纯文本；抽出共用粘贴助手。main.c 右键菜单在「粘贴」下增「粘贴为纯文本」项（i18n zh/en）。智能缩进算法：仅对多行内容生效——取光标所在行的前导空白为基准缩进，按粘贴块首行缩进计算差量，平移块内每行的前导空白（不为负）；单行内容与粘贴选区替换语义不变。不做粘贴后自动缩进（回车触发）、不碰 textarea/输入框粘贴。
- 验收条件：
  - 行首缩进不同的位置粘贴多行代码块，块整体平移后首行与目标行缩进一致，相对层级保持。
  - 「粘贴为纯文本」菜单项与 `Ctrl+Shift+V` 保持现有原样插入行为。
  - 撤销一步可完整回退粘贴；剪贴板为空时无操作。
  - headless 用例通过；回归不劣化；CROSS=win 编译通过。

## 实施记录

- `third_party/cui/cui.h`：`cui_editor_cmd` 枚举末尾（append-only）新增 `CUI_EDITOR_PASTE_PLAIN`，标注 Fangcun patch。
- `third_party/cui/cui.c`：
  - 在 `cui__ed_line_at` 之后新增 static 助手 `cui__ed_paste_text(E, clip, at)`：单行内容、光标落在目标行前导空白之后（代码中部）、剪贴板为空、粘贴块与目标行缩进单位不一致（一方含 tab 一方纯空格）、或差量为 0 时——原样返回 clip；否则以帧内存重建缓冲，把块内每行前导同类空白整体平移 `delta = 目标行缩进宽度 - 块首行缩进宽度`，delta 为负时各行截到 0、不为负。
  - `cui__edf_requests` 的 `CUI_EDITOR_PASTE` 分支仅对智能命令走助手；`CUI_EDITOR_PASTE_PLAIN` 原样。
  - `cui__edf_edit_keys` 的 Ctrl+V 路径：`if (!shift) clip = cui__ed_paste_text(...)`，Ctrl+Shift+V 保持原样。
  - 关键坑：`cui__ed_index` 的行表用 `cui__frame_alloc`，只在当前帧内有效；助手必须在帧内、紧随重新索引之后调用，测试里也须把索引放进 `begin_frame` 之内。
- `src/main.c`：编辑器右键菜单「粘贴」项之后接「粘贴为纯文本」项，shortcut 提示 `<prim> Shift V`，选中发 `CUI_EDITOR_PASTE_PLAIN`。
- `src/i18n_keys.inl`：`X(UI_CTX_PASTE_PLAIN, "粘贴为纯文本")`；`src/i18n_en.c`：`[UI_CTX_PASTE_PLAIN] = "Paste as Plain Text"`。
- `tests/paste_indent_test.c`：内联 cui.c（无 CUI_NO_APP，仿 editor_wrap_test），剪贴板桩挂 `tui->platform`，直接驱动 `cui__edf_requests` / `cui__edf_edit_keys`，11 组断言：空格平移、纯文本原样、块自带基准差量、tab 平移、样式不一致原样、单行原样、代码中部原样、负差量截 0、空剪贴板无害、撤销完整回退、Ctrl+V 智能 / Ctrl+Shift+V 原样分流。全部通过。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.h` | 补丁：CUI_EDITOR_PASTE_PLAIN 命令 | 已修改 |
| `third_party/cui/cui.c` | 补丁：粘贴助手＋智能缩进＋快捷键分流 | 已修改 |
| `src/main.c` | 右键菜单项接线 | 已修改 |
| `src/i18n_keys.inl`、`src/i18n_en.c` | UI_CTX_PASTE_PLAIN 键（zh/en） | 已修改 |
| `tests/paste_indent_test.c` | 粘贴缩进 headless 用例（11 组） | 已新增、通过 |
| `tasks/0095-paste-smart-indent.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 多行块粘贴按目标行缩进平移 | headless（剪贴板桩＋exec 命令通道） | 通过 | `tests/paste_indent_test.c` 场景 1/3/4/8 |
| 纯文本粘贴保持原样 | 同上（PASTE_PLAIN＋Ctrl+Shift+V） | 通过 | 场景 2/5/6/7/11 |
| 撤销回退、空剪贴板无害 | 同上 | 通过 | 场景 9/10 |
| 既有编辑行为不劣化 | run_tests2.sh 回归 | 通过 | `.temp/rt0095.log`：pass=18 fail=2，两条 BUILD-FAIL（i18n_test、ui_settings_test）与基线相同；editor_context_menu_test 含新菜单项仍 PASS |
| Windows 交叉编译 | make CROSS=win cui.o main.o | 通过 | 仅 3 条 cui.c 既有告警，无 error |

## 遗留问题与下一步

- 智能缩进仅在光标位于目标行前导空白内（或恰在空白末尾）时生效；落在代码中部则原样插入，符合 VSCode 行为，但未覆盖"矩形粘贴"这类需求。
- 输入框（text-field）与 textarea 的粘贴路径有意不改，维持原样插入。
- 实机目视确认（右键菜单出现"粘贴为纯文本"、Ctrl+Shift+V 原样）未在 Windows 7 环境验证，标为待执行；headless 用例已覆盖命令与键盘分流逻辑。

## 外部参考（如适用）

- 行为参照 VSCode「Paste」自动重缩进语义，仅研究行为，不复用代码。

## 推送记录

- 提交 `1a0a64b` 已快进推送三端（908b16e..1a0a64b）：origin（GitHub）、gitee、gitcode（钩子检查 PASSED）；`git ls-remote refs/heads/main` 核对三处均为 `1a0a64b`。
