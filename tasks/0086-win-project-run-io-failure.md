# 任务：Windows 项目模式构建成功但运行报"文件或进程 I/O 失败"根因诊断

状态：已完成（仅诊断，未改代码）；实机日志已回传分析，定论待修复任务

## 目标、范围与验收条件

- 目标：定位用户在真实 Windows 机器上，方寸C 项目模式（CMake 项目 helloc，workspace `D:/codes/helloc`）`cmake` 构建成功（面板显示 `[100%] Built target helloc`）后点"运行"提示"文件或进程 I/O 失败"（`UI_RESULT_IO`，`src/i18n_keys.inl:70`）的根因。
- 范围：只读排查 0081 任务层引入的"项目构建成功→运行"调用链（`src/main.c` run_job worker → `fc_run_spawn` → `fc_proc_spawn`）；不修改任何 `src/` 代码，不提交 Git。
- 验收条件：给出全部可返回 `FC_IO` 的位置（文件:行号）、最可能根因及推理证据、候选修复方案与用户侧最小验证步骤；本文档即交付物。

## 实施记录

- 2026-12-28：通读 `src/main.c`（run_job/job_thread/job_run_loop/job_pump）、`src/project.c`（fc_project_build/fc_project_binary/fc_project_binary_exists/fc_project_run）、`src/single_file.c`（fc_run_spawn/fc_result_name）、`src/process.c`（win_spawn/win_proc_spawn 的 SearchPathW 预探测与 CreateProcessW 错误映射）、`src/single_file_win.inc`、`tasks/0081-run-stdin-streaming.md`，沿调用链枚举 FC_IO 候选点并推演。

### 现象复现路径（用户侧）

1. 项目模式 F5 → `run_project`（main.c:1381）→ `job_start(…, do_run=1, project_mode=1)`（main.c:1153）。
2. worker `job_thread`（main.c:1084）：`fc_project_build` 成功（configure/build 退出码 0，面板输出即证据）。
3. 存在性检查 `fc_project_binary` + `fc_project_binary_exists`（main.c:1122-1123）：若失败会走 `lib_only` 分支提示"仅产出库"（UI_PROJECT_LIB_ONLY），**不是** IO 文案——故可反推该检查已通过、`build` 目录下产物存在。
4. `job_run_loop`（main.c:1021）→ `fc_run_spawn`（single_file.c:423）→ `fc_proc_spawn`（process.c:762）→ `win_proc_spawn`（process.c:677）：此段任一失败即得到 FC_IO。
5. `job_pump` 收尾 `status(a, j->result)`（main.c:1289）→ `fc_result_text(FC_IO)` → `UI_RESULT_IO`"文件或进程 I/O 失败"。

### 关键路径字符串推演（D:/codes/helloc 案例）

- `open_folder`（main.c:488）把对话框返回的路径**原样**存入 `a->workspace`，不做分隔符归一化；"启动时打开上次项目"同样沿用存储形态。workspace 可能是 `D:/codes/helloc`，也可能是 `D:\codes\helloc`。
- `join_path`（project.c:61-67）补分隔符时**固定加 `'/'`**，即使 base 以反斜杠结尾。
- 因此 `fc_project_binary`（project.c:472-482，Windows 分支硬编码 `"%s\\%s.exe"`）组合出的路径**必然混合两种分隔符**，形如 `D:/codes/helloc/build\\helloc.exe`（workspace 为反斜杠时则是 `D:\codes\helloc/build\\helloc.exe`）。
- `fc_project_binary_exists`（project.c:338-348）走 `GetFileAttributesW`，内核路径解析接受 `'/'`，混合分隔符也能命中——与"用户看到的是 IO 文案而不是仅产出库提示"一致。
- `win_proc_spawn` 却把这个混合分隔符绝对路径交给 `SearchPathW(NULL, args[0], L".exe", …)`（process.c:684）做"工具是否缺失"预探测。SearchPathW 文档语义面向**裸工具名按 PATH 搜索**；对自带目录成分的路径，其内部以反斜杠判定相对/绝对成分、以及是否先探测绝对路径本身，公开文档未逐条写明——**混合 `'/'` 分隔符是否导致探测失败需实机确认**，不在此断言。一旦探测失败：`*tool_missing=1` 且返回 FC_OK（process.c:685-688）→ `fc_run_spawn` single_file.c:436 `return FC_IO`（注释 "built binary vanished"），CreateProcessW 根本没被调用。这与"构建成功却报 IO 失败、且运行面板无任何子进程输出"完全吻合。

