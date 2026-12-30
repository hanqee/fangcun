# 任务：0111 -g/-O0 构建联动（0005 §10.4 / 清单代码剩余第 2 步）

状态：已完成（2026-12-30；真机 gdb 会话与 Windows 实机走 VM 批次挂账，见"遗留"）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §10.4（调试要求 `-g`、Windows 建议 `-O0`；新增最小构建配置概念；断点打到无调试信息产物时明确提示，不得静默失效）、§十二 P2（对话框栈"无调试信息确认"预留项）；tasks/0103（MI 调试核心五批已落地，遗留挂账本项）。

## 目标与验收条件

1. **最小构建配置概念**：全局两档"默认／调试"，不做完整 Build Configuration 体系。设置窗运行页分段控件（草稿模型，随"应用"落盘）；旧配置缺键迁移为默认档。
2. **调试档参数语义**：`-g` 硬保证（拼在用户 flags 后，后写生效）；`-O0` 仅在用户未显式给任何 `-O*` 时追加。单文件 POSIX/Windows 两实现同步；项目模式每次 configure 显式传 `CMAKE_BUILD_TYPE`（默认档传空值清缓存残留——CMakeCache 残值坑），调试档走 `Debug` 且 `CMAKE_<LANG>_FLAGS_DEBUG` 覆写为 "-g" 或 "-g -O0"（按用户 -O 扫描）。产物路径零变化。
3. **启动联动**（血统判定，两处拍板已获准）：IDE 经手构建记血统（`debug` 字段）；血统=调试档直接起会话；血统=默认档/未知弹三选确认框（重新构建并调试／仍用当前产物／取消）；单文件无产物免确认直达调试构建＋自动起会话；项目无产物走确认框（重建会重写用户可见 build/）。
4. **断点静默失效显式化**：会话层 `-break-insert` 收到 `^error` 且 msg 含 "No symbol table" 时置 `no_symbols` 标志，调试 UI 状态行持续显示"产物无调试信息"提示；红点保留（用户意图不丢）。
5. 验收矩阵（AGENTS.md 最小验证矩阵适用）：C/C++ × 单文件/标准项目组合下，调试档构建命令含 `-g`（无用户 -O 时含 `-O0`，有则不重复加）；默认档命令与现基线逐 token 一致（零回归）；假 gdb 断点 ^error 路径 `no_symbols` 置位断言；全量回归不低于 31 PASS / 0 FAIL；`make CROSS=win` 通过。

## 明确不做

- 多配置并存、按项目记忆构建档（v13 全局 flags 语义保持）；
- 运行前符号表探测（只调试入口联动，普通构建运行维持现状）；
- 模板 CMakeLists 写死构建类型（档位由 IDE 拼参时给出，项目文件保持干净）；
- 单文件"源码比产物新"检测（构建时刻哈希未记录，需加快照字段，收益低——确认框已给重建选项；dirty 文件按既有保存纪律处理）。

## 实施切分

- ① 构建参数贯通：`fc_build_config`/`fc_execution`/`fc_project_execution` 增 `debug`；single_file.c＋single_file_win.inc 追加 `-g`/`-O0`（含用户 -O 扫描）；project.c configure 显式传 `CMAKE_BUILD_TYPE`。
- ② 设置与选项页：`ui_settings.build_profile` 持久化（run 节 buildProfile 键）＋校验＋运行页分段控件＋i18n。
- ③ 启动联动：`debug_start_action` 三态重写、run_job 增 `debug_build/then_debug`、JOB_DONE pump 自动起会话、FC_DIALOG_DEBUG_REBUILD 确认框。
- ④ 无符号提示：debugger.c `^error` CMD_BREAK 判定 → `st.no_symbols`；debug_ui 状态文案；i18n。
- ⑤ 测试与收口：构建参数假编译器 argv 断言（新测试文件）；debugger_test 增 ^error 用例；全量回归＋CROSS=win；记录与分组提交。

## 实施记录

### 第一批（①②③④ 代码落地，2026-12-30）

- **① 构建参数贯通** `src/single_file.h/.c`、`src/single_file_win.inc`、`src/project.h/.c`：
  - `fc_build_config`/`fc_execution`/`fc_project_execution` 增 `debug` 血统字段；`fc_flags_have_opt()` 新增（扫描 flags 是否含任意 `-O*` 前缀开关，公开声明于 single_file.h）。
  - 单文件 POSIX（build_run_internal）与 Windows（win_build_run）同步：`-g` 拼在用户 flags 之后（同名后写生效＝硬保证），`-O0` 仅当 `fc_flags_have_opt` 为假时追加。
  - 项目模式 fc_project_build_live：每次 configure 都显式传 `-DCMAKE_BUILD_TYPE=`（默认档传空值，清 CMakeCache 上次残留）；调试档传 `Debug` 并覆写 `CMAKE_C_FLAGS_DEBUG`/`CMAKE_CXX_FLAGS_DEBUG` 为 `-g`（用户已带 -O）或 `-g -O0`（覆写式自带 -g）。configure_argv 扩至 20 槽。
- **② 设置与选项页** `src/ui_settings.h/.c`、`src/main.c`、`src/i18n_keys.inl`、`src/i18n_en.c`：
  - `ui_settings` 增 `debug_build`（0/1），run 节 `debugBuild` 布尔键读写，validate 范围 0..1；默认 0。
  - 运行页顶部"构建档"行：默认／调试（-g）分段控件进草稿，下方 12px 弱提示；文案 9 键按"只追加不插入"规则全部加在两表表尾。
