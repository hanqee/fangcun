# 决策 0003：界面文案采用语言注册表与回退链（Java i18n 语义，非载体照搬）

状态：已采纳（P1、P2、P3 已实施）；P4 见文末阶段计划。
关联任务：`tasks/0070-i18n-core-p1.md`、`tasks/0071-i18n-format-p2.md`、`tasks/0072-i18n-locale-p3.md`

## 背景与问题

方寸C 原先把界面文案放在 `src/ui_settings.c` 的两张按位置对齐的 `const char *[]` 表（zh／en）里，用 `ui_text(ui_language, ui_text_key)` 查表。存在三个问题：

1. 键枚举与两张表分散维护，位置对齐靠人工，新增键要同步改三处，易错位；
2. 语言被硬编码为两种（`UI_ZH_CN`／`UI_EN` 枚举），无法让用户安装第三种语言包；
3. 取文案必须显式传语言参数，运行时"当前语言"这一概念没有归属层。

讨论中提出的目标：借鉴 Java `ResourceBundle` 的**语义**（按键查资源、按 locale 选包、缺失逐级回退、只驻留活动包），但不照搬其**载体**（字符串键、properties 文件、反射加载），因为方寸C 是单二进制 C 程序、目标机房内存 <50MB、需离线运行。

## 决定

### 1. 五部件对照（取语义，不取载体）

| Java i18n | 方寸C 对应物 | 载体 |
| --- | --- | --- |
| 字符串键（`"file.save"`） | `ui_text_key` 枚举 | `src/i18n_keys.inl` X-Macro 清单展开生成 |
| `ResourceBundle`（每 locale 一份） | `fc_bundle`（code／native_name／table／dynamic） | C 静态数组，编译期进二进制 |
| bundle 命名约定（`_zh_CN.properties`） | X-Macro 清单 `X(NAME, "中文")` | 中文名即 zh 基础文案，枚举与 zh 表同源生成 |
| `ResourceBundle.getBundle()` 选择 | `fc_bundle_activate()` 切换活动包指针 | 只驻留活动包引用的那张表，其余语言不占运行时内存 |
| parent chain 回退 | `fc_text()`：活动表 NULL 项 → 英语 base → `""` | 两级回退，纯查表无分配 |

### 2. 单一事实来源：X-Macro 清单

`src/i18n_keys.inl` 每行 `X(键名, "中文文案")`：

- `src/i18n.h` 展开为 `ui_text_key` 枚举（尾项 `UI_TEXT_COUNT`）；
- `src/i18n_zh.c` 展开为指定初始化器表 `[键名] = "中文文案"`；
- 枚举与中文表由同一清单生成，结构上不可能错位；**只允许在文件末尾追加**新键（枚举值即序列化身份的前提不依赖此规则，但追加保持 diff 干净）。
- `src/i18n_en.c` 是独立文件，用相同 `[键名]` 指定初始化器对齐；漏译项为 NULL，自动走回退链。

### 3. 回退链与空串契约

`fc_text(key)`：越界→`""`；活动表 NULL→英语表；英语仍 NULL→`""`。调用方永远拿到非 NULL 字符串，可直接渲染。

### 4. 品牌文字不可翻译

标题栏品牌固定为 **方寸C/C++**／**Fangcun C/C++**（`fc_brand_title()`，活动语言 code 以 `zh` 开头取中文形）。品牌是标识而非文案，不进键清单、不进语言包，遵守 AGENTS.md 命名约束。

### 5. 旧 API 兼容

`ui_text(ui_language, key)`／`ui_result_text(ui_language, result)` 保留为按语言直查内置表的测试接口，生产代码一律走 `fc_text`／`fc_result_text`。`main.c` 以 `#define T(a, key) fc_text(key)` 垫片过渡，后续阶段逐文件替换后删除。

### 6. `fc_result` 映射按下标

`fc_result` 定义于 `single_file.h`，约定只追加；`result_key()` 表同样按下标对应，越界落 `UI_RESULT_UNKNOWN`。

### 7. 占位符语法（P2 定稿）

带参数的文案不再使用 printf 转换符，改用受限占位符，由 `fc_format(out, cap, key, ...)` 填充：

