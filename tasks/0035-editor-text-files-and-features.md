# 任务：编辑器支持任意文本文件，并按 OpenIDEA 逻辑落地七项编辑器功能

状态：进行中

## 目标、范围与验收条件

- 目标：
  1. 编辑器不再仅限 `.c`/`.cpp`：一切文本类文件都应能打开编辑，`.h` 头文件必须有语法高亮；
  2. 按用户给定的优先级实现小熊猫 C++ 的七项功能，交互逻辑参考 OpenIDEA（`~/codes/openidea`，仅研究行为与设置结构，不搬运代码，遵守 AGENTS.md 第四节）：
     | # | 功能 | 紧要度 | 结论 |
     | --- | --- | --- | --- |
     | 1 | 启动时打开上次项目 | ★★★ | ~~可实现：设置项＋启动流程跳过欢迎页~~ 2026-12-22 用户推翻：任何时候先显示欢迎页，自动重开行为已移除（见任务 0036） |
     | 2 | 默认编码（UTF-8/GBK） | ★★★ | 可实现：打开/保存做转码（POSIX iconv／Win32 CP936） |
     | 3 | 默认换行符（LF/CRLF） | ★★ | 可实现：打开检测、保存按文档 EOL 写出 |
     | 4 | 行号显示 | ★★★ | CUI 编辑器本有行号槽，补设置开关 |
     | 5 | 代码折叠 | ★★ | 阻塞：CUI `cui_code_editor` 无折叠 API，需大改 third_party/cui，待用户决策 |
     | 6 | 自动补全触发字符 | ★★ | 阻塞：CUI 编辑器无补全引擎，触发字符无从谈起，待用户决策 |
     | 7 | 状态栏光标位置 | ★★ | 可实现：`cui_code_editor_result.line/column` 接状态栏 |
- 范围：`src/single_file.h/c`（语言枚举、打开/保存、转码、EOL）、`src/single_file_win.inc`（Windows 写出缓冲）、`src/main.c`（文件对话框过滤、文件树、编辑器接线、状态栏、启动流程、设置对话框编辑器页）、`src/ui_settings.h/c`（v8 设置项与文案）、`Makefile`（Darwin 链接 iconv）、相关测试。
- 验收条件：
  - 打开 `.h`/`.txt`/`.md` 等文本文件可编辑、`.c`/`.cpp`/`.h` 有高亮、纯文本无着色；二进制文件被拒绝并提示；
  - 头文件/文本文件点编译运行时给出明确"不支持"提示，不误编译；
  - 勾选"启动时打开上次项目"后重启直接进工作区；关闭则回欢迎页；
  - 编码/换行符设置对新开与新建文档生效，GBK 文档保存后字节仍为 GBK；
  - 行号开关生效；状态栏显示 行/列；
  - `make` 与全部既有测试通过，新增回归覆盖新行为。

## 实施记录

- 2026-12-21：建记录；OpenIDEA 行为研究（设置页路径、默认值、交互）由研究子代理执行，结论见下节。

### OpenIDEA 研究结论（仅行为参考）

研究说明：本地 `~/codes/openidea` 克隆为空目录（无提交），研究子代理改为通过 GitHub 只读分析 `l0ng-ai/openidea` main 分支；该项目实为 Rust(Tauri)＋TypeScript/CodeMirror，非 C++/Qt，结论仅取行为与交互逻辑，无任何代码或素材搬运（AGENTS.md 第四节）。

