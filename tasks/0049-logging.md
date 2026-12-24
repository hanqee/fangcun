# 任务：全局诊断日志与隐藏开发者模式

状态：代码完成（macOS 验证通过；Windows 运行时未测试）

## 目标、范围与验收条件

- 目标：为方寸C 增加文件日志能力，使在 Windows 7/10/11 上实测出的问题（进程调用失败、工具链侦测、配置迁移、崩溃）能留下可带回开发机分析的证据；日志默认零足迹，通过隐藏手势开启。
- 范围：
  - 阶段一：`src/log.c` 日志核心（级别、轮转、逐条落盘、会话标记）+ 环境变量开关 `FANGCUN_DEV`／`FANGCUN_LOG_LEVEL` + `fc_process_run`／`fc_process_run_live` P0 埋点。
  - 阶段二：帮助→“关于方寸”连点 7 次切换开发者模式；开发者子菜单（日志级别、打开日志位置、关闭）；状态持久化进 `config/ui-settings.json` 的 `developer` 块（缺省键向后兼容，不升版本号）。
  - 阶段三：P1/P2 埋点（toolchain、single_file、git 语义、agent 请求生命周期、字体回退、配置迁移、会话启停）。
  - 不包含：日志查看面板、UI 错误提示改造、按进程隔离日志文件。
- 验收条件：
  1. `FANGCUN_DEV=1` 启动（或开发者模式开启）后运行编译/Git 命令，`<安装目录>/logs/fangcun.log` 出现含命令行、cwd、退出码、耗时、输出摘要的记录；关闭时不创建日志目录。
  2. 每条日志落盘（fflush），进程崩溃后已写行仍在；日志头部可判断上一次会话是否异常结束。
  3. 日志超 1 MiB 时启动轮转，最多保留 2 份历史。
  4. 安装目录不可写时降级写系统临时目录，日志首行标注实际路径。
  5. 连点“关于方寸”7 次开启开发者模式并有文案反馈；再连点 7 次关闭；开启状态与级别重启后保持；旧 JSON 配置（无 developer 块）读取不受影响。
  6. 日志与配置均不出现 API key。
  7. macOS 本机与 `make CROSS=win` 交叉编译均通过；Windows 运行时行为在未实测前标记“未测试”。

## 实施记录

