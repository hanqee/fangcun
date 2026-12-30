# 任务：设置窗口 IDEA 化与圆角可调

状态：进行中（R1 已完成并验证，R2/S1/S2/S3 待开工）

## 目标、范围与验收条件

- 目标：设置对话框观感（配色、字号、排列）对齐 IDEA；方寸全部设置可在设置窗口找到；CUI 组件圆角可由用户调节（含直角）。
- 范围：见 `docs/decisions/0007-settings-window-idea-style.md` 的导航结构、视觉基准、圆角方案与 R1→S3 五刀切分。欢迎页"自定义"版式冻结不动；不照抄 IDEA 选项清单与分组名。
- 验收条件：
  - R1：ui_settings 新增 radius_control/panel/surface（JSON v4 往返、越界拒载、旧文件回落默认 10/14/18）；"应用"后全局主题半径即刻变化；外观页三滑条＋直角/默认钮在草稿模型内工作（取消零回写）；ui_settings_test 覆盖往返与越界。
  - R2：CUI__R_ITEM 下限随 radius_panel 归零；高频组件（对话框/菜单/标签条/编辑器外框/导航行）写死半径改走主题；补丁记入 third_party/cui/README.md。
  - S1：导航树按 0007 结构渲染，Git 路径项自工具链页迁至 Git 页，高级页收编 dev_mode/log_level；面包屑与前进后退可用；草稿三钮语义回归不破。
  - S2：配色/字号/度量常量表落地并对照截图目视复核（中英双语截图）。
  - S3：树顶搜索框按页面级过滤命中并展开。

## 实施记录

- 2026-12-30：方案与用户逐条定案（Git 单层、组名从简、只复刻观感不搬选项、圆角补丁只覆盖高频组件）。决策落 0007。
- R1：ui_settings 三字段＋JSON v4＋校验；main.c 增 apply_radius（建窗配方、set_theme、options_commit 三处挂点），选项对话框帧内以草稿值覆写主题做实时预览；外观页新增"边框圆角"节（三滑条＋直角/默认快捷钮）；i18n 追加 6 键；ui_settings_test 扩往返/越界断言。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0007-settings-window-idea-style.md` | 结构与圆角方案定案 | 已生成 |
| `src/ui_settings.h` | radius 三字段声明 | 已验证 |
| `src/ui_settings.c` | 默认值、JSON v4 读写、校验 | 已验证 |
| `src/main.c` | apply_radius 挂点、外观页圆角节、选项窗实时预览、冒烟钩子走正式入口 | 已验证 |
| `src/i18n_keys.inl` / `src/i18n_en.c` | 圆角节 6 个文案键 | 已验证 |
| `tests/ui_settings_test.c` | 往返/越界/旧版本回落断言 | 已验证 |
| `tests/options_draft_test.c` | 圆角生效链断言（第 7 组） | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| R1 配置往返与越界 | macOS 本机 `zsh .temp/run_tests2.sh`（先 make 重建 i18n/ui_settings/main 对象） | 通过 | tests/ui_settings_test.c 新增圆角往返/缺键回落/越界拒载拒存断言；version 钉值断言升 4、未来版本夹具改 5 |
| R1 应用后主题半径生效 | 无头帧测试：options_draft_test 第 7 组（应用＝草稿半径覆写 `cui_theme_get` 三档并落盘；取消＝零触碰） | 通过 | tests/options_draft_test.c |
| R1 全量回归 | 同上套件 | 通过 | 2026-12-30 本机 pass=30 fail=0（plain 滑条＋节题行快捷钮消除外观页 19pt 溢出后，dialog_layout_test 与 startup_last_project_test 转绿） |
| R1 实机观感 | CUI_SCREENSHOT 冒烟（临时 HOME＋FC_SMOKE_PAGE=o0） | 通过 | /tmp/fc_r1_default.png：三滑条显示 10/14/18 px，无滚动无裁剪，直角/默认钮在节题行右端 |
| Windows 7/10/11 | 无对应环境 | 未测试 | — |

顺带修复：冒烟钩子 `FC_SMOKE_PAGE=o` 原直接置 open 标志绕过 `open_options`，草稿为零值内存；已改走正式入口。

## 提交记录

- 2026-12-30 R1 三组提交落本地（未推送远端）：`4980b64` feat(ui_settings) 圆角字段与 JSON v4；`4785b0c` feat(options) 生效链与外观页圆角节；`3413fd2` docs(tasks) 0007 决策与 0105 台账。

## 遗留问题与下一步

- R2/S1/S2/S3 未开工。
- 搜索框设置项级直达、IDEA 齿轮"每项快捷设置"入口：明确不做，见 0007 备选理由。
- 工具链页 Git 路径迁移属 S1，待动。

## 外部参考（如适用）

- 仅作研究：JetBrains IntelliJ IDEA 设置对话框（用户提供的 4 张本机截图）——参考布局/配色体系/交互模式；不复制其代码、图标、文案与品牌元素（AGENTS.md 第四节）。