### FC_IO 候选点全表（构建成功之后、运行阶段可达）

| # | 位置 | 触发条件 | 对 helloc 案例的评估 |
| --- | --- | --- | --- |
| 1 | src/single_file.c:436 | fc_proc_spawn 返回 FC_OK 但 `*tool_missing=1` | **最可能**。来源 A：process.c:684-688 SearchPathW 对混合分隔符绝对路径探测失败；来源 B：process.c:721-730 CreateProcessW 报 ERROR_FILE/PATH_NOT_FOUND |
| 2 | src/process.c:759（win_proc_spawn fail 汇聚点） | CreatePipe/SetHandleInformation 失败(702)、CreateJobObjectW/SetInformationJobObject 失败(711-714)、CreateProcessW 其它错误码(731，如 lpCurrentDirectory 无效报 ERROR_DIRECTORY 267/ERROR_INVALID_NAME 123)、AssignProcessToJobObject 失败(737)、ResumeThread 失败(743)、calloc 失败(693) | 次可能（CreateProcessW 的 cwd 分支）。cwd 取自 `j->run_cwd` 或 `j->workspace`（main.c:1128-1129），可能含 `'/'`；CreateProcessW 的 `lpCurrentDirectory` 对 `'/'` 的容忍度**需实机确认** |
| 3 | src/main.c:1030 | fc_run_spawn 返回 FC_OK 但 `*out==NULL`（防御分支） | 当前实现 FC_OK 时 `*out` 必非空，实际不可达，仅列全 |
| 4 | src/process.c:768 | fc_proc_spawn 内 wide_argv calloc 失败 | 内存耗尽才会，基本排除 |
| 5 | src/main.c:1204 | job_start 里 pthread_create 失败 → status(a, FC_IO)（任务未启动） | 发生在构建之前，与"构建输出已出现"矛盾，排除 |
| 6 | src/project.c:379 | fc_project_build 中 make_dir(build) 失败 | 构建已成功，排除 |
| 7 | src/process.c:530/536/547/563/569/575/586/594/607 | win_spawn（fc_process_run 系）各失败点 | 作用于 cmake 子进程；构建成功即已越过，排除 |
| 8 | src/main.c:1194 | 单文件模式 doc 堆副本 malloc 失败 | 项目模式不走此分支，排除 |

另注：`fc_wide` 对非 UTF-8 路径返回 NULL → FC_INVALID（process.c:774/779），文案是"请先保存…"而非 IO，可排除编码问题直达 IO 的可能。POSIX 的 `fc_proc_spawn`（process.c:274-303）从不置 `*tool_missing`，故 #1 为 **Windows 独有**——与 0081 记录中"macOS 测试通过"一致。

### 最可能根因（结论）

`win_proc_spawn` 用 `SearchPathW` 探测**绝对产物路径**（process.c:684），而该路径由 `fc_project_binary` 硬编码拼成 `'/'`+`'\'` 混合形态（project.c:477 配合 project.c:61-67）。SearchPathW 语义针对 PATH 中的裸工具名，对含目录成分的路径处理不确定；探测失败即 `tool_missing=1` → `fc_run_spawn`（single_file.c:436）报 FC_IO，进程从未被创建。单文件模式不受影响的解释：其产物路径来自 `GetTempPathW`＋`"%s\\program.exe"`（main.c:1110、single_file_win.inc:117），是**纯反斜杠**绝对路径，SearchPathW 按文档对含反斜杠的相对成分仍可正确解析盘符限定路径；项目模式的混合形态则落在文档未保证的灰区（此差异同样需实机确认）。

