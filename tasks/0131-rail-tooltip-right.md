# 任务：左侧活动条按钮提示改放按钮右侧

状态：已完成（所列验收项经无头测试与本机 macOS 构建实际验证；目标平台实机观感未测试，见遗留）

## 目标、范围与验收条件

- 目标：鼠标悬浮在左侧 rail（project-entry，宽 48）图标按钮上时，提示文字统一显示在按钮右侧，避免顶部按钮的提示被窗口上沿夹住、压住 macOS 红绿灯与顶栏。
- 范围：仅调整 CUI 工具提示（tooltip）的锚定侧选择；不改动按钮行为、提示文案与其他位置（工具条、面板内按钮）的提示方位。
- 验收条件：
  1. 无头帧测试：悬浮 rail 顶部按钮（文件夹图标）达到提示延时后，提示文本节点位于按钮矩形右侧（x ≥ 按钮右缘），纵向大致居中。
  2. 非贴左缘按钮（如工具条保存钮）的提示仍在按钮上方，行为不回归。
  3. `make` 本机 macOS 构建通过；`main_layout_test` 等相关无头测试回归通过。

## 实施记录

- 2027-01-03：定位提示绘制在 `third_party/cui/cui.c` 的 `cui__tooltip_render`，原实现固定 `CUI_PLACE_TOP`。改为按锚点矩形选择方位：锚点贴左缘（x < 48）且为窄控件（宽 ≤ 48，即 rail 按钮）时用 `CUI_PLACE_RIGHT`，其余仍为上方；`cui__layout_float` 自带越界翻转，右侧放不下时自动回退左侧。补丁按惯例标注 `Fangcun patch (0131)`。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.c` | tooltip 锚定侧补丁 | 已修改，无头测试已验证 |
| `tests/rail_tooltip_side_test.c` | rail 提示方位无头回归 | 已验证（PASS） |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| rail 钮提示在右侧 | `build/rail_tooltip_side_test`（CUI_NO_APP 无头帧＋鼠标注入，macOS） | 通过 | 顶部文件夹钮与底部 Agent 钮提示均 x ≥ 按钮右缘且纵向居中（±4px） |
| 非 rail 钮提示仍在上方 | 同上（工具条保存钮；贴顶缘时库内翻到下方，断言不在右侧） | 通过 | 测试打印 PASS |
| 构建与回归 | `make -j8`（macOS，clang 17） | 构建通过 | 无新告警（既有 CUI cocoa `NSEventMask` 告警不变） |
| 涉及 CUI 帧的无头测试回归 | 26 个 include／链接 cui.c 的测试重编译运行（临时 HOME＋独立工作区参数，8 并发） | 通过 | 21 项并行一次通过；`shortcuts_test`／`workspace_tabs_test` 需链 `build/cui.o`（含本补丁）后 PASS；`cjk_editor_width_test`／`editor_wrap_test`／`paste_indent_test` 需 `-x objective-c -fobjc-arc` 编译后 PASS。首轮 5 例假红均为编译／链接分组参数不适配，非回归 |

| Windows 交叉编译 | `make CROSS=win -j8`（llvm-mingw x86_64，msvcrt 直链） | 通过 | 含补丁 cui.o 重新编译链接出 `build/win/fangcun.exe`，无 error；i686 与 Win7 运行时未测 |

## 交付记录

- `5bb29b9` `fix(cui): 左侧活动条按钮的工具提示改放按钮右侧`（cui.c 补丁＋新用例）
- `90be1a5` `docs(tasks): 记录 0131 rail 按钮提示方位调整任务`
- 并行回归 worker 脚本位于仓库外临时目录（/tmp），本体不入库。

## 遗留问题与下一步

- Windows／macOS 实机悬浮观感未实测（延时与动画沿用库内既有逻辑）；Win7 运行时与 `WINARCH=i686` 交叉包未验证。

## 外部参考（如适用）

- 无引入外部内容；右侧提示的交互形态参考常见 IDE 活动条行为，仅作研究。
