# 任务：0120 README 与项目现状重新对齐

状态：已完成（2026-12-31；文档任务，无代码改动）

## 目标、范围与验收条件

- 目标：README.md 停留在 0084 重写时的口径（"调试器未实施、apiKey 明文、35 个测试、约 380 i18n 键、构建取消与自动滚动列为限制"等），与 0085–0119 的实际进展脱节；按任务台账与源码证据重新梳理全部章节。
- 范围：仅改 `README.md`；不改代码、配置与文档其余部分。
- 验收条件：
  - 每条功能描述可追溯到任务记录或源码（台账状态行为完成度权威口径）；未验证项如实写"未测试"，不外推；
  - 调试（GDB/MI 已实现但真 gdb 未联调、自编 gdb 未并入发行载荷）、Git 异步作业、apiKey 落盘安全（DPAPI/0600）、载荷 sha256 启动校验、欢迎页 IDEA 复刻与两阶段窗口、选项窗 IDEA 风格、底部面板四标签、文字缩放 10–24pt 且持久化、496 i18n 键、54 个测试源文件等增量如实反映；
  - 已修复的旧限制（构建取消即时生效 0091、自动滚动无焦点限制 0093）从"尚未实现/已知限制"移除；
  - 构建与发行包命令、目录结构（补 tools/）与决策文档清单（0001–0007）与仓库现状一致。

## 实施记录

- 2026-12-31：证据收集——全量任务状态行、0102/0103/0111/0112/0113/0114/0117/0118 关键记录、Makefile、tools/package_win_full.sh、tools/toolchains.lock.json、src/main.c（选项窗页表、save_file、smoke 入口、菜单栏）、src/shortcuts.c、src/i18n_keys.inl（496 键）、tests/（54 个 `*_test.c`；本地套件 38 项）、dist/ 四包与 VERSION。
- 2026-12-31：重写 README.md。
- 2026-12-31：README 原"测试示例"（single_file_test 五文件命令）实测链接失败——toolchain.c 后补 fc_kit_*（需 toolkit.c）、single_file.c 后补 fc_text/iconv 依赖，旧示例 stale；改用 mi_parse_test 两文件命令（实测编译＋运行通过）并注明模块依赖说明。README 语义化链接目标逐项核验存在。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `README.md` | 与 v0.1.1-alpha 项目现状对齐的项目说明 | 已重写 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 功能描述可追溯 | 对照任务台账状态行与源码抽查（选项页枚举、快捷键表、save_file、菜单栏条目、i18n 键计数、测试计数、dist 产物） | 通过 | 本记录"实施记录" |
| 调试口径不外推 | 0102（gdb 未并入载荷）、0103/0111（假 gdb 无头验证、真 gdb 未联调） | 通过 | 任务记录原文 |
| 打包/构建命令有效 | Makefile（make/CROSS=win/WINARCH/package-win）、tools/package_win_full.sh 用法行 | 通过 | 源文件 |
| README 测试示例命令可复现 | `clang -std=c99 -O2 -Wall -Wextra tests/mi_parse_test.c src/mi_parse.c -o build/mi_parse_test` 编译零告警、运行退出码 0（macOS arm64） | 通过 | 本机实跑，2026-12-31 |
| README 链接目标存在 | packaging/win/README.txt、README-full.txt、AGENTS.md、LICENSE、docs/interaction-review-2026-12.md、assets/licenses/THIRD-PARTY-NOTICES.md、docs/decisions/ | 通过 | ls 核验 |

## 遗留问题与下一步

- 待用户审阅定稿；如需提交按约定式提交分组（docs(readme) 与 docs(tasks) 各一笔）。

## 提交记录

| 笔 | 哈希 | 内容 |
| --- | --- | --- |
| 1 | 279444e | docs(tasks)：补记 0119 发行包重打记录（先行入库） |
| 2 | 6d35608 | docs(readme)：README 与项目现状重新对齐并补任务记录（0120）——README.md＋本记录 |
| 3 | （本笔） | docs(tasks)：补记 0120 提交哈希与推送区间 |

三远端推送（2026-12-31）：origin / gitee / gitcode 均 `git push <remote> main` 自 `931f4b4` 快进至 `6d35608`（gitcode 钩子检查 PASSED）；`git ls-remote` 三端 main 指针核对一致 `6d35608`。本笔补记随后同法推送。

## 外部参考（如适用）

- 无外部内容引入。
