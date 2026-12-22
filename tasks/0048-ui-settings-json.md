# 任务：UI 设置迁移至 JSON 格式

状态：部分完成（macOS 已验证；Windows 交叉编译通过、实机未测）

## 目标、范围与验收条件

- 目标：把 `config/ui-settings.txt` 的行号定位格式（现为 v12）替换为 JSON，消除"每加字段涨一版、读写两头改"的迁移负担；顺带解除"路径含换行符无法保存"的硬限制（`src/ui_settings.c` 中 `strchr(folder, '\n')` 检查）。
- 范围：
  - 包含：JSON 格式草案（见下）、`ui_load_settings` / `ui_save_settings` 改用 cJSON 重写、一次性 txt→JSON 迁移、原子写入、`packaging/win/README.txt` 目录约定措辞更新、headless 读写与迁移测试。
  - 不包含：拆分 `settings.json` / `state.json`（recentFolders 暂留同一文件）；`%APPDATA%/fangcun` 旧位置读取链保留不动；Agent 模块运行时 JSON 协议（与配置文件无关）；用户项目的 `CMakeLists.txt`。
- 验收条件：
  1. 保存后重新加载，全部字段往返一致（含中文、空格、换行符路径）。
  2. 现有 v4–v12 各版本 txt 首次启动均能读出并写成 JSON，旧文件改名保留；JSON 优先于 txt 读取。
  3. JSON 缺字段用默认值、未知字段忽略、解析失败回退默认且不崩溃。
  4. 写入过程中强杀进程后，原配置或新配置至少一份完好（tmp + rename 原子性）。
  5. API key 明文存储行为不变（与旧格式一致，UI 提示文案已有）。

## JSON 格式草案

文件：`<安装目录>/config/ui-settings.json`（沿用基名便于识别）。UTF-8，`cJSON_Print` 格式化输出（制表符缩进、冒号后跟制表符）。

```json
{
  "version": 1,
  "language": "zh-CN",
  "theme": "system",
  "textZoom": 0,
  "toolchain": {
    "cc": "", "cxx": "", "cmake": "", "git": "", "generator": "",
    "searchDirs": []
  },
  "editor": {
    "openLastProject": false,
    "encoding": "utf8",
    "eol": "crlf",
    "showLineNumbers": true,
    "fontFamily": "",
    "fontSize": 13,
    "tabSize": 4,
    "useTabs": false,
    "softWrap": true,
    "autoCloseBrackets": true
  },
  "agent": {
    "models": [
      {
        "name": "DeepSeek",
        "provider": "openai",
        "baseUrl": "https://api.deepseek.com/v1",
        "apiKey": "",
        "model": "deepseek-chat",
        "contextWindow": 0
      }
    ],
    "defaultModel": 0
  },
  "recentFolders": []
}
```

约定：

- 枚举一律用字符串，便于用户手改：`language` = `"zh-CN"` / `"en"`；`theme` = `"system"` / `"light"` / `"dark"`；`provider` = `"anthropic"` / `"openai"` / `"custom"`；`encoding` = `"utf8"` / `"gbk"`；`eol` = `"lf"` / `"crlf"`。
- 布尔用 `true` / `false`；`contextWindow` 为 0 表示沿用 `FC_AGENT_CTX_DEFAULT`；`defaultModel` 为 -1 表示无默认。
- 空字符串 = 未配置（编译器路径、字体族等），语义与旧格式各行空值一致；`searchDirs` / `recentFolders` / `models` 为数组，上限仍受 `FC_TOOLCHAIN_DIRS_MAX` / `FC_RECENT_MAX` / `FC_MODEL_MAX` 约束，保存端数组只写非空项（`searchDirs` 位置可能前移，检索语义不受序影响）；读取端超限按解析失败处理。
- `version` 为整数，未来结构变更时递增并保留旧版读取分支；本次为 1。
- `defaultModel` 缺省规则：`models` 非空且缺 `defaultModel` 时取 0；`models` 为空时须缺省或为 -1。
- 格式识别按**内容**而非文件名：跳过首部空白后以 `{` 开头走 JSON 解析，否则走旧行格式解析；`ui_load_settings` 对两种格式同一路径通用，旧测试样例无需改名即可复用。
- 读取校验沿用现值域：`textZoom` -3..5、`fontSize` 6..72、`tabSize` 1..16、`contextWindow` 0..100000000；越界或类型错误按"解析失败"处理（返回 0，用默认值）。

## txt v12 → JSON 字段映射

| 旧格式来源 | JSON 位置 |
| --- | --- |
| `values` 行三整数 | `language` / `theme` / `textZoom` |
| `cc` / `cxx` / `cmake` / `git` / `generator` 行 | `toolchain.*` |
| `toolchain_dirs` 各行 | `toolchain.searchDirs[]` |
| editor 行九整数 | `editor.*`（含 `fontSize` 等 v9 追加项） |
| `font_family` 行 | `editor.fontFamily` |
| v12 `count default` 行 + 每模型六行 | `agent.models[]` / `agent.defaultModel` |
| 尾部 recent-folder 各行 | `recentFolders[]` |
| v10/v11 单 Agent 四行 + 上下文行 | 先按现有代码并入 `models[0]`，再进 JSON |

## 实施要点

