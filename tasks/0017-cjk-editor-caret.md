# 任务：修复代码编辑器中文光标偏移

状态：部分完成（宽度与渲染通过，真实输入交互待验收）

## 目标、范围与验收条件

- 输入：编辑器中含 ASCII、Tab、汉字及常见全角字符的 UTF-8 文本，例如 `// 写个注释`。
- 命中规则：Sarasa Fixed SC 的汉字/全角字形占两倍 ASCII 字符格；ASCII 占一格，Tab 跳到下一制表位。光标、选区、点击定位与文字绘制应使用一致的列宽。
- 预期：输入后光标位于最后一个可见字之后，点击/方向键/选区与文本边界一致；ASCII 与 Tab 行不回退。修改仅限本项目使用的 CUI 编辑器宽度计算，不推断所有复杂 Unicode 序列已支持。

## 实施记录

- 2026-12-20：用户截图显示第 3 行光标比 `// 写个注释` 可见末尾偏左约四个半角字符。CUI 当前 `cui__ed_adv`、`cui__ed_at_col` 与 `cui__ed_run` 均把每个 UTF-8 码点算作一格；Sarasa Fixed SC 字体元数据确认数字宽 500、汉字宽 1000（unitsPerEm 1000）。

## 产物清单与验证

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `third_party/cui/cui.c`、`cui.h` | 统一编辑器宽度计算与列号说明 | 已编译、测试、截图核对 |
| `third_party/cui/README.md` | 披露本地补丁与原版哈希 | 已核对 |
| `tests/cjk_editor_width_test.c` | ASCII/Tab/汉字/全角的列宽及点击定位回归 | 已通过 |
| `tasks/0017-cjk-editor-caret.md` | 任务记录 | 进行中 |

- 最初测试中，点击在宽两格汉字起点后 1.2 格的断言误写为定位到汉字前；实际超过中点应定位到字后。按规则修正断言后重跑通过，未为迎合输出改变宽度规则。
- macOS 的 `make` 构建成功；`tests/cjk_editor_width_test.c` 报告 `PASS: ASCII, tab, Han/full-width caret columns and hit testing`。CUI 自带截图场景将光标置于第 3 行第 12 列（`// 写个注释` 后），截图 `cjk-caret-after.png` 显示竖线位于“释”字之后，未见明显重叠；该场景是渲染检查，不等于真实键盘输入及鼠标点击全流程。
- Windows 交叉编译通过，出现 CUI 已有的三个 warning（未使用参数和初始化项），尚未在 Windows 系统上运行。

## 遗留

- 宽度规则仅针对汉字及常见全角字符的两格模型，不覆盖所有组合字符、emoji、复杂文字 shaping；若将来改编辑器字体或升级 CUI，需要重新核对字符宽度与点击/选择行为。
- 真实 macOS 窗口中逐字输入、中文输入法组合态与鼠标选择尚未自动化交互验收。
