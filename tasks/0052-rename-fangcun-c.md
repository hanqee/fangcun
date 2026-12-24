# 任务：统一软件名称为方寸C

状态：已完成

## 目标、范围与验收条件

- 目标：按用户确立的命名原则，停用“方寸IDE／方寸 IDE／Fangcun IDE／方寸C++”等叫法，全仓库统一使用“方寸C”（英文界面字符串用 “Fangcun C”）。
- 范围：AGENTS.md 命名规则、界面字符串、README、docs、packaging、tasks 历史记录中的称呼；不改动“方寸”单独作为品牌词的既有用法，不重命名仓库目录与二进制名 `fangcun`。
- 验收条件：除 AGENTS.md 中作为禁称示例的原文和一条历史观察证据外，仓库内不再出现旧称呼；构建通过。

## 实施记录

- 2026-12-23：先在 AGENTS.md 头部与“命名与支持范围”小节写入三条最高原则（统一称方寸C、C/C++ 一级支持、Windows 7 优先兼顾跨平台），并同步技术约束两节的目标系统表述。
- 2026-12-23：命名收敛为单一“方寸C”后，用批量替换更新 13 个文件中的旧称呼；`src/main.c` 五处界面标题字符串同步改为 “Fangcun C／方寸C”。
- 保留说明：`tasks/0014-workspace-tabs.md` 中带反引号的 `` `Fangcun IDE` 窗口 `` 是当时实测观察到的窗口标题字面量，属历史证据，未替换。

- 2026-12-24：用户正式确定界面品牌文字——标题栏中文“方寸C/C++”、英文 “Fangcun C/C++”。`src/main.c` 五处（应用标题、欢迎页标题、三处窗口创建标题）同步替换；AGENTS.md 命名小节新增该条规则；README 标题栏描述与 `docs/win10-acceptance-checklist.md` P02 预期标题随之更新；`make` 重新构建通过。行文称呼仍为“方寸C”。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `AGENTS.md` | 命名、语言与平台优先级最高规则 | 已验证（grep 复核） |
| `src/main.c` | 应用标题、欢迎页标题与对话框标题字符串 | 已验证（make 通过） |
| `README.md`、`docs/*.md`、`assets/fonts/README.md`、`packaging/win/README.txt` | 对外文档称呼 | 已验证 |
| `tasks/0015/0018/0019/0029/0030/0038/0049` | 历史记录称呼更正 | 已验证 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 旧称呼清零（保留项除外） | macOS，`grep -rn '方寸 ?IDE\|Fangcun IDE\|方寸C\+\+'` | 通过 | 仅剩 AGENTS.md 禁称示例与 0014 历史证据两处 |
| 界面字符串改动可编译 | macOS，`make` | 通过 | 链接生成 `build/fangcun`，仅既有警告 |

## 遗留问题与下一步

- GUI 中标题实际显示效果（中文渲染、窗口标题栏）未做界面级验证；`docs/win10-acceptance-checklist.md` P02 项预期描述已同步改为“方寸C”，待 Windows 实测。
- `src/main.c` 的五处标题字符串改动与进行中的 0051（Agent 图片附件）修改在同一文件，无法按行拆分暂存，未随本次改名提交；待 0051 提交时一并入库。

## 提交记录

- 2026-12-23：`af0f89d` docs(agents) 命名与平台最高原则；`09ec2ae` docs(naming) 产品文档与打包说明；`1278fc1` docs(tasks) 历史记录与 0052 记录。未提交项：`src/main.c`（含本任务标题字符串与 0051 改动）、`src/agent.c/.h`、`src/ui_settings.c/.h`、`tasks/0051`、`tests/agent_img_test.c`，均归属 0051。

## 外部参考（如适用）

- 无。
