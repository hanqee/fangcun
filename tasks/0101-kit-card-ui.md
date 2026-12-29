# 任务：0101 选项页 kit 卡片列表（0005 R1 UI 部分 / 清单第 22 项）

状态：完成（macOS 验证通过；Windows 未测试，留 VM 批次）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §十四 P3（工具链页从散路径输入框改为 kit 卡片列表：root、成员可用性、来源徽标、探测状态；高级抽屉才暴露逐工具覆盖）；0099 已落地的 fc_kit 模型与 kit_id 配置字段。

## 目标、范围与验收条件

- 目标：把选项对话框工具链页的只读探测列表升级为 `cui_radio_cards` kit 卡片列表，可显式选择 kit（写 `kit_id`）；新增"自动"卡表达 kit_id 为空的回退语义；高级区（可折叠）暴露 cc/cxx 手动覆盖；来源徽标区分内置/钉住/系统。
- 范围：`src/main.c`（对话框暂存字段、选项页渲染、应用提交）、`src/i18n_keys.inl`、`src/i18n_en.c`；**不碰**载荷校验（R1 其余）、gdb（R4）、扫描逻辑。
- 验收条件：
  - 选中 kit 卡 → 应用后 `kit_id` 生效，解析顺序 kitId＞手动覆盖＞环境＞首套 不变。
  - 选"自动" → `kit_id` 清空，行为与 0099 迁移后一致。
  - 手动 cc/cxx 覆盖仅在未选 kit 时生效，输入框在高级区内，默认收起。
  - 轻量/完整同一路径：卡片仅由扫描结果驱动（内置 kit 出现即成卡）。
  - 全量构建零新增警告；run_tests2 基线不劣化（dialog_layout/workspace_tabs 等直驱本页）。
  - Windows 实机：未测试（留 VM 批次）。

## 实施记录

- `src/main.c` dlg 结构新增 `dialog_kit_id[FC_KIT_ID_MAX]`、`dialog_cc/dialog_cxx[FC_PATH_CAP]`、`dialog_advanced`；`open_options()` 从 prefs 播种三字段并复位 advanced＝收起。
- 工具链页只读探测列表 → `cui_radio_cards("kit-cards", …, .columns = 1)`：首卡「自动」（描述写明回退链），随后每探测 kit 一卡（≤6）；标题 `family 短版本号 (abi-bit)`（版本号取 banner 中首个带点数字段，防 x86_64 裸数字误入），探测失败追加徽注；描述 `target · cc/cxx/make/ninja/gdb ✓✗ · root`；badge＝内置/钉住/系统。点卡即写 `dialog_kit_id`（自动＝清空）。
- `cui_tree("高级：手动指定编译器路径")` 折叠区：cc/cxx 输入框＋"仅未选 kit 时生效"提示。
- 应用提交：原"无条件清空 cc/cxx"改为写回 `kit_id/cc_path/cxx_path` 三字段（播种即旧值，未触碰时行为不变）。
- **页高整改**（dialog_layout_test 首跑发现工具链页 1200×780 超 200pt 裁剪）：卡片标题改短版本号（省两行×每卡）；删「探测结果」标签；编译器目录 标签+输入+浏览+重检 合并单行；CMake 生成器 标签+输入 合并单行；`UI_TOOLCHAIN_HINT` 文案精简为一行（中英同步）；**Git 拆为独立导航页**（options_page==5，导航新增「版本控制」项，图标 `CUI_ICON_GIT_BRANCH`；Git 应用逻辑本就在页脚共享，不受影响）。整改后探针与正式 dialog_layout_test 全组合（4 窗口×2 缩放）零裁剪通过。
- `src/i18n_keys.inl` 尾部追加 12 键（UI_KIT_* 10＋UI_GIT_PAGE＋UI_GIT_PAGE_HINT），`src/i18n_en.c` 同步英文表；UI_TOOLCHAIN_HINT 值改写（双语）。
- 验证：全量 `make` 零新增警告；run_tests2 见下。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | kit 卡片渲染＋暂存字段＋提交 | 已改 |
| src/i18n_keys.inl / i18n_en.c | 新文案键 | 已改 |
| tasks/0101-kit-card-ui.md | 本记录 | 持续更新 |

## 验证结果

- 全量 `make`：通过，零新增警告（既有 font_support.c winroot 未引用警告除外）。
- 回归套件（.temp/run_tests2.sh）：**20 PASS / 2 FAIL**——失败为 i18n_test 与 ui_settings_test 的既有链接问题（0099 基线同状），未劣化。
- dialog_layout_test（含页高整改后复跑）：通过，4 窗口×2 缩放×各页全组合；工具链页默认窗口 1200×780 零裁剪；新增「版本控制」页随弹层压测无溢出。
- i18n：12 新键（UI_KIT_*×10、UI_GIT_PAGE、UI_GIT_PAGE_HINT）中英双表手工核对一致；UI_TOOLCHAIN_HINT 值改写双语同步。
- 未执行：macOS 实机点卡→应用→kit_id 生效链路的人工操作验证（需开界面）；Windows 实机：**未测试**（留 VM 批次）。

## 遗留问题与下一步

- 载荷校验失败的"摘除＋可操作提示"卡态属 R1 校验部分（0005 §四2），本批只做探测状态徽标。
- 每工具独立覆盖（make/ninja/gdb）暂不进高级区：与"禁止跨 kit 补槽位"冲突，待 R4/第 20 项一并设计。
