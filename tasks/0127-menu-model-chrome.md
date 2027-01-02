# 任务：菜单模型抽取与 fc_chrome 接口落地（0127，0009 阶段 0）

状态：已完成（帮助 dev 段实机目测与 Windows 运行时未测试）

## 目标、范围与验收条件

- 目标：按 0009 阶段 0，把 `draw_menubar` 内联的七个顶层菜单内容抽成声明式模型（`fc_menu_def` 表），新增 `src/fc_chrome.[ch]` 统一窗口外壳接口与通用菜单栏渲染器；行为零变化。
- 范围：
  - `src/fc_chrome.h`：`fc_chrome_mode`、`fc_menu_def`／`fc_menu_item_def`（文案键＋动态文案谓词、静态/主修饰键/动态槽位快捷键、action id、disabled/checked/visible 谓词、special 项）、host 回调表；
  - `src/fc_chrome.c`：通用菜单栏渲染循环（从模型画 `cui_menu_bar`），主修饰键提示拼装，special 项回调宿主；
  - `src/main.c`：菜单表实例、host 回调、`draw_menubar` 改为从模型渲染；帮助菜单 dev 段内联行为改挂新动作；
  - `src/shortcuts.h`：追加 `FC_ACTION_LOG_ERROR/WARN/INFO/DEBUG`、`FC_ACTION_OPEN_LOG`、`FC_ACTION_DEV_DISABLE`（只追加）；
  - Makefile 与回归脚本补 `fc_chrome.o`。
- 不含：macOS NSMenu 桥接、Win32 补丁、折叠菜单（阶段 1–3）。
- 验收条件：
  1. `menus_rework_test` 九段断言全绿（菜单结构、延后命令回投、最近子菜单键盘通道不变）；
  2. 全量回归无新增失败；
  3. 帮助菜单 dev 段行为对等（日志级别切换落盘生效、打开日志目录、关闭开发者模式）；
  4. macOS 本机与 `make CROSS=win` 零新告警。

## 实施记录

- 2027-01-02：开任务。前置核对：0125 已以 `e122820`／`c89c666`／`074302d` 三笔提交收口，工作区干净；HEAD 全量回归基线 `pass=39 fail=0`（`.temp/run0127.log`）。
- 2027-01-02（落码）：新增 `src/fc_chrome.[ch]`：`fc_menu_def`／`fc_menu_item_def` 模型（动态文案 alt 键＋谓词、静态/主修饰键/槽位快捷键、action id、disabled/checked/visible 谓词、special 项）、`fc_chrome_host` 回调表（hint／special／activate）、`fc_chrome_get_mode()` 平台模式（本阶段仅声明，行为一致）。`fc_chrome_draw_menu_bar` 通用循环渲染 `cui_menu_bar`。
- main.c：七个菜单改为 `fc_menus[]` 声明表；文件›最近打开的 0106/0114 浮层套浮层与键事件定向逻辑原样平移为 `menu_special_recent`；帮助 dev 段内联行为平移为 `FC_ACTION_LOG_ERROR..DEV_DISABLE` 六动作（perform_action 新增分支，日志级别/落盘/log_apply 语义不变）；`draw_menubar` 缩为写入帧内 hints 后调通用渲染器。`T(a,k)` 忽略 app 参数、文案走全局 `fc_text`，故渲染器直接取键表，宿主仅三个回调。
- 接口修正：`fc_chrome_mode` 枚举与函数重名，函数更名 `fc_chrome_get_mode()`；`FC_HINT_NONE` 定为 0，让表项默认无动态槽位。
- 构建接线：Makefile 增 `fc_chrome.o` 规则并入链接表与 main.o 依赖；回归脚本仅在非 PURE 链接分支链 `fc_chrome.o`（PURE 测试不内联 main.c，链入会缺 CUI 菜单符号——首轮即此因 BUILD-FAIL，已修）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0009-unified-titlebar-chrome.md` | 本任务依据的决策 | 已存在 |
| `src/fc_chrome.h`／`src/fc_chrome.c` | 菜单模型、host 回调表、通用菜单栏渲染器、平台模式 | 已生成 |
| `src/main.c` | 七菜单声明表、谓词、special 平移、dev 段动作化、draw_menubar 收口 | 已生成 |
| `src/shortcuts.h` | 追加六个 dev 段动作 | 已生成 |
| `Makefile` | fc_chrome.o 规则／链接表／main.o 依赖 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 基线全量回归（重构前 HEAD） | `.temp/run_tests2.sh`（macOS） | 通过 | `pass=39 fail=0`（`.temp/run0127.log`） |
| 菜单结构与键盘通道回归 | `menus_rework_test`（CUI_NO_APP 无头帧） | 通过 | 首轮 RUN-FAIL（宿主 app 传 NULL 致谓词段错误，lldb 定位后修复），串行复跑九段断言全绿 |
| 全量回归（重构后） | 串行 `pass=38 fail=1`（仅 menus_rework，即上述真 bug）；修复后并行 `pass=38 fail=1`（terminal_test 负载抖动）+ 该项串行复跑 OK | 通过 | `.temp/run0127c.log`／`run0127e.log`／`.temp/term_serial.out`；有效合计 39/39 |
| macOS 本机编译 | `make -j8` | 通过 | 零告警零错误 |
| Windows 交叉编译 | `make CROSS=win`（llvm-mingw） | 通过 | 零告警零错误，`fc_chrome.o` 入链接表，`build/win/fangcun.exe` 生成 |
| 帮助 dev 段行为对等 | 代码走查（平移为 perform_action 分支）＋ menus_rework_test 未覆盖 dev 段 | 部分通过 | 日志级别/落盘/log_apply 语义逐行对照原内联实现；无头用例未断言 dev 段，实机目测未执行 |

## 遗留问题及受影响场景

- 帮助 dev 段（日志级别/打开日志/关闭 dev 模式）无头用例未覆盖，实机目测未执行，记为部分通过。
- 快捷键文本、菜单顺序、禁用/勾选态为逐行平移，`menus_rework_test` 覆盖主路径；Windows 运行时未测试。
- 阶段 1–3（NSMenu 桥接、Win 补丁、折叠菜单）未开始，见 0009 阶段表。

## 交付记录

- 提交一笔：`8072382` feat(chrome)（fc_chrome.[ch]＋main.c 菜单表化＋shortcuts.h 六动作＋Makefile＋本记录），未推送远端。
- 推送区间 `074302d..5875a64` 至 origin（GitHub）、gitee、gitcode 三端，均快进成功；`git ls-remote refs/heads/main` 逐端核对 tip 一致为 `5875a64`（gitee 首次报瞬时 Auth error，重试即成）。
