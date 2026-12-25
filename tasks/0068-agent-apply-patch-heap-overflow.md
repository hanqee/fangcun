# 任务：修复 Agent 面板 ide_apply_patch 堆越界致 Win11 静默退出

状态：已完成（macOS 侧验证），待 Win11 实机复测

## 目标、范围与验收条件

- 现象：Win11 实机（12-25 11:09 包前的 08:41 包），Agent 面板对话几次、模型提出补丁并批准后，方寸C 窗口直接消失；日志（`FANGCUN_DEV=1`）末行为 `agent stream https://api.siliconflow.cn:443/v1/chat/completions`，之后无 `crash exception`、无 `exit rc=`——0064 装的 `SetUnhandledExceptionFilter` 完全没记到。
- 目标：定位静默退出根因并修复，回归覆盖补丁扩长的场景。
- 范围：`src/main.c` 的 `agent_execute_tool`（自研后端 Windows 包在用）；不改 third_party/cui、不改 Adam 后端。
- 验收条件：`ide_apply_patch` 在 new 长于 old（补丁后总长可超原文件）时不写越界、结果文件内容完整；ASan 反向对照能抓到旧实现；10 项 headless 回归通过；重新出包。

## 根因

`agent_execute_tool` 的 `ide_apply_patch` 分支（旧代码 main.c:1851-1860）：

1. **堆越界（致命）**：文件缓冲按 `malloc(size + 1)` 分配（size＝原文件长度），但写回前用 `if (size - oldlen + newlen >= cap)` 判断——`cap` 是**调用方结果缓冲**（批准路径传入 `FC_AGENT_ARGS_MAX`＝2048），不是文件缓冲容量。`newlen > oldlen` 且补丁后总长 <2048 时直接放行，`memmove(hit + newlen, ...)` 把数据写到 `buf` 堆块之外约 newlen-oldlen 字节。UCRT 堆检随后 `RtlReportCriticalFailure → __fastfail(0xC0000409)`，int 29 异常不经用户态分发，`SetUnhandledExceptionFilter` 收不到——与"日志戛然而止、无崩溃行"完全吻合。macOS 的 malloc 不做 fail-fast，所以开发机只表现为静默内存破坏、从不复现。
2. **截断丢失文件头（顺带发现）**：回写用 `fopen("wb")` 截断后 `fwrite(hit, 1, newlen + tail, w)`，从命中位置起写，命中之前的字节（head 段）被静默丢弃；old 出现在文件中间时结果文件必然损坏。

## 实施记录

- 2026-12-25：headless 审阅自研后端流式路径排除 SSE/事件队列越界（均有 snprintf 界限）后锁定 apply_patch；改为按需 `realloc(buf, head + newlen + tail + 1)` 并在扩容后重定位 `hit`，回写整文件 `fwrite(buf, 1, need - 1, w)`。
- 新增 `tests/agent_patch_test.c`（含 main.c 套路，需传临时目录参数）：用例 1 扩长补丁（old 5 字符 → new ~560 字符，总长远小于 cap 2048，正是旧代码放行的越界组合）并断言文件内容完整；用例 2 收缩补丁；用例 3 空 old 新建。
- 验证前先以 ASan 运行；随后临时还原旧实现做反向对照，确认测试确实能抓到该 bug。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | agent_execute_tool ide_apply_patch 扩容修复＋整文件回写 | 已验证（macOS ASan），待 Win11 复测 |
| `tests/agent_patch_test.c` | ide_apply_patch 扩/缩/新建回归测试（ASan） | 已通过 |
| `dist/fangcun-win.zip` | 11:24 复测包（caf64d2-dirty，含本修复＋浏览按钮 ID 修复） | 已产出 |
| `tasks/0068-agent-apply-patch-heap-overflow.md` | 本记录 | 已更新 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 扩长补丁不越界 | `agent_patch_test` ＋ `-fsanitize=address`（macOS clang） | 通过 | 3 用例 PASS |
| 反向对照 | 临时还原旧实现重编同测试 | 通过 | `ERROR: AddressSanitizer: heap-buffer-overflow`，随后恢复修复版（grep `need - 1, w` 核对） |
| macOS 回归 | 10 个 headless 布局/启动测试（同 0065 清单） | 通过 | 全部 PASS；make 无警告 |
| 栈帧无回退 | `-fstack-usage`（llvm-mingw 同参数） | 通过 | draw_frame 222,312 字节（0067 evs[32] 所致，仍远低于 8MB 预留） |
| 交叉构建/打包 | `make package-win` | 通过 | 11:24 包，SizeOfStackReserve=0x800000，0 警告 |
| Win11 实机：Agent 对话批准补丁不再闪退 | 用户复测 11:24 包 | 未测试 | 待反馈；如仍闪退请回传日志末段＋事件查看器"应用程序错误"条目（异常码可区分 0xc0000409/0xc0000005） |

## 遗留问题与下一步

- 日志中 11:06 后无任何记录即进程消失，与本 bug 的"fastfail 无日志"特征一致，但缺少异常码直接证据；Win11 复测通过即可闭环，未过则按事件查看器补查。
- `agent_execute_tool` 其余分支（read_file 以 cap-1 截断读取）无越界，但 `ide_build_run` 在 UI 线程同步执行完整构建（秒级卡顿），属体验问题非本次范围。
- 工作区仍含 0067 未提交改动；应开发者要求本修复先于 Win11 复测单独成组提交（fix(agent): …＋测试＋本记录），复测结论待回填。
- 2026-12-25：已提交为 b0c00f9 fix(agent) 并推送 origin/gitee/gitcode（caf64d2..a2e3bd9），Win11 复测结论待回填。

## 外部参考（如适用）

- 不适用，未引入外部内容。