- 2026-12-22 方案确认：日志核心自建（无第三方依赖）；开关优先级 环境变量 > config > 默认关闭；触发载体为帮助→关于方寸连点（3 秒窗口、7 次）；开启后帮助菜单出现“开发者”子菜单并可显式关闭；配置文件沿用 JSON v1 可选键，不升版本。
- 阶段一：新增 `src/log.h`/`src/log.c`；`src/process.c` 两平台在 `fc_process_run_live` 收敛点埋点；`src/main.c` 启动/退出接线；Makefile 增加 `log.o`；`tests/log_test.c` 验证格式、级别过滤与进程埋点。
- 阶段二：`ui_settings` 增加 `dev_mode`/`log_level` 字段与 JSON `developer` 块读写；“关于方寸”连点计数与提示文案；开发者子菜单；中英文案入双目录。
- 阶段三：toolchain／single_file／git／agent／font／配置迁移埋点；Agent 仅记 endpoint、模型、状态码与 HTTP 错误，禁记密钥。
- 交叉编译复查暴露 `src/agent.c` 既有缺陷：Windows `agent_http_stream` 中 `if (!con) goto done` 时 `req` 尚未声明初始化，`done:` 会对不确定值调用 `WinHttpCloseHandle`。已将 `HINTERNET req = NULL;` 声明提前到首次 `goto done` 之前（最小修复，非本任务功能变更）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/log.h` / `src/log.c` | 日志核心：初始化、级别、轮转、逐条落盘、会话标记 | macOS 验证通过；Windows 未测试 |
| `src/process.c` | P0 进程埋点（命令、cwd、退出码、耗时、输出摘要） | macOS 验证通过；Windows 未测试 |
| `src/main.c` | 环境变量开关接线、启停日志、连点手势与开发者子菜单 | 日志链路通过；连点手势未做 GUI 手动验证 |
| `src/ui_settings.c` / `.h` | `developer` 配置块持久化、开发者菜单文案（中英文案目录） | 单测通过 |
| `src/toolchain.c` / `src/single_file.c` / `src/git.c` / `src/agent.c` / `src/font_support.c` | P1/P2 语义埋点 | 编译通过；macOS 冒烟见部分记录 |
| `src/agent.c`（附加修复） | Windows `req` 未初始化即进入 `done:` 清理的潜在崩溃 | 交叉编译警告消除；Windows 运行时未测试 |
| `Makefile` | `log.o` 编译与链接、头文件依赖 | 通过 |
| `tests/log_test.c` | 日志核心与进程埋点断言（格式、过滤、轮转、会话标记） | 通过 |
| `tests/ui_settings_test.c` | `developer` 块往返、缺省兼容、越界拒绝 | 通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 1 环境变量开关+进程埋点 | macOS：`tests/log_test.c` 成功/失败/工具缺失三种进程调用后断言日志内容 | 通过 | `log_test ok`（含 `I proc exec "/bin/echo" ... -> ok code=0`、`missing=1`） |
| 2 逐条落盘与会话标记 | macOS：同上，日志打开中回读 + 关闭后检查 | 通过 | `session begin`/`session end` 与 flush-while-open 断言 |
| 3 轮转 | macOS：预置 >1 MiB 日志后重新 init | 通过 | `fangcun-1.log` 生成断言 |
| 4 只读目录降级 | 代码有临时目录回退路径，未构造只读安装目录场景 | 未执行 | 待补（Windows Program Files 场景） |
| 5 连点与持久化 | 持久化部分经 `tests/ui_settings_test.c` 验证；GUI 连点手势与开发者子菜单需手动操作 | 部分通过 | dev_mode/log_level 往返与缺省兼容断言；手势交互未测试 |
| 6 无密钥泄漏 | 审查 agent/ui_settings/log 埋点：日志仅记 endpoint、模型名、状态码；密钥只按原 BYOK 逻辑存于配置 | 通过（审查） | `agent.c` 埋点行不含 key 变量 |
| 7 双平台编译 | macOS `make` 与 `make CROSS=win` | 通过 | 两者无警告新增；`req` 警告已消除 |
| 真实运行链路 | macOS：`FANGCUN_DEV=1` 冒烟启动后 grep `logs/fangcun.log` | 通过 | 记录到 `E proc exec "/git" ... missing` 与字体告警、cfg 行 |

macOS 之外（Windows 7/10/11）运行时行为全部未测试，需在实机验证后回填。

## 遗留问题与下一步

- Windows 7/10/11 运行时验证均未执行，需在实机或包内验证后回填。
- 崩溃进程自身的最后日志依赖逐条 fflush，无崩溃钩子（未计划）。

## 外部参考（如适用）

- 隐藏开关交互借鉴 Android 开发者模式（连点版本号），仅借鉴交互概念，未引入任何外部代码或素材。

- 2026-12-24 实机反馈修正：菜单点一次即收起，原“连点菜单项 7 次”手势不可行。改为：帮助→关于方寸 打开常驻弹窗（`about_dialog`），弹窗内品牌行“方寸C/C++”为 link 按钮，连点 7 次（3 秒滑窗）开启开发者模式；进度提示与已开启状态直接显示在弹窗正文；新增 `UI_ABOUT_CLOSE`（关闭/Close）按钮文案；关闭仍走开发者子菜单显式项。macOS `make`、`make CROSS=win`、`tests/ui_settings_test.c` 通过；弹窗手势仍需 GUI 手动验证。

## 提交记录

- 2026-12-22 分组提交：`567f48e` feat(log)、`22301bd` fix(agent)、`68357e1` feat(ui)、`53e85a1` feat(instrumentation)、`75721e7` test(log)，外加本条 docs(tasks) 记录提交。三远端未推送（用户未要求）。
- 2026-12-24 手势修正提交 `5dd788b` fix(ui)、`a558cc4` docs(tasks)，同一提交点 `git push origin/gitee/gitcode main` 均快进成功（09d606d..a558cc4）。
