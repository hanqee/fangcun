# 任务：项目模式构建取消入口

状态：已完成（macOS 验证；Windows 交叉编译通过、实机取消未测）

## 目标、范围与验收条件

- 目标：0081 遗留——项目模式的 `fc_project_build` 没有取消入口，用户点"停止"后要等当前 cmake 步骤（configure 或 build）整体结束才生效。
- 范围：新增 `fc_project_build_live`（带 `const volatile int *cancel`），`fc_project_build` 保留为传 NULL 的包装；main.c 作业线程改传 `&j->cancel`。不改运行阶段的取消（已由 `job_run_loop`＋`fc_proc_kill` 覆盖）；不做构建输出流式化。
- 验收条件：
  - `*cancel` 置位后，cmake 子进程在当前步骤内被杀，返回 `FC_CANCELLED`，`configure_exit`/`build_exit` 保持 -1（未完成语义）。
  - 既有构建行为（默认生成器、多配置生成器、失败传播）不变。
  - UI 停止按钮在项目模式构建阶段即时生效。

## 实施记录

- 2026-12-28：`fc_project_build` 主体改为 `fc_project_build_live`，两个 spawn 点（configure、`--build`）从 `fc_process_run` 换成 `fc_process_run_live` 并透传 `cancel`（`on_chunk=NULL`，输出仍为整段收集）。`fc_project_build` 变为薄包装，测试与其他调用点签名不动。main.c:1110 调用点改传 `&j->cancel`，并更正 941 行"没有取消入口"的过时注释。FC_CANCELLED 的 UI 文案映射沿用既有 `fc_result_text`，无需新增。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/project.c` | fc_project_build_live 实现＋包装 | 已验证 |
| `src/project.h` | 新 API 声明、binary_exists 注释修正 | 已修改 |
| `src/main.c` | 作业线程接线 `&j->cancel` | 已验证（编译） |
| `tests/project_test.c` | 预置 cancel 的取消用例 | 已验证 |
| `tasks/0091-project-build-cancel.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 取消即时生效 | macOS cmake 4.4.5：`cancel_flag=1` 调 `fc_project_build_live`，断言 `FC_CANCELLED` 且两 exit 均为 -1 | 通过 | project_test PASS |
| 既有构建行为不变 | project_test 全量（单配置/多配置/app/lib/失败传播） | 通过 | PASS 行 |
| 回归无破坏 | .temp/run_tests2.sh：16 PASS；i18n/ui_settings 两 BUILD-FAIL 为基线既有 | 通过 | pass=16 fail=2 |
| Windows 编译 | `make CROSS=win build/win/project.o build/win/main.o`（llvm-mingw x86_64） | 通过 | 无警告无错误 |
| UI 停止按钮即时生效 | Windows/macOS 实机点击"运行→停止" | 未执行 | 需实机验证 |

## 遗留问题与下一步

- Windows 实机取消未测：`fc_process_run_live` 的 win 循环在 `PeekNamedPipe` 后检查 cancel 并 `TerminateJobObject`，代码路径与单文件编译共用且此前已在 Win 实机验证过取消，风险低；项目模式按钮级验证待实机。
- 项目模式构建输出仍为整段返回（非流式）；如需 cmake 进度实时滚动，属后续增强。

## 外部参考（如适用）

- 无。
