# 任务：i18n P3（语言偏好 code 化与系统 locale 侦测）

状态：已完成（macOS 验收条件已实际验证；Windows 侦测分支仅交叉编译验证，运行未测试）

## 目标、范围与验收条件

- 目标：语言偏好从枚举下标改为 locale code 字符串持久化，首启或“跟随系统”时侦测 OS 界面语言，设置页语言列表改为遍历注册表，为 P4 语言包安装后自动出现在选择列表铺路。语义契约见 `docs/decisions/0003-i18n-resource-bundles.md` 第 8 节。
- 范围（本次）：
  - `src/ui_settings.h`：`ui_language language` 字段替换为 `char lang_code[16]`（空串＝跟随系统）；
  - `src/ui_settings.c`：JSON 版本 1→2（仍接受 1）；`language` 按字符串宽松读取（未知 code 保留不判坏档）；v2–v4 txt 旧格式整数下标经 `ui_lang_names` 映射为 code；保存校验移除枚举检查；
  - `src/i18n.h/.c`：新增 `fc_bundle_count/at/find` 与 `fc_locale_default_code`（Win：`GetUserDefaultUILanguage`；macOS：CoreFoundation `CFLocaleCopyCurrent`，纯 C 无 ObjC 单元；其他：`LC_ALL/LC_MESSAGES/LANG`）；
  - `src/main.c`：启动激活链（偏好→OS→内置默认）；`change_language` 改收 `fc_bundle*`（NULL＝跟随系统）；设置页语言段控件动态列表＋“跟随系统”首项；
  - 新键 `UI_LANG_AUTO`（跟随系统／System default），总键数 347→348；
  - `Makefile`：macOS 链接补 `-framework CoreFoundation`。
- 不包含：JSON 语言包加载与安装入口（P4）；`UI_ZH_LABEL`/`UI_EN_LABEL` 旧键清退（P5，现无人引用但保留）。
- 验收条件：
  1. 默认偏好为跟随系统；跟随态不写入 code；
  2. 旧配置（JSON v1 的 `"language":"zh-CN"/"en"`、txt v2–v4 的整数下标）升级后行为与语义一致；
  3. 未知语言 code 保留原值且激活链安全回退（语言包卸载场景）；
  4. `fc_bundle_find` 覆盖大小写／`'_'` 等价／主子标签匹配与拒绝用例；
  5. `make -j2` 与 `CROSS=win` 下 i18n.c／ui_settings.c 编译零警告；18 测试矩阵全绿。

## 实施记录

- 磁盘格式此前已写 code 字符串，本次仅将内存字段换成 code，故 JSON 只需版本 2 标记宽松语言读取；版本 1 文件继续可读。
- 跟随系统语义定为空串而非 `"auto"` 字面量：配置里留空即“未显式选择”，P4 装包后同一链自动适配新 code。
- macOS 侦测选 CoreFoundation C API 而非新增 ObjC 编译单元，避免为一个函数引入 `-x objective-c` 规则；Windows 分支只调用 Win7 即可用的 API。
- `fc_bundle_find` 匹配次序：先整体精确（归一大小写与分隔符），再主语言子标签前缀；`zh-Hans-CN`、`zh_TW`、`EN` 均能命中。
- 设置页列表容量：段控件数组上限 8 语言＋跟随系统；`fc_bundle_count()` 超限时截断显示（P4 如需更多再扩容）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h` | `lang_code[16]` 字段（v14 语义） | 已验证 |
| `src/ui_settings.c` | JSON v2 读写、txt v2–v4 下标映射、宽松语言校验 | 已验证 |
| `src/i18n.h`／`src/i18n.c` | 注册表遍历、`fc_bundle_find`、`fc_locale_default_code` | 已验证（macOS 运行；Windows 仅编译） |
| `src/main.c` | 启动激活链、`change_language(fc_bundle*)`、动态语言列表 | 已验证 |
| `src/i18n_keys.inl`／`src/i18n_en.c` | `UI_LANG_AUTO` 新键（348 键） | 已验证 |
| `Makefile` | macOS 补 CoreFoundation 链接 | 已验证 |
| `tests/ui_settings_test.c`／`tests/dialog_layout_test.c`／`tests/i18n_test.c` | 断言换算＋第 10 组注册表/侦测测试 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 默认跟随系统＋JSON v2 往返＋旧 v1 读取 | `tests/ui_settings_test.c`（macOS clang，HOME 隔离） | 通过 | 矩阵 `ok: ui_settings` |
| txt v2–v4 下标→code 映射 | 同上（`fangcun-ui-v2/v3/v4` 夹具断言 `lang_code=="en"/"zh-CN"`） | 通过 | 同上 |
| 未知 code 保留＋版本 3 拒绝 | 同上（`"language":"fr"` 读回保留；`version:3` 拒绝） | 通过 | 同上 |
| `fc_bundle_find` 匹配矩阵与侦测不崩 | `tests/i18n_test.c` 第 10 组 | 通过 | `PASS: i18n core (348 keys, ... registry)` |
| 全量回归 | `make -j2` 无警告＋18 测试矩阵 | 通过 | `PASS=18 FAILED: none` |
| Windows 侦测分支 | `x86_64-w64-mingw32-clang -Wall -Wextra` 编译 i18n.c／ui_settings.c | 编译通过（运行未测试） | 两个 .o 生成无警告；Win7/Win10/Win11 实机行为未验证 |
| 首启跟随系统真实切换 | macOS 改系统语言后启动应用 | 未执行 | 待人工验收（自动化矩阵不覆盖 OS 级开关） |

## 遗留问题与下一步

- 本任务提交：`6fb5700 feat(i18n): 语言偏好改存 locale code 并接入系统语言侦测`（未推送远端）。
- Windows 下 `GetUserDefaultUILanguage` 分支与 macOS 首启跟随行为未在实机验证，标为“未测试”。
- `UI_ZH_LABEL`／`UI_EN_LABEL` 已无引用，P5 清退；段控件 8 语言上限在 P4 视需要扩容。
- P4：JSON 语言包（`<安装目录>/locales/*.json`、`pack:1`、key_index 校验、≤256KB）加载后注入注册表，即可复用本次的列表与查找链。

## 外部参考（如适用）

- 不适用：本次未引入外部代码或素材；locale 匹配语义参照 BCP 47 主语言子标概念独立实现。
