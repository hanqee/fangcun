# 任务：设置窗口 IDEA 化与圆角可调

状态：已完成（R1/R2/S1/S2/S3 全部落地并验证；Windows 实机对照不在本机范围）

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
- S1：选项对话框导航按 0007 重排为两级树——外观／编辑器（常规·字体·文件编码与换行）／工具链／运行／Git／模型／高级；页号沿用扁平编号 0–8（0=外观、1=工具链、2=编辑器·常规、3=运行、4=模型、5=Git、6=字体、7=编码换行、8=高级），既有测试引用零破坏。原编辑器整页拆为 2/6/7 三页；高级页把 dev_mode/log_level 收编进草稿模型（options_commit 检出变更即 log_apply），"打开日志位置"作即时动作钮；帮助菜单开发者段保留为快捷入口。新增 options_goto/options_step：同页去重、前进分支截断、16 格满挤旧、编辑器子页联动展开分组；内容列顶部加"后退/前进＋面包屑（编辑器 › 叶子）"行。i18n 追加 常规/文件编码与换行/高级/开发者模式 4 键，UI_GIT_PAGE 文案改 "Git"（中英同步，0007 定案单层命名）。"配置缩进"菜单入口与冒烟钩子 o 页改走 options_goto 正式路径。dialog_layout_test 遍历九页×四窗档×两缩放；options_draft_test 增第 9 组（历史管线＋高级页草稿落盘）。
- R2：审计确认 CUI 高频组件半径源本就走主题（对话框根 `radius_surface`、弹窗/菜单根 `radius_panel`、菜单行与标签条 `CUI__R_ITEM`、编辑器 `radius_control`/`square_corners`），真正堵点是派生宏下限与负半径。CUI 补丁两处：`CUI__R_ITEM` 下限由钉死 6.0f 改为随 `radius_panel` 比例化（min(6, panel×0.43)，14→8 观感不变、0→0 直角）；dither 几何阶段四角钳 ≥0，杜绝 `radius_surface−10` 等减法在零档喂负半径。方寸侧 main.c 增 `fc_r_panel(ui, inset)` 助手，Agent 气泡/工具块（10→panel−4）、输入卡片与模型表单（8→panel−6）、附图卡片（6→panel−8）五处字面量改走主题；聊天头像正圆 13、Logo 占位 8·s、缩略图 4 属定形装饰不动。首轮零档冒烟又暴露两处钉死点：CUI `cui_nav_item_ex` 滑动高亮节点钉 `radius=10`（改读 `CUI__R_ITEM`，欢迎页与选项窗导航选中块随面板档直角化）；方寸 `welcome_palette` 每帧钉 `radius_surface=12·s`（改为 `prefs.radius_surface×2/3×s`，默认档观感不变、零档归零）。顺带发现 third_party/cui/README.md 欠账：0078 之后六个补丁（wrap/auto_close、行号槽诊断点、textarea 滚动、粘贴缩进、断点红点、nav_h/nav_pad）未入清单且双 SHA 过期，已一并补记更正（含 R2 三处补丁后 cui.c SHA `3435c7b5…`、cui.h `7f0a6803…`）。

- S2：选项对话框视觉标定落码——配色表按 IDEA New UI 目视基准（暗色：面板 #45494A、边框 #5C5F60、正文 #DFE1E5、次级 #A9ACB0、弱化 #86888B、导航选中 #4C5052、悬停按 FOREGROUND α0.05 显式重算、强调色保留；浅色：面板 #FFFFFF、边框 #D3D5D9、次级 #565A5F、弱化 #6E7176、选中 #DAE3F3、强调 #4276E8、正文保留），实现为 options_palette/options_palette_restore 一对助手，在 draw_options_dialog 帧入口覆写 8 个主题 token 与 nav_h、帧尾还原，零 CUI 改动；HOVER 因主题构建期固化不随 FOREGROUND 覆写联动，暗色下显式重算。度量：对话框宽 680→1000（persistent），导航列 150→240，行高 nav_h=28×font_scale，内容列宽随 240 列重算。英文 UI_EDITOR_EOL 由 "File Encoding and Line Endings" 改 "Encoding and Line Endings"（220px 下仍省略，240px＋更名后零省略；中文"文件编码与换行"不变）。窗口高度维持内容自适应，未钉 720。

