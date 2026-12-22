# 任务：修复 Windows 版打开文件夹/克隆仓库后进程消失（fc_process_run 参数数组缺 NULL 终止）

状态：修复完成（待用户 Windows 实测）

## 目标、范围与验收条件

- 目标：用户 Windows 实测反馈：① 新建项目可正常进入主界面；② 欢迎页"打开文件夹"选完目录后，欢迎界面消失、主界面不出现；③ 克隆仓库点"克隆"后，欢迎页与克隆对话框消失、主界面不出现。
- 根因（代码审查定位）：`src/process.c` Windows 分支 `fc_process_run` 把 UTF-8 argv 转成宽字符数组时 `calloc(count, ...)` 只分配了参数个数的槽位，而消费方 `fc_command` 以 `for (i=0; args[i]; ++i)` 依赖 NULL 终止遍历——越界读堆内存，垃圾指针被当作参数传给 `fc_quote` 解引用即崩溃。macOS 分支直接把调用方 NULL 终止的 argv 交给 execv，不受影响。
  - 与现象吻合：②③ 都会在欢迎窗口阶段调用 `refresh_git → fc_git_refresh`（首个 `fc_process_run` 调用点），进程崩溃后所有窗口消失；① 新建项目路径（`create_from_page`）在进主界面前不经过 `fc_process_run`，故正常。`git --version` 探测与 clone 本身偶尔读到 0 而幸存，属堆内容运气。
- 修复：`calloc(count + 1, ...)`，calloc 清零天然形成 NULL 终止。
- 连带风险（同一根因，修复后一并消除）：Windows 上单文件编译/运行（F9/F5）、CMake 配置构建、git 面板全部走 `fc_process_run`，此前均可能随机崩溃或携带垃圾参数。
- 验收条件：Windows 交叉构建通过；既有测试不回归；用户 Windows 实测 ①②③ 三路径均正常进入主界面。

## 实施记录

- 2026-12-22：根因定位与修复。排查路径：对比新建项目（可用）与打开文件夹/克隆（不可用）的差异 → 共同点是进主界面前调用 `fc_git_refresh`；审查 `fc_process_run` Windows 分支发现 argv 转换缺 NULL 终止。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/process.c` | wide_argv 分配补 NULL 终止槽 | 已完成 |
| `tasks/0045-win-argv-nullptr-fix.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| Windows 交叉构建 | `make CROSS=win` | 通过 | build/win/fangcun.exe 2937344 字节，0 错误 |
| 既有测试不回归 | 15 个 headless 测试 | 通过 | pass=15 fail=0 |
| 打开文件夹/克隆/新建项目 | 需 Windows 实机 | 未测试 | 请用户复测三路径；F9/F5 编译运行也建议顺带验证 |

## 遗留问题与下一步

- 崩溃本身无法在本机（macOS）复现，根因由代码审查确证；若用户 Windows 复测仍失败，需要收集崩溃现场（事件查看器错误码）再查。
- 后续可考虑给 `win_spawn` 增加显式 `argc` 参数，从接口上消除对 NULL 终止的隐式依赖。

## 提交

- 2026-12-22：`28a2d7c` fix(process) 修复与任务记录一同提交；打包交付另见 0046。
- 同日推送三远端 `main`（3675a02..a20e5f6，共 3 个提交，含 0046）：origin（GitHub）、gitee、gitcode 均快进成功，最终提交 `a20e5f6`。

## 外部参考（如适用）

- 不适用，未引入外部内容。