- `{N}`：第 N 个参数，字符串；`{N:d}`：整数（十进制）。N 取 0–7。
- 参数按模板中索引**首次出现顺序**、自 0 起连续升序提供；同一索引可重复使用（只消费一次实参）。
- 非法情形一律按原文输出、绝不解释：乱序首现（如 `{1}` 先于 `{0}`）、复用改型（如 `{0}` 后再 `{0:d}`）、缺右括号、索引越界、`{` 后非数字。
- 因此用户安装的语言包字符串不可能携带 `%n` 等 printf 攻击面；截断时落在 UTF-8 序列中间的残缺字节整段丢弃，输出恒为完整字符序列。
- zh 与 en 表同键的占位符序列必须一致，由 `tests/i18n_test.c` 全表扫描保证；语言包作者不得改动某索引的参数类型。

### 8. 语言偏好与系统侦测（P3 定稿）

- `ui_settings` 存 `lang_code[16]`（locale code 字符串），空串＝跟随系统；磁盘 JSON 的 `language` 字段本就是 code 字符串，版本升为 2（1 仍可读取）。二进制降级时旧版按枚举校验拒绝未知/空值属可接受降级；卸载语言包后配置原样保留，重装即恢复。
- 启动激活链：`fc_bundle_find(lang_code)` → `fc_bundle_find(fc_locale_default_code())` → 第一个内置包。`fc_bundle_find` 先不区分大小写精确匹配（`'-'`/`'_'`/`'.'` 等价），再按主语言子标签前缀匹配（`en-US`→en、`zh-Hans-CN`→zh-CN）。
- `fc_locale_default_code` 平台实现：Windows 用 `GetUserDefaultUILanguage`（Win7 起可用，中文→`zh-CN`，其余→`en`）；macOS 用 CoreFoundation `CFLocaleCopyCurrent`（纯 C 调用，不引 ObjC 编译单元）；其他平台读 `LC_ALL`/`LC_MESSAGES`/`LANG`。返回原始 locale 串，由 `fc_bundle_find` 归一，因此 P4 装包后无需改侦测代码。
- 设置页语言列表遍历 `fc_bundle_count()/fc_bundle_at()`，首项固定为“跟随系统”；P4 语言包注册后自动出现在列表中。
- `ui_lang_names` 仅保留给 v2–v4 旧格式 txt 的整数下标映射。

## 未采用的方案

- **全部文本进外部文件（properties／JSON 常驻）**：违背只驻留活动包、离线轻量、键编译期校验的目标；外部文件只留给可选语言包层。
- **gettext（.po/.mo）**：引入 msgfmt 工具链与运行时解析库，两种语言规模下收益为负；Windows 7 兼容成本高。
- **DLL／插件式语言包**：跨平台加载、签名与崩溃面都远超单 JSON 文件方案。
- **完全照搬 Java（字符串键+反射+parent locale 链如 zh_Hans_CN）**：C 里反射不存在，字符串键失去编译期检查；方寸当前语言粒度到 `zh-CN`／`en` 即可，locale 细粒度解析等真实需求出现再谈。
- **RTL、复数规则、字体包**：本期明确排除。

## 未来语言包形态（P4 预留）

- 单个 UTF-8 JSON 文件，放置于 `<安装目录>/locales/<code>.json`，建议上限 256KB；
- schema：`{"pack":1, "code":"…", "native_name":"…", "texts":{"键名":"译文", …}}`，键名→枚举经 `i18n_keys.inl` 生成的静态索引表匹配，未知键忽略并记日志；
- 加载后构造 `dynamic=1` 的 `fc_bundle` 注入注册表，回退链不变（未译→en→空串）；
- 语言偏好持久化改用 code 字符串（P3），使二进制降级或语言包卸载时配置不至错位。

## 阶段计划

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| P1 | 文案清单迁移＋zh/en 表＋注册表＋`fc_text`＋T 宏垫片＋品牌函数＋i18n 测试 | 已完成 |
| P2 | `{0}` 占位格式化（`fc_format`），替换运行期拼接文案 | 已完成 |
| P3 | 语言偏好存 code 字符串＋OS locale 侦测（`GetUserDefaultUILanguage`／`CFLocaleCopyCurrent`）＋设置页动态语言列表 | 已完成 |
| P4 | JSON 语言包加载与安装/卸载入口 | 未开始 |
| P5 | 清理 T 宏垫片，全部直调 `fc_text` | 未开始 |

## 验证门槛

每阶段以 `tests/i18n_test.c`（完整性、回退链、越界防护、品牌）＋全量 UI 回归矩阵为准；宣称某语言可用前须截图核对CJK 与英文混排渲染，不以查表通过代替视觉验收。
