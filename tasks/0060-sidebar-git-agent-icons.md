# 任务：侧栏 Git 图标闪烁与 Agent 图标位置修复

状态：已完成（headless 验证；真机目视待补）

## 目标、范围与验收条件

- 目标：修复左侧工具条两个问题——Git 分支图标间歇消失；Agent 图标不在最底部。
- 范围：仅 `refresh_git` 失败保留策略与 `draw_project_entry` 布局；不涉及 Git 面板逻辑。
- 验收条件：
  - git 命令瞬时失败（超时、index.lock 等）时侧栏 Git 图标不消失，保留上一次已知仓库状态。
  - Agent 图标无论有无 Git 仓库都钉在工具条最底部，历史图标在其上方。
  - `make`、`make CROSS=win` 零新增告警；`main_layout_test` PASS。

## 实施记录

- 2026-12-24：根因一：`fc_git_refresh` 每次先 `memset` 清空 `fc_git_state`，git 命令瞬时失败即整体返回、`is_repo` 被清 false。修复：`refresh_git` 刷新前快照 `git_state`，返回非 `FC_OK` 时整体回滚——非仓库工作区首刷失败状态本就全零，行为不变；仓库工作区瞬时失败保留上次良好状态。
- 2026-12-24：根因二：`draw_project_entry` 的 spacer 与历史图标都在 `is_repo` 分支内，无仓库时 Agent 紧跟文件夹图标，有仓库时 Agent 被画在底部 pin 的历史图标之下被挤出可视区。修复：spacer 移出分支常驻，顺序改为 文件夹 →（分隔线＋分支）→ spacer → 历史（有仓库时）→ Agent。
- 2026-12-24：真机截图复验：Agent 已钉底部，但 Git 两图标整体消失——上述两条不是本现象的根因。追查：`ui_settings_path` 按可执行文件所在目录解析配置，此前把 `t_ui_settings_test` 二进制编到 `build/` 下运行，测试夹具（`git_path=/git`、`cc=/cc`、字体 `My Font`、模型 `Test` 等）直接覆盖了 `build/config/ui-settings.json`，即 `build/fangcun` 实际读取的配置文件。`git_tool` 优先返回配置的 `/git`，`execvp("/git")` ENOENT（`build/logs/fangcun.log` 有 12-22 的 missing=1 记录）→ `fc_git_refresh` 返回 `FC_IO` → `is_repo` 恒 false 且无周期重试，图标永现不出。12-22 起该污染已存在，与"时不时消失"吻合（用户在 GUI 改设置后又被测试刷掉）。
- 2026-12-24：处置：污染配置移出为 `build/config/ui-settings.json.testbak`（与既有 `.bak` 逐字节相同，均为夹具值，真实原值已不可恢复），应用下次启动自动生成默认配置；`t_ui_settings_test` 重编到独立目录 `build/tstate/uisettings/` 运行，PASS 且确认不再写入 `build/config/`。

## 产物清单

| 文件 | 用途 | 状态 |
| --- | --- | --- |
| src/main.c | refresh_git 失败回滚；draw_project_entry 底部布局 | 已验证（构建+测试） |
| tests/main_layout_test.c | 新增文件夹顶部/Agent 底部断言 | 已验证 PASS |

## 验证结果

| 项 | 环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| `make`（adam） | macOS | 通过 | 无 error，无新增告警 |
| `make CROSS=win` | llvm-mingw | 通过 | 仅既有 2 条 `-Wmissing-braces`（main.c:2894/2899） |
| `main_layout_test` | macOS headless | 通过 | 新增断言：文件夹图标 y 小于 Agent 图标且 Agent 底边贴近工具条底边（<60pt 内）；输出 PASS |
| `fc_git_refresh("git", 仓库)` | macOS headless 复现 | 通过 | 独立小程序输出 is_repo=1 branch=main files=3 commits=20，证明配置为 PATH 的 git 后检测即恢复正常 |
| `ui_settings_test`（隔离目录） | macOS headless | 通过 | 重编到 `build/tstate/uisettings/` 运行 PASS；`build/config/` 未被再写 |

## 遗留问题

- 真机重启确认：Git 分叉/历史图标恢复显示（配置污染已清除，等待用户复验）。
- 用户需在设置界面重配工具链路径、字体、智能体模型——原值已被测试夹具覆盖且不可恢复（`.testbak` 内亦全是夹具值）。
- `git_state` 无周期刷新：首刷失败（真·瞬时故障）后仍要等下一次显式 `refresh_git` 才恢复；如真机再现闪烁可加节流轮询。
- 测试运行约定：`ui_settings_test` 必须编到与应用不同的目录运行（它按可执行文件目录写配置），或改用参数指定配置路径；同类"写 install 目录"的测试同样受此约束。

## 推送记录

- 2026-12-24：`008d266..6d8da87` 快进推送三远程，含 4 个提交：`64ea3ef`（0052 定名文档，先前已入库未推）、`219b650` 侧栏修复、`4e3a937` 品牌标题落地、`6d8da87` 测试隔离注释。
- GitHub origin：成功，推送后 `git ls-remote origin refs/heads/main` = `6d8da8752eb0544246a56ae05b04ce380df150bc`。
- Gitee gitee：成功，远端指针同上。
- GitCode gitcode：成功（[HOOKS PASSED]），远端指针同上。