- 读写：`ui_load_settings` 改为内容分派（JSON / 旧行格式），`ui_save_settings` 改用 cJSON 建树输出；两者签名不变（`src/ui_settings.h:130-131`），调用方零改动；`ui_settings_path` 文件名改 `.json`（`src/ui_settings.c`）。
- 迁移链：`ui_load_settings_migrating` 顺序为 `config/ui-settings.json` → 同目录 `ui-settings.txt`（v2–v12，读出后写 JSON 成功才把 txt 改名 `.bak`）→ `%APPDATA%/fangcun/ui-settings.txt`（读出后回写 JSON，原文件不动）→ 默认值。
- 原子写入：写 `ui-settings.json.tmp` → `fclose` → 现有 JSON 改名 `ui-settings.json.bak`（覆盖旧 bak）→ `MoveFileExW`（`MOVEFILE_REPLACE_EXISTING`）/ POSIX `rename` 替换；替换失败时从 bak 回滚。
- 依赖：复用 `third_party/cjson`（Makefile `ui_settings.o` 规则补 `-Ithird_party/cjson` 与头依赖）；未新增第三方库。
- 换行符限制解除：保存端删除全部 `strchr(..., '\n')` 拒绝，路径含换行符可正常往返。

## 实施记录

- 2026-12-22：调研现有 v12 行格式与迁移机制（`src/ui_settings.c`），确认 cJSON 已链入主程序；对比 YAML/TOML 后选定 JSON；定稿格式草案与迁移链，未改代码。
- 2026-12-22：实现完成。`src/ui_settings.c` 新增内容分派加载、JSON 解析器（json_string/int/bool/enum/array/model）、cJSON 建树保存与 bak 回滚原子写、同目录 txt 迁移；`ui_settings_path` 改 `.json`；Makefile 补 include；测试扩充（JSON 往返、容错、越界拒绝、txt 兄弟迁移）；`ui_settings_test` 通过；`make` 与 `make CROSS=win` 通过；macOS 冒烟启动 3 秒无报错、生成 `ui-settings.json` 与 `.bak`。
- 2026-12-22：实现修正一处：`json_enum` 键缺省不写出参，调用方须先以当前值播种，否则缺省字段会被临时变量旧值覆盖（语言/主题/编码/换行符四处已按此处理并有测试覆盖）。
- 2026-12-22：提交 `d2d413b`（feat 实现）与 `ab4d5b0`（docs 记录）后，经用户要求执行 `git push <remote> main` 推送 GitHub（origin）、Gitee（gitee）、GitCode（gitcode）三远程，均为 `9f1f934..ab4d5b0` 快进成功；推送后 `git ls-remote` 核对三处 `main` 均为 `ab4d5b0`，无部分失败。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0048-ui-settings-json.md` | 本任务记录与格式草案 | 已生成 |
| `src/ui_settings.c` | JSON 读写、内容分派、txt 迁移与原子写 | 已验证（macOS） |
| `src/ui_settings.h` | 路径注释更新 | 已验证（macOS） |
| `Makefile` | `ui_settings.o` 增加 cjson 头依赖与 include | 已验证（macOS） |
| `tests/ui_settings_test.c` | 往返、容错、迁移、损坏回退用例 | 已验证（macOS） |
| `packaging/win/README.txt` | 目录约定措辞更新 | 已生成 |
| `README.md` | 设置文件位置与迁移说明更新 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1 往返一致 | macOS，clang：`build/ui_settings_test`（含中文/空格/换行路径与模型字段） | 通过 | 测试输出 PASS 行含 "json roundtrip" |
| 2 旧版迁移 | 同上：v2–v12 样例经 `ui_load_settings` 内容分派读取；v12 兄弟 txt 经 `ui_load_settings_migrating` 升级为 JSON 并改名 `.bak`，JSON 优先于损坏 txt | 通过 | 见测试；`build/config/` 冒烟产物含 json 与 bak |
| 3 容错 | 同上：`{"version":1}` 最小文件、未知字段、version 2、坏枚举、越界数字、类型错误、截断、超限数组、空 recent 项、缺 provider、defaultModel 冲突 | 通过 | 见测试 |
| 4 原子性 | Windows 10/11 保存瞬间强杀验证 | 未执行 | 代码路径为 tmp→bak→rename→失败回滚；macOS 冒烟正常 |
| 5 明文 key 不变 | 保存输出走查：apiKey 字段原样写入 JSON | 通过 | `build/config/ui-settings.json` 冒烟产物 |
| 编译 | `make`（macOS clang）与 `make CROSS=win`（llvm-mingw） | 通过 | 仅 main.c 既有 2 条 -Wmissing-braces 警告，无新增 |

## 遗留问题与下一步

- Windows 10/11 实机：首次启动的 txt→JSON 迁移与保存瞬间强杀的原子性（验收项 4）未执行，需在目标机上按本记录步骤补测；Windows 7 无环境，标未测试。
- 若后续要做 `settings.json` / `state.json` 拆分，`version` 字段已预留结构演进空间，本任务不实施。
- 旧 ZIP 发行包不含本次变更，需重新 `make package-win` 后生效。

## 外部参考（如适用）

- 仅作研究：Winc 发行目录（`data/` 与配置分离、NOTICE 聚合）已在上轮讨论中记录，本任务不引入其结构。