多配置生成器（VS、Ninja Multi-Config）下产物在 `build/Debug/` 子目录，`fc_project_binary` 只查 `build/` 根 → 存在性检查失败 → 走 lib_only 提示，与本例症状（FC_IO）不同，排除为主因，但属于同函数的相邻缺陷（helloc 用完整版包默认 MinGW Makefiles，产物在 build 根，与现象相符）。

### 候选修复方案（只写方案，不改代码）

1. **（推荐）绝对路径不做 SearchPathW 探测**：`win_proc_spawn`（src/process.c:677-689，顺带 `win_spawn` process.c:519-527 同型逻辑）中，若 `args[0]` 含 `'/'` 或 `'\'`（即调用方给出的是路径而非裸工具名），跳过预探测（可改 `GetFileAttributesW` 存在性检查或直接交给 CreateProcessW），仅对裸名保留 SearchPathW。风险：CreateProcessW 对含目录成分的可执行文件不搜索 PATH，但本 IDE 传给它的运行目标本来就是显式路径，行为兼容；需回归单文件与项目两条路径。
2. **统一产物路径分隔符**：`fc_project_binary`/`fc_project_binary_exists`（src/project.c:338-348、472-482）Windows 分支把整条路径的分隔符归一为 `'\'`（或在 `fc_proc_spawn` 入口统一归一 args[0]/cwd）。改动最小，可作二分实验；风险：只掩盖 SearchPathW 灰区，其它绝对路径调用点仍暴露。
3. **移除运行阶段预探测、信任 CreateProcessW 错误码**：删去 `win_proc_spawn` 的 SearchPathW 步骤，`ERROR_FILE_NOT_FOUND/PATH_NOT_FOUND` 已映射 tool_missing（process.c:721-730）。风险：Windows 上 CreateProcessW **不搜索 PATH**，裸工具名运行会回归为"必缺失"；仅当确认 `fc_run_spawn` 只接绝对路径时可行。
4. **补诊断日志**：`win_proc_spawn` 失败/`tool_missing` 路径目前不写日志（`log_process_call` 只在 fc_process_run 系调用），建议记录 args[0]、cwd、SearchPathW 返回值、GetLastError，后续同类问题可直接从日志二分。风险：无功能风险，仅日志量。
5. **顺带项（非本例主因）**：`fc_project_binary` 未感知多配置生成器输出子目录（project.c:472-482），多配置下会误判 lib_only；建议后续任务处理。

### 用户侧最小验证步骤（快速二分）

1. 让用户在项目根执行 `dir /b D:\codes\helloc\build\*.exe`，确认产物确切文件名与位置（预期 `helloc.exe` 在 build 根）。
2. 设置里开启"开发者模式"（日志级别默认 info；也可环境变量 `FANGCUN_DEV=1`、`FANGCUN_LOG_LEVEL=debug` 覆盖，main.c:239-252），复现 F5 后点菜单"打开日志文件夹"（main.c:4438），取 `<安装目录>\logs\fangcun.log`（安装目录不可写时回落 `%TEMP%\fangcun-logs\fangcun.log`，log.c:200-241）。日志中若只有 cmake 两条 `exec "cmake" …` 而**没有任何运行 exe 的记录**（win_proc_spawn 本就无日志），即可佐证 #1：进程从未创建。
3. 截一张设置里"运行工作目录（run_cwd）"的图；若为空则 cwd=workspace，观察其分隔符形态，区分候选 #1 与 #2。
4. 开发机/Wine 侧最小判定程序（验证 SearchPathW 与 CreateProcessW 灰区语义，各打印 GetLastError）：
   - `SearchPathW(NULL, L"D:/codes/helloc/build\\helloc.exe", L".exe", …)` 与纯反斜杠版本对比返回值；
   - `CreateProcessW(exe, cmd, …, L"D:/codes/helloc", …)` 带 `'/'` 的 lpCurrentDirectory 是否成功。
   两条命令的结果即可在 #1（探测失败）/#2（cwd 失败）间定论。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `tasks/0086-win-project-run-io-failure.md` | 本诊断记录（调用链、FC_IO 候选点全表、根因推演、修复方案与验证步骤） | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| FC_IO 候选点全表 | 通读 main.c/project.c/single_file.c/process.c/single_file_win.inc，静态枚举运行链 | 通过 | 上表文件:行号，均可复核 |