| # | OpenIDEA 行为 | 方寸现状 | 对齐结论 |
| --- | --- | --- | --- |
| 1 | "Reopen projects on startup" 默认开；上次目录不存在则跳过、留在欢迎页；显式启动参数优先 | 默认开；`fc_is_directory` 校验后直接进工作区，否则欢迎页 | 已对齐 |
| 2 | 行号全局开关，默认显示，不分文件类型 | 全局开关，默认开 | 已对齐 |
| 3 | 编码：先按 UTF-8 解码，失败才落到层级 fallback；状态栏显示编码（含 BOM 后缀），点击可"重新加载/转换" | 打开先严格校验 UTF-8，失败按默认编码（GBK）转码；状态栏显示 UTF-8/GBK | 解码策略已对齐；状态栏点击换码/重载为后续项 |
| 4 | 换行符默认 System-Dependent，仅作用于新文件；已有文件保留自身 EOL；状态栏可点击切换 | 默认 LF（Windows 上应为 CRLF），仅新建文档取默认；已有文件检测保留 | 已对齐；状态栏点击切换为后续项 |
| 5 | 状态栏 `行:列`（1 基），有选区追加字符/行数统计，点击打开 Go to Line | 显示 `行 %d, 列 %d`（1 基） | 基本对齐；选区统计与点击跳转列为后续项 |
| 6 | 折叠由 CodeMirror fold 服务＋语义区域（region 标记、import 块等）计算，chevron 画在行号槽 | CUI 无折叠 API | 维持阻塞结论，需大改 cui_code_editor |
| 7 | 设置中**没有**触发字符输入框：触发字符硬编码（`.`、`::`、`->` 等）＋接受 LSP server 的 triggerCharacters；只有"边打字边提示"开关 | CUI 无补全引擎 | 维持阻塞结论；未来接 clangd 后按"硬编码＋server 声明"实现，无需做配置 UI |
| 8 | 任意文本可开：散文件进轻量编辑模式（不记入 recent）；未知类型按纯文本，可覆写文件类型 | 文件树/对话框任意文本文件可开，FC_TEXT 不着色 | 已对齐；按文件覆写类型列为后续项 |

