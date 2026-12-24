# 任务：修复选项页文件选择器叠层难关闭、工具链浏览改选目录、提交记录面板致状态栏错位

状态：已实现并通过本机验证，待 Win11 实机复测（22:51 包）

## 目标、范围与验收条件

- 现象 1（Bug）：Win11 实机反馈，选项→工具链页点"浏览…"弹出原生文件选择器后，无论确定还是取消都要点好几次才能关完。
- 根因：`draw_frame` 注册为 CUI 帧回调（模态循环重绘时会重入，见 main.c 内注释），而各"浏览"按钮在绘制回调内直接阻塞调用 `cui_app_file_dialog`；原生对话框自身的模态循环触发重绘重入 `draw_frame`，按钮分支再次调用，选择器叠开多层。
- 现象 2（设计）：编译器/CMake/Git 路径的浏览只让选文件，用户希望选目录（工具链装在哪选哪），不必逐层点进 bin 找 exe。
- 现象 3（Bug，Win11 复测追加）：Git 菜单"初始化 Git 仓库"确认框，`git init` 已执行成功但对话框不关闭。根因：`git_init_repo` 成功路径漏了 `git_init_dialog_open = false`（对照 `git_do_commit` 有）；已补上（失败保留对话框让用户看到状态栏报错）。逐一核对其余 13 个 `cui_dialog` 的关闭落点，均有明确清理点，无同类遗漏。
- 现象 4（Bug，Win11 复测追加）：打开底部 Git 提交记录面板后，状态栏内容向右上漂离视口底部；关闭面板即恢复正常。headless 复现并转储节点树确认：提交记录为 0 时 `draw_git_log_panel` 在 `cui_column("git-log-panel")` 块宏内部提前 `return`，跳过了块尾 `cui_box_end`，容器栈错位，后续 `cui_status_bar` 被挂进主区域行（实测状态栏节点成为 main-area 行子节点，x 偏右且 y 上移）。修复：早退 `return` 改 if/else（空仓库只显示占位文案）；用脚本扫描 src/main.c 全部 `cui_*` 块宏，确认无其他同类违规。顺带修正该面板两处既有笔误 `cui_text_opts.width` 直接赋浮点（应为 `CUI_PX(400)/CUI_PX(200)`，原写法把 `cui_size.kind` 初始化成非法值，-Wmissing-braces 警告消除）。
- 验收条件：一次点击只出现一层选择器；工具链浏览选目录后自动回填可执行文件完整路径，找不到时回填目录供编辑；初始化仓库成功后对话框自动关闭；打开提交记录面板时状态栏仍贴底贴左；macOS 回归测试全过；重新出包。

## 变更内容（src/main.c）

- 新增 `fc_file_dialog` 包装：静态重入标志，对话框期间重入的调用直接判为取消；main.c 内 11 处 `cui_app_file_dialog(NULL, …)` 全部改走包装（打开文件/文件夹、保存、克隆目录、Agent 图片附件、项目位置、工具链各浏览、搜索目录）。
- 新增 `fc_browse_tool_dir`：按目录浏览，依次探测 `<dir>`、`<dir>/bin`、`<dir>/cmd` 下的候选程序名（Windows 加 `.exe`），命中回填完整路径；未命中回填目录本身由用户补全。
- 选项页四处浏览按钮改目录式：C 编译器（gcc/cc/clang）、C++ 编译器（g++/cxx/clang++）、CMake（cmake）、Git（git，覆盖 `Git\cmd\git.exe` 布局）。输入框仍可手动粘贴精确路径。
- `git_init_repo` 成功路径补 `git_init_dialog_open = false`，初始化仓库确认框成功后自动关闭。
- `draw_git_log_panel` 空仓库分支的块内 `return` 改 if/else，修复状态栏错位；两处 `cui_text_opts.width` 浮点直改 `CUI_PX(...)`。
- 未改 third_party/cui，避免扩散补丁。

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| macOS 回归 | 10 个 headless 布局/启动测试（statusbar_gitlog、main_layout、startup_last_project、workspace_state_flow、panel_close_id、dialog_layout、workspace_refresh、workspace_context_menu、workspace_tabs、md_preview） | 通过 | 修复后全部 PASS |
| 状态栏贴底 | `tests/statusbar_gitlog_test.c`：git log 开/关 + 大小视口三场景断言状态栏容器（根末子，h≤60、贴左贴底）；反向对照注入块内 `return` 即断言失败 | 通过 | 修复前 y=684 断言失败；修复后 (0,1270 2000x42) 等全过；反向对照 rc=134 |
| 块内 return 排查 | 脚本扫描 src/main.c 全部 `cui_*` 块宏作用域 | 通过 | 仅 git-log-panel 一处违规，已修复 |
| 栈帧无回退 | `-fstack-usage`（llvm-mingw 目标） | 通过 | draw_frame 164,120 字节，无新增大帧 |
| 交叉构建/打包 | `make package-win` | 通过 | 22:51 包，SizeOfStackReserve=0x800000 保持 |
| Win11 实机：选择器单层、目录式浏览、初始化仓库自动关框、提交记录面板下状态栏贴底 | 用户复测 22:51 包 | 未测试 | 待反馈 |
| macOS 实机交互（同一包装路径） | 本机 GUI 未逐项点击验证 | 未测试 | 逻辑与 Windows 共用包装，风险低 |

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/main.c` | fc_file_dialog 重入保护；fc_browse_tool_dir 目录式浏览；11 处调用点收口；git_init 关框；git-log-panel 块内 return 修复与 CUI_PX 修正 | 已验证（macOS headless），待 Win11 复测 |
| `tests/statusbar_gitlog_test.c` | 提交记录面板下状态栏贴底回归测试（含反向对照） | 已通过 |
| `dist/fangcun-win.zip` | 22:51 复测包 | 已产出 |
| `tasks/0065-file-dialog-stacking-and-dir-browse.md` | 本记录 | 已更新 |

## 遗留问题与下一步

- 日志顺带观察（未改动）：`git init` 后 `rev-parse --abbrev-ref HEAD` / `git log` 在空仓库返回 128 属预期噪音；构建命令里 `-DCMAKE_C_COMPILER=g++.exe` 是用户手填两栏同值，非代码缺陷。
- Win11 复测通过后，与 0064 的修复一起按约定拆分提交（0064：栈溢出修复；0065：选择器重入、目录浏览、git_init 关框、状态栏错位修复＋回归测试）。

## 提交

- c6e47eb fix(ui): 修复文件选择器叠层、初始化仓库关框与提交记录面板状态栏错位（src/main.c 对话框/面板 hunk＋tests/statusbar_gitlog_test.c＋本记录）
- 工具链页 UI 部分（fc_browse_tool_dir 调用点、目录式选项页）与并发会话的 3e8d12c（ui_settings/文案）合并收尾于 e5480f1 feat(toolchain)
- 已随 8496b0d..e5480f1 推送 origin/gitee/gitcode 三远端（2026-12-24 23:33）

## 外部参考（如适用）

- 不适用，未引入外部内容。