| 根因定位到具体 Windows API 行为 | macOS 交叉阅读，无 Windows 实机 | 未执行 | SearchPathW 对混合分隔符绝对路径、CreateProcessW 对 `'/'` cwd 的行为均标注"需实机确认"；候选修复 4 步二分法待用户/实机反馈 |

## 遗留问题与下一步

- 需用户在 Windows 实机按"最小验证步骤"回传：build 目录产物清单、日志片段、run_cwd 设置，以在候选 #1 与 #2 之间定论。
- 定论后按候选修复方案 1（辅以 4 补日志）开修复任务；多配置生成器产物目录（候选 5）另立任务。
- 单文件模式在 Windows 未收到同类报告，但候选方案 1/2 的改动会同时覆盖其路径，修复时需回归单文件运行。

## 外部参考（如适用）

- 无外部源码引入。Windows API 语义参考 Microsoft Learn《SearchPathW》《CreateProcessW》公开文档；其中文档未覆盖的混合分隔符行为已明确标注需实机确认，不作断言。

## 实机日志回传分析（2026-12-28 18:59 会话，完整版 x64 包）

- 日志来源：`D:\fangcun-win-x64-full\fangcun\`，dev=1 level=info。两轮 configure+build 全部 `ok code=0`（cmake 路径即内置 `compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin\cmake.exe`，混合分隔符形态）；**运行阶段无任何 `proc exec` 记录**；app exit rc=0。
- 佐证①（失败位置收束）：复核 `job_run_loop`（main.c:1021-1082），运行阶段能把 result 置 FC_IO 的入口只有 `fc_run_spawn` 一处；stdin/读循环不置 FC_IO。故故障确定落在 win_proc_spawn（process.c:677-759）的 FC_IO 两分支之一：预探测判缺（→single_file.c:436）或 fail 汇聚点（process.c:759）。运行无日志是该函数本就缺日志（候选修复方案 4），不构成独立证据。
- 佐证②（削弱原首选假设）："SearchPathW 对混合分隔符绝对路径必失败"被本机证据**证伪**：`win_spawn` 的同型预探测（process.c:519）对 `…compilers/winlibs-…/bin\cmake.exe` 成功放行、构建照常执行。项目产物路径与已验证形态的唯一字符串差异是文件名前的**双反斜杠**（`fc_project_binary` 的 `"%s\\%s.exe"` 拼在 `join_path` 产出的 `D:\codes\helloc/build` 之后，得 `D:\codes\helloc/build\\helloc.exe`）；该差异是否令探测失败仍属灰区，需实机判定程序确认。
- 新排除/弱化：模板 `app_cmake_text`（project.c:198-209）未注入 `-static`，但纯 C hello 在 winlibs msvcrt 套件下通常仅依赖系统 DLL，"CreateProcessW 缺 DLL（127）→fail"候选弱化（若用户改过 link_libs 或为 C++ 项目则回升）；`fc_command`/`fc_quote` 对含分隔符路径正常加引号，引号问题排除。
- 定论两步（下一步动作）：
  1. 用户在该机 cmd 执行 `D:\codes\helloc\build\helloc.exe`：能跑则产物有效性无虞、聚焦 `\\` 双分隔符预探测灰区；报缺 DLL 则转向 CreateProcessW 失败分支。
  2. 开修复任务实施方案 1（`args[0]` 含路径分隔符即跳过 SearchPathW 预探测，win_proc_spawn 与 win_spawn 同型处一并处理）＋方案 4（win_proc_spawn 记录 args[0]/cwd/SearchPathW 结果/GetLastError）。方案 1 同时消除双反斜杠灰区，属直接修复；日志补丁使残余分歧可一次定论。