- **③ 启动联动** `src/main.c`：
  - run_job 增 `debug_build`（全局档快照｜强制位）与 `then_debug`；job_start 增 `debug_force` 参数（4 个既有调用点传 0），强制时 do_run 清零、then_debug 置位；job_thread 的 cfg 带上 `.debug`。
  - `debug_launch_product()` 从原 debug_start_action 提出（解析产物＋起会话＋缺产物提示）；`debug_start_action` 重写三态：血统=调试且产物在场→直接起会话；单文件无产物→job_start 强制调试档免确认（产物在 IDE 私有临时目录）；其余（产物在但非调试血统／项目缺产物）→FC_DIALOG_DEBUG_REBUILD 三钮确认（重新构建并调试／仍用当前产物调试／取消，§十二 P2 预留项兑现）。
  - job_pump JOB_DONE 收尾：`then_debug && result==FC_OK && !lib_only` 时经 debug_start_action 正式入口续启（血统已写回 execution/pexec）。新对话框入 draw_shared_dialogs 与快捷键门控列表。
- **④ 无符号提示** `src/debugger.h/.c`、`src/debug_ui.h/.c`：`fc_debug_state` 增 `no_symbols`；^error 分支在 kind=CMD_BREAK 且 msg 含 "No symbol table" 时置位；发布快照 `fc_dbgui_view` 增 `no_symbols`，调试页控制行下方持续显示 CUI_COLOR_WARNING 提示行。
- **⑤ 测试**（本批新增部分）：`tests/build_flags_test.c`——假编译器/假 cmake 把 `$0 $@` 逐行写日志（假工具经 chmod 0755，fc_process_run 的 exec 链路原样走通），断言 fc_flags_have_opt 六组边界、单文件 C/C++ 调试档（-g/-O0 位置、用户 -O2 抑制 -O0、语言分轴 flags 取用）、默认档逐 token 基线（n==7：cc/-std/-Wall/-o/产物/源/-lm）、血统回写，项目四个档位组合的 configure argv（空 BUILD_TYPE 清缓存、Debug+"-g -O0" 双覆写、C 侧 -O1 时只 "-g"、默认档 CFLAGS 原样）。已登记 .temp/run_tests2.sh（NO_CUI＋PURE 双数组，链 debug_ui_stub+cui_link_stub 桩，不编译 cui.c）。

批次遗留：本日编辑过程中 main.c 有一处 5634 `oqs` 未用变量警告，系 HEAD 既有（0105 搜索代码），与本次改动无关，未顺手清理。

### 布局修正（第一轮回归反馈）

首轮全量 31 PASS / 1 FAIL——dialog_layout_test 逮到运行页新增"构建档"行＋独立提示文案使对话框体超高 13pt（1200×780 默认窗一屏放不下）。修正：撤掉提示行与 8pt 间隙，构建档行并入"编译"小节头部之下（语义本属编译配置，与 0108 编码/换行行同款）；`UI_BUILD_PROFILE_HINT` 文案键随之删除（两表＋键清单同步），分段标签"默认／调试（-g）"自明。修正后 dialog_layout_test 单跑 PASS；另注：首轮复跑时链接曾被 `head -5` 吞掉报错、实际执行了套件旧产物（同 13pt 假象），以二进制时间戳甄别后重链确认修复真实有效。

### 验证与收口（2026-12-30 定稿）

- 全量回归 `zsh .temp/run_tests2.sh`：**pass=32 fail=0**（基线 31，新增 build_flags_test；dialog_layout_test 布局修正后含入），最终源码整体重跑确认。
- 构建：`make` 与 `make CROSS=win` 通过（最终源码于 2026-12-30 22:03 复验，Windows 产物 build/win/fangcun.exe，msvcrt 直链配方）。
- 真 cmake 实证"空 BUILD_TYPE 清缓存残留"：同 build 目录先 `-DCMAKE_BUILD_TYPE=Debug` 再 `-DCMAKE_BUILD_TYPE=`，CMakeCache.txt 中 `CMAKE_BUILD_TYPE:STRING=Debug` → `STRING=`（macOS 本机 cmake，2026-12-30）。
- C/C++ × 单文件/项目参数矩阵由 tests/build_flags_test.c 假工具 argv 断言覆盖（构建命令级），debugger_test 6b 覆盖 no_symbols 置位与 pending 保留。
- 运行页冒烟图：`HOME=<tmp> CUI_SCREENSHOT=.temp/smoke-0111-run-page.png CUI_SCREENSHOT_FRAMES=40 FC_SMOKE_PAGE=o3 ./build/fangcun`（最终二进制，22:00，PNG 252KB，.temp/ 不入库）；本会话无视觉核对能力，以渲染不崩＋布局守卫测试通过为证。

### 遗留与未测项

- 真机 gdb 会话（真断点命中/步进/变量）与 Windows 7/10 实机运行：走既定 Win7 VM 批次统一验证，本任务仅到"构建命令级＋协议层假桩"。
- 项目模式"血统未知"细分（外部构建的产物）：按已拍板口径并入确认框分支，不单独探测。

## 提交记录

- b028041 feat(single_file): 单文件调试档 -g/-O0 拼参与血统字段（0111）
- 1f4aa56 feat(project): 项目模式构建档下发与空 BUILD_TYPE 清缓存（0111）
- 0d46495 feat(main): 构建档设置与调试启动三态联动（0111）
- b7f8df3 feat(debugger): 断点撞无调试信息产物显式提示（0111）
- 8e6e6b5 test: 新增 build_flags_test 并补 debugger_test 无符号用例（0111）