设置页组织：左侧页面树＋右侧表单，Editor 下分 General/Code Style/File Encodings 等子页。方寸按自身规模合并为"编辑器"单页（开关＋两组分段控件），符合"复刻操作逻辑而非复刻页面层级"的取舍。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/single_file.h` | 语言枚举扩展（FC_HEADER/FC_TEXT）、`fc_encoding`/`fc_eol`、文档编码字段与新接口声明 | 已验证（macOS） |
| `src/single_file.c` | `fc_lang_of`/`fc_editor_lang`/`fc_lang_buildable`；打开：BOM 剥离、CRLF 检测、严格 UTF-8 校验、GBK 回退转码、内存统一 UTF-8+LF；保存：按文档 EOL/编码转码写出；编译运行守卫返回 FC_UNSUPPORTED | 已验证（macOS，iconv） |
| `src/single_file_win.inc` | Win32 `fc_transcode`（CP936↔CP_UTF8 严格模式）、保存写出缓冲 | 未测试（无 Windows 环境） |
| `src/ui_settings.h` | v8 设置字段（open_last_project/default_encoding/default_eol/show_line_numbers）与新文案键 | 已验证 |
| `src/ui_settings.c` | `fangcun-ui-v8` 读写（编辑器行为行）、v7 及更早升级取默认值、范围校验、中英文案 | 已验证 |
| `src/main.c` | 打开对话框去 `.c;cpp` 过滤、文件树点击任意文件、编辑器语言映射与行号开关、状态栏（语言/行列/编码/EOL）、启动直接重开上次项目、设置对话框新增"编辑器"页、冒烟钩子 `FC_SMOKE_PAGE=f<路径>` | 已验证（macOS 截图） |
| `Makefile` | Darwin 分支链接 `-liconv` | 已验证 |
| `tests/single_file_test.c` | 新增：语言识别、头文件/文本打开、二进制拒绝、CRLF/BOM/GBK 往返、不可构建守卫 | 通过 |
| `tests/ui_settings_test.c` | 新增：v8 编辑器行往返、v7 升级取默认、越界值拒绝 | 通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| `.h`/`.txt` 可打开、`.c`/`.cpp`/`.h` 高亮、文本无着色 | macOS 截图（CUI_SCREENSHOT 冒烟） | 通过 | `/tmp/fc_shot_h.png`（util.h 关键字着色＋Header）、`/tmp/fc_shot_c.png`（main.c C 着色＋C）、`/tmp/fc_shot_txt.png`（README.txt 无着色＋Text，中文正常） |
| 二进制拒绝、非法编辑不破坏文档 | `single_file_test`（macOS） | 通过 | 含 NUL 字节文件返回 FC_INVALID |
| 头文件/文本点编译运行不误编译 | `single_file_test` | 通过 | FC_UNSUPPORTED 断言 |
| 启动直接重开上次项目 | 无冒烟变量重启实测 | 曾通过后移除 | 2026-12-22 用户要求"任何时候先显示欢迎页"，行为在任务 0036 中删除，设置字段保留为 reserved |
| 编码/换行符设置页 | macOS 截图 | 通过 | `/tmp/fc_shot_o2.png`：编辑器页含两开关＋UTF-8/GBK、LF/CRLF 分段控件 |
| GBK 与 CRLF 保存字节正确 | `single_file_test`（iconv 往返） | 通过 | 断言磁盘字节等于预期 GBK/CRLF 序列 |
| 行号开关、状态栏 行/列/编码/EOL | 截图＋编辑器回调接线 | 通过 | 状态栏显示 "行 1, 列 1 UTF-8 LF"；行号关闭路径经 `no_line_numbers` 选项 |
| 设置 v8 读写与旧版升级 | `ui_settings_test` | 通过 | PASS 行含 "v8 editor line" |
| 全量回归 | `make`＋7 项测试（single_file、ui_settings、git_status_parse、panel_close_id、main_layout、menu_dialog_close、workspace_tabs，macOS） | 通过 | 全部 PASS |
| Windows 侧转码/保存 | 无 Windows 7/10/11 环境 | 未测试 | 待目标机验证，见遗留 |

## 遗留问题与下一步

- 功能 5（代码折叠）与 6（自动补全触发字符）：CUI 1.5.0 的 `cui_code_editor` 没有折叠标记与补全弹窗的任何 API（cui.h:2027-2041 选项仅 lang/尺寸/tab/只读/行号/占位/标记范围）。实现需要在 third_party/cui 内新增行折叠与补全浮层两套机制，属大改，未随本任务启动，待用户确认优先级。
- 补全路线（用户已提出借鉴 CodeLite）：CodeLite 为 GPLv2+／C++／wxWidgets，其 LSPClient 插件代码不可直接移植；拟只读研究其 clangd 生命周期与补全交互，方寸按 LSP 规范自研 C 客户端（cJSON MIT＋现有 process.c），第一阶段诊断＋悬停（可借 marks API 不改编辑器），第二阶段补全弹窗（届时评估 CUI 改动）。触发字符按 OpenIDEA 结论实现为"硬编码＋LSP server 声明"，不做配置 UI。
- 按 OpenIDEA 对照的后续小项：状态栏编码/换行符点击切换（重新加载 vs 转换）、选区字符统计、点击行列打开 Go to Line、按文件覆写文件类型。
- Windows 侧 CP936 转码与保存路径未测试（无目标机环境）。
- 编码转换的失败策略（非法字节序列）与 BOM 处理，实施时按"检测→按默认编码回退"记录。

## 外部参考（如适用）

- OpenIDEA（GitHub `l0ng-ai/openidea`，main 分支，只读研究；本地 `~/codes/openidea` 克隆为空目录未能使用）：设置页结构、编码/换行符/行号/状态栏/折叠/补全触发行为参考，仅研究，无内容搬运。标注：**仅作研究**。
- 小熊猫 C++（RedPanda-CPP）：功能清单来源（用户表格），仅行为参考。

## 提交记录

- 2026-12-22 分组提交（本地 main）：
  - `d7dc578` feat(single_file): 支持打开任意文本文件并实现编码与换行符转码（`src/single_file.h/c`、`src/single_file_win.inc`、`Makefile`、`tests/single_file_test.c`）
  - `25636bc` feat(settings): 设置文件升级 v8，新增编辑器行为字段与关闭文件夹文案（`src/ui_settings.h/c`、`tests/ui_settings_test.c`）
  - `efde435` feat(ide): 编辑器功能接线、启动必进欢迎页与关闭文件夹，修复欢迎页点击归属（`src/main.c`、`tests/panel_close_id_test.c`，含任务 0036 改动，同文件交叠无法拆分）
- 2026-12-22 推送 `main`（3f4ea55..ac7e559，均快进成功）：origin→GitHub hanqee/fangcun、gitee→azureroots/fangcun、gitcode→azureroots/fangcun；最终提交哈希 `ac7e559`。