- S3：树顶搜索框页面级过滤落码——导航列顶部新增 `opt-search` 输入（占位"搜索设置项"/"Search settings"，i18n 双语新键），查询串 `dlg.opt_search` 为瞬时态、open_options 复位不跨会话保留。`opt_nav_match`：查询对导航文案做 ASCII 大小写不敏感子串匹配（非 ASCII 按 UTF-8 字节等值），空查询恒过；顶层行未命中即隐藏；编辑器分组在任一字页命中时强制显形并只列命中子行，搜索态下分组行点击不再切换展开态。冒烟钩子新增 `FC_SMOKE_SEARCH` 环境变量预置查询。dialog_layout_test 增过滤显隐探针（空查询全树、"git" 单行命中、标签前缀命中子行三断言段；计数限导航列并排除标题栏同名节点）；options_draft_test 增第 10 组（重开复位、空查询恒过、大小写不敏感、未命中拒绝、前缀只命中该页）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0007-settings-window-idea-style.md` | 结构与圆角方案定案 | 已生成 |
| `src/ui_settings.h` | radius 三字段声明 | 已验证 |
| `src/ui_settings.c` | 默认值、JSON v4 读写、校验 | 已验证 |
| `src/main.c` | apply_radius 挂点、外观页圆角节、选项窗实时预览、冒烟钩子走正式入口；R2：`fc_r_panel` 助手与五处组件半径挂主题、`welcome_palette` 卡片圆角改随设置；S1：两级导航树、面包屑＋前进后退历史、编辑器页拆 2/6/7、高级页收编 dev_mode/log_level；S2：`options_palette`/`options_palette_restore` 帧内配色覆写、窗宽 1000、导航列 240、行高 28×scale；S3：树顶搜索框与 `opt_nav_match` 页面级过滤、`FC_SMOKE_SEARCH` 冒烟钩子 | 已验证 |
| `tests/dialog_layout_test.c` | S1：选项页遍历扩至九页（kind −1..−9）；S3：树顶搜索过滤显隐探针 | 已验证 |
| `tests/options_draft_test.c` | S1：第 9 组导航历史与高级页草稿断言；S3：第 10 组搜索复位与匹配语义断言 | 已验证 |
| `src/i18n_keys.inl` / `src/i18n_en.c` | 圆角节 6 个文案键；S1 追加 4 键并把 UI_GIT_PAGE 改 "Git"；S2 英文 UI_EDITOR_EOL 更名 "Encoding and Line Endings"；S3 追加 UI_OPT_SEARCH | 已验证 |
| `tests/ui_settings_test.c` | 往返/越界/旧版本回落断言 | 已验证 |
| `tests/options_draft_test.c` | 圆角生效链断言（第 7 组）＋R2 派生宏断言（第 8 组） | 已验证 |
| `third_party/cui/cui.c` | R2 补丁：`CUI__R_ITEM` 比例下限；导航滑动高亮改读 `CUI__R_ITEM`；栅格四角负值钳位 | 已验证 |
| `third_party/cui/README.md` | 补丁清单补记六个欠账条目＋最新双 SHA | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| R1 配置往返与越界 | macOS 本机 `zsh .temp/run_tests2.sh`（先 make 重建 i18n/ui_settings/main 对象） | 通过 | tests/ui_settings_test.c 新增圆角往返/缺键回落/越界拒载拒存断言；version 钉值断言升 4、未来版本夹具改 5 |
| R1 应用后主题半径生效 | 无头帧测试：options_draft_test 第 7 组（应用＝草稿半径覆写 `cui_theme_get` 三档并落盘；取消＝零触碰） | 通过 | tests/options_draft_test.c |
| R1 全量回归 | 同上套件 | 通过 | 2026-12-30 本机 pass=30 fail=0（plain 滑条＋节题行快捷钮消除外观页 19pt 溢出后，dialog_layout_test 与 startup_last_project_test 转绿） |
| R1 实机观感 | CUI_SCREENSHOT 冒烟（临时 HOME＋FC_SMOKE_PAGE=o0） | 通过 | /tmp/fc_r1_default.png：三滑条显示 10/14/18 px，无滚动无裁剪，直角/默认钮在节题行右端 |
| R2 全量回归（补丁修订后） | macOS 本机 `zsh .temp/run_tests2.sh` | 通过 | 2026-12-30 本机 pass=30 fail=0（/tmp/fc_r2_tests3.log）；options_draft_test 第 8 组断言 `CUI__R_ITEM` 14→8、0→0 |
| R2 零档直角观感 | build/config 临时写 `{"version":4,"radius":{0,0,0}}` 后 CUI_SCREENSHOT 冒烟，截毕还原备份 | 通过 | /tmp/fc_r2b_welcome.png（导航行/操作卡片直角）、/tmp/fc_r2b_options.png（对话框/导航高亮/分段钮/卡片直角，滑条显示 0 px） |
| R2 默认档观感不回退 | 同法以还原后的真实配置截欢迎页 | 通过 | /tmp/fc_r2b_welcome_default.png 与改前一致；唯导航滑动高亮由钉死 10 变为派生 8（与行悬停圆角统一，观感微差） |
| R2 标签条/编辑器外框 | 既有 square_corners 补丁本就直角，本次未触碰 | 通过（代码面） | 冒烟钩子 f 页因入口顺序未开标签，属既有限制非本改动引入 |
| S1 导航历史与高级页草稿 | 无头帧测试：options_draft_test 第 9 组（重开复位、同页去重、前进截断、编辑器联动展开、后退/前进仅移指针；dev_mode/log_level 应用落盘） | 通过 | tests/options_draft_test.c |
| S1 九页布局约束 | 无头帧测试：dialog_layout_test 遍历页 0–8 × 四窗档 × 两缩放（默认窗零裁剪） | 通过 | tests/dialog_layout_test.c |
| S1 全量回归 | macOS 本机 `zsh .temp/run_tests2.sh` | 通过 | 2026-12-30 本机 pass=30 fail=0（/tmp/fc_s1_tests.log） |
| S1 导航树/面包屑观感 | CUI_SCREENSHOT 冒烟（临时 HOME；英文 o6/o8/o0，中文先改 build/config language 截 o2/o7 后还原） | 通过 | /tmp/fc_s1_page6.png（编辑器分组展开＋"Editor › Font"面包屑）、/tmp/fc_s1_page8.png（高级页开关/级别分段/日志钮）、/tmp/fc_s1_zh2.png、/tmp/fc_s1_zh7.png（中文树形与"编辑器 › 常规/文件编码与换行"）；英文 "File Encoding…" 在 150px 导航列有省略，留 S2 度量校准 |
| S2 配色/度量双主题目视复核 | CUI_SCREENSHOT 冒烟（临时 HOME；暗色 o0/o1/o6，浅色 o0/o1，均截毕还原 /tmp/fc_s2_cfg.bak） | 通过 | /tmp/fc_s2_dark0.png、/tmp/fc_s2_dark1.png、/tmp/fc_s2_dark6.png、/tmp/fc_s2_light0.png、/tmp/fc_s2_light1.png：暗色 #45494A 面板/#4C5052 选中/#DFE1E5 正文分层与 IDEA 暗色基准一致；浅色白底/#DAE3F3 选中/#4276E8 强调徽标一致；1000px 宽、240px 导航列、28px 行高落地 |
| S2 英文导航省略号消除 | 同法英文 o7 | 通过 | /tmp/fc_s2_en7b.png："Encoding and Line Endings" 全显无省略（改前 220px＋旧名截作 "File Encoding and Line…"） |
| S2 全量回归 | macOS 本机 `zsh .temp/run_tests2.sh`（含 dialog_layout_test 九页×四窗档×两缩放与 options_draft_test 全部断言） | 通过 | 2026-12-30 本机 pass=30 fail=0（/tmp/fc_s2_tests.log） |
| S3 搜索过滤显隐 | 无头帧测试：dialog_layout_test 过滤探针（空查询全树、"git" 仅 Git 行且编辑器分组隐藏、标签前缀命中子行且分组强制显形） | 通过 | tests/dialog_layout_test.c |
| S3 搜索复位与匹配语义 | 无头帧测试：options_draft_test 第 10 组（重开复位、空查询恒过、大小写不敏感、未命中拒绝、前缀只命中该页） | 通过 | tests/options_draft_test.c |
| S3 全量回归 | macOS 本机 `zsh .temp/run_tests2.sh` | 通过 | 2026-12-30 本机 pass=30 fail=0（/tmp/fc_s3_tests.log） |
| S3 搜索态观感 | CUI_SCREENSHOT 冒烟（临时 HOME；中文暗色 o0＋FC_SMOKE_SEARCH=字体/git，截毕还原 /tmp/fc_s3_cfg.bak） | 通过 | /tmp/fc_s3_zh_font.png（编辑器分组联动显形＋仅字体子行）、/tmp/fc_s3_zh_git.png（仅 Git 行）；面包屑与当前页内容不受过滤影响 |
| Windows 7/10/11 | 无对应环境 | 未测试 | — |

顺带修复：冒烟钩子 `FC_SMOKE_PAGE=o` 原直接置 open 标志绕过 `open_options`，草稿为零值内存；已改走正式入口。

## 提交记录

- 2026-12-30 R1 三组提交落本地：`4980b64` feat(ui_settings) 圆角字段与 JSON v4；`4785b0c` feat(options) 生效链与外观页圆角节；`3413fd2` docs(tasks) 0007 决策与 0105 台账。
- 2026-12-30 R2 三组提交落本地：`4bfe398` fix(cui) 派生下限比例化与负半径钳位（含 README 欠账补记）；`9924121` feat(ui) 方寸侧组件半径挂主题；`1247ba7` docs(tasks) R2 收口。

- 2026-12-30 S1 三组提交落本地：`3341f79` feat(i18n) 四文案键与 Git 更名；`d37c44d` feat(options) 两级导航树与面包屑历史；`9ffa075` test(options) 九页布局与历史断言；台账收口 `7bf5597` docs(tasks)。
- 2026-12-30 S2 两组提交落本地：`074d83f` feat(options) 配色表与度量标定（含英文 EOL 更名）；`81bea7d` docs(tasks) 0007 阶段表＋本台账收口。
- 2026-12-30 S3 三组提交落本地：`10f4889` feat(options) 树顶搜索框与页面级过滤；`1c1792b` test(options) 过滤探针与匹配断言；`e6a8655` docs(tasks) 0007 阶段表勾 S3＋本台账收口。
- 2026-12-30 三端推送（用户明确指示）：快进 `5a9c495..e6a8655`（S2/S3 五笔）逐端完成——origin（GitHub）`5a9c495..e6a8655 main -> main`；gitee 同区间；gitcode 同区间且 `Git Hooks Checking [PASSED]`。推后 `git ls-remote <remote> refs/heads/main` 逐端核对，三端指针均为 `e6a8655`，与本地一致，同步完成。
- 2026-12-30 三端推送（用户明确指示）：R1/R2 六笔已随早前批次推齐（远端基线 `86cce3e`）；本次快进 `86cce3e..7bf5597`（S1 四笔）逐端完成——origin（GitHub）`86cce3e..7bf5597 main -> main`；gitee 同区间；gitcode 同区间且 `Git Hooks Checking [PASSED]`。推后 `git ls-remote <remote> refs/heads/main` 逐端核对，三端指针均为 `7bf5597`，与本地一致，同步完成。

## 遗留问题与下一步

- 五刀全部完成；后续仅余 Windows 7/10/11 实机对照（无环境，未测试口径不变）。
- 配色值取自用户提供的 IDEA 本机截图目视取色＋JetBrains New UI 公开基准，非像素级取数（截图原件不在本机可读位置）；如后续在 Windows 实机对照有偏差，微调 options_palette 常量即可。
- 选项窗高度仍随内容自适应，未钉死 0007 提及的 ~720；宽度已定 1000。若实机需要固定高度再议。
- 搜索框设置项级直达、IDEA 齿轮"每项快捷设置"入口：明确不做，见 0007 备选理由。

## 外部参考（如适用）

- 仅作研究：JetBrains IntelliJ IDEA 设置对话框（用户提供的 4 张本机截图）——参考布局/配色体系/交互模式；不复制其代码、图标、文案与品牌元素（AGENTS.md 第四节）。
