# 任务：i18n P2（fc_format 占位格式化）

状态：已完成（验收条件已实际验证）

## 目标、范围与验收条件

- 目标：带参数的界面文案从 printf 转换符（`%d`／`%s`）迁移到受限位置占位符，消除"把语言包字符串当格式串"的注入面，允许译文自由调整参数位置。语法契约见 `docs/decisions/0003-i18n-resource-bundles.md` 第 7 节。
- 范围（本次）：
  - `src/i18n.h/.c` 新增 `fc_format(out, cap, key, ...)`：`{N}` 字符串、`{N:d}` 整数，至多 8 参；非法占位符原样输出；截断落在 UTF-8 序列中间时整段丢弃残缺序列；
  - `src/i18n_keys.inl`／`src/i18n_en.c`：19 个含参数键全部改为占位符形态；新增 `UI_OPEN_URL_REJECT`（原"预览: url"拼接）与 `UI_CLONE_START_FAIL`（原"克隆失败: 原因"拼接）两键，总数 345→347；
  - `src/main.c`：15 处模板 `snprintf` 改 `fc_format`，2 处运行期拼接改单键模板；`change_language` 重渲染时对无法重放参数的占位符模板保留旧文案；
  - `tests/i18n_test.c` 新增第 7/8/9 组；`tests/workspace_context_menu_test.c` 期望串构造改用 `fc_format`。
- 不包含：语言偏好字符串化（P3）、JSON 语言包加载（P4）、消息参数记账后重渲染（P5 候选）。
- 验收条件：
  1. 两张内置表不再含任何 `%d`／`%s`，同键占位符序列一致（测试全表扫描）；
  2. `fc_format` 覆盖：整数／字符串／双参数／索引复用／乱序首现原样输出／复用改型原样输出／NULL 字符串参数按空插／UTF-8 边界截断／cap=0 不写不崩；
  3. 迁移前后各调用点渲染文案一致（中文默认语言下与旧 snprintf 输出逐字相同）；
  4. `make` 无新增警告，18 个测试全绿。

## 实施记录

- 占位符类型放在模板里（`{N}`／`{N:d}`）而非调用点，使语言包作者可见并须保持类型；变长实参按占位符首现顺序消费，故要求索引升序连续首现，乱序一律原样输出（不做静默错配）。
- 弃选方案：C99 位置参数 `%1$d`——MSVCRT（Windows 7）不支持；全部参数转字符串——调用点需为整数增设临时缓冲，噪音大于收益。
- 两个标签拼接点各归一个新键，而非继续双参数：`预览：{0}`／`克隆失败：{0}`，冒号位置交由译文决定。
- `change_language` 的占位符模板分支保留旧语言消息文本，替代原先渲染出裸 `%s` 的既有缺陷；带参消息的参数记账留待后续。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/i18n.h` | `fc_format` 原型与语法契约注释 | 已验证 |
| `src/i18n.c` | 占位符解析、参数槽、UTF-8 截断修剪 | 已验证 |
| `src/i18n_keys.inl`／`src/i18n_en.c` | 19 键占位符化＋2 新键（347 键） | 已验证 |
| `src/main.c` | 15 处 `fc_format` 迁移、2 处拼接改键、语言切换保护 | 已验证 |
| `tests/i18n_test.c` | 第 7 组占位符一致性、第 8 组格式化行为、第 9 组截断 | 已验证 |
| `tests/workspace_context_menu_test.c` | 删除对话框期望串改走 `fc_format` | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 表内无 printf 残留＋zh/en 序列一致 | `tests/i18n_test.c` 第 7 组全表扫描；macOS clang -std=c99 | 通过 | `PASS: i18n core (347 keys, completeness + fallback + brand + format)` |
| fc_format 行为 | 同上第 8／9 组（动态 ja 表构造乱序、改型、复用、NULL、截断用例） | 通过 | 断言全过；截断用例确认残缺 UTF-8 尾序列整段丢弃 |
| 渲染文案不变 | 迁移采用同位替换；`workspace_context_menu`（删除对话框文案）、`workspace_tabs`（PROJECT_CREATED 键）回归 | 通过 | 测试矩阵内通过 |
| 构建与全量回归 | `make -j2`＋18 测试矩阵（`ui_settings_test` 需 `HOME=<临时目录>`，见 0070 备注） | 通过 | `PASS=18 FAILED: none` |

## 遗留问题与下一步

- 本任务提交：`d625995 refactor(i18n): 带参文案改用受限占位符 fc_format 填充`（未推送远端）。
- 带参数消息在切换语言时保留旧语言文本（`change_language` 占位符分支），彻底解决需按 `last_message_key` 记账参数并在切语言后重放，属 P5 清理项。
- `UI_CLONE_START_FAIL` 的克隆失败原因仍是硬编码英文（内部诊断文本），本地化在 Agent／Git 错误文本统一梳理时处理。
- 语言包（P4）加载时需校验包内占位符与 zh 键类型兼容，校验器未实现。

## 外部参考（如适用）

- 占位符思路参照 Java `MessageFormat` 的位置参数语义，仅借鉴概念，未复制代码。
