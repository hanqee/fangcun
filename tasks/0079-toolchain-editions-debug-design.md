# 任务：工具链双形态与零 Python 调试链设计

状态：已完成（设计阶段；未改任何代码，实施未开始）

## 目标、范围与验收条件

- 目标：为方寸C 设计完整版／轻量版双形态（同一内核）与内置工具链载荷方案，并确定 Windows 7 优先约束下的调试器技术路线。
- 范围：决策文档 `docs/decisions/0004-main-c-refactor-plan.md`（main.c 应用层重构方案）与 `docs/decisions/0005-toolchain-bundles-and-editions.md`（本方案 v2）；含载荷归档的裁剪与体积实测。不含任何 `src/`、Makefile、打包脚本改动。
- 验收条件：六个产品决策全部有明确裁定记录；载荷体积有实测数字而非估算；调试路线在"裸 Win7 免装运行库、零 Python"两个硬约束下自洽；每阶段有验证门禁与遗留项清单。

## 实施记录

- 2026-12-26：审阅 src/main.c（app_state 约 150 平铺字段、draw_frame 约 1300 行）确立 0004 三阶段重构方案；起草 0005 v1（kit 抽象、edition-as-data、许可合规、R0–R5）。
- 2026-12-26：用户裁定六项决策（Win7 硬指标＝机房免联网免装运行库解压即用；32/64 位双包不合并；macOS/Linux 首发轻量；必须含 C++；调试走自研 GDB/MI）。
- 2026-12-26～27：对 WinLibs 非 LLVM r3 双归档（`winlibs-{x86_64-posix-seh,i686-posix-dwarf}-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`）在临时目录完成解压、按裁剪清单删减、压缩与核心文件终检；实测载荷 zip x64 136.3MB／i686 135.9MB，完整包约 165MB、轻量包约 28MB。
- 2026-12-27：双架构均确认归档 gdb 链 `libpython3.9.dll`（Python 3.9 起不支持 Win7）；原"自编 gdb 链 Python 3.8"路线被用户否决（不引入任何 Python），改为 **gdb `--without-python` ＋ IDE 侧 STL 格式化**；确认该选择顺带消除 Win7 Python 兼容问题并缩小包体。0005 重写为 v2。

- 2026-12-27：用户追加裁定 **libgomp 保留**（信奥学生是重要用户群，`-fopenmp` 须开箱可用，代价约 1–2MB）；同时纠正 CMake 策略——归档自带 3.30.4 为零工作量首选候选，Kitware 官方 ≥4.2.2 降为升级候选，R2 实机二选一。0005 第一、七节与遗留待决同步更新。

- 2026-12-27：交互审查报告归档为 docs/interaction-review-2026-12.md（关键证据抽查属实），整改批次建记录 0080–0083；统一实施排序定案为 docs/decisions/0006-implementation-roadmap.md（M0–M5，本设计相关阶段 R0–R5 映射入 M2/M3/M4/M5）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `docs/decisions/0004-main-c-refactor-plan.md` | main.c 应用层重构方案（P1 拆状态／P2 对话框栈／P3 绘制分层） | 已生成，待评审 |
| `docs/decisions/0005-toolchain-bundles-and-editions.md` | 双形态与工具链载荷设计 v2（含实测体积、裁剪清单、零 Python 调试链、发布矩阵、R0–R5） | 已生成，待评审 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 载荷裁剪不破坏核心工具 | macOS 本机解压 WinLibs r3 双归档，按清单删减后逐项核验 gcc/g++/gdb/cmake/ninja/mingw32-make/ld/as/ar/objdump、libstdc++(.a+dll)、libwinpthread、gdb 依赖库 | 通过 | 0005 第七节；临时目录已清理 |
| 完整包体积 | 裁剪后 zip 实测 | 通过（x64 136.3MB／i686 135.9MB 载荷） | 同上 |
| gdb 的 Python 依赖 | 双归档 `mingw32/bin` 依赖检查 | 通过（确认均链 libpython3.9，故必须剔除） | 0005 第 7.4 节 |
| msvcrt flavor 免 UCRT | 依据此前 llvm-mingw `-static` 实测教训 + flavor 链接目标判断 | 未执行（待 R2 干净 Win7 实机验证） | 0001/0005 遗留门禁① |
| Win7 实机（解压即用、编译运行、断点） | 需干净 Win7 SP1 x86/x64 环境 | 未执行 | 列为 R2 spike 前置 |

## 遗留问题与下一步

- 无 Python gdb 来源定案（niXman `gdborig.exe` 存在性核验 vs 自编 `--without-python`），R2 内完成。
- CMake 定版：归档 3.30.4（零工作量首选候选）与 Kitware 官方 ≥4.2.2（升级候选）在裸 Win7 实机各跑一次构建后二选一。
- 替换 gdb／调整保留清单（libgomp 回留、约 +1MB）后需复测整包体积。
- GPL 书面要约文本：见 0005 遗留待决。
- 实施按 R2 → R0 → R1 → R3 → R4 顺序，另立任务记录。

## 提交记录

- 2026-12-27 本地提交四组，未推送：`8cccbd5` 0004 重构方案、`19078b5` 修正 0004 标题编号、`d5507fb` 0005 设计 v2、`8f38c11` 本任务记录。
- 2026-12-27 补交 `d84402d`（0005 保留 libgomp 定案与 CMake 策略修正）及本记录补记一笔；除上述外无剩余未提交项。

## 外部参考（如适用）

- 仅作研究与拟引入载荷：WinLibs（gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3 双归档）、niXman mingw-builds 归档（gdborig 候选）、Kitware CMake 官方发行 zip（≥4.2.2）、msys2 issue #4119（Python 3.9 Win7 不支持）。均未并入仓库；拟按 0005 第九节以 lock 清单 + 拉取脚本 + 许可副本方式引入。
- IDE 侧 STL 格式化：gdb GPL pretty printer 仅作布局理解，实现按 libstdc++ 头文件独立编写，不转写 Python 代码。
- 2026-12-27 三远端推送：`git push {origin,gitee,gitcode} main`，快进区间 `d579904..ff72e35`，三处 `ls-remote` 核对 tip 均为 `ff72e35d994d…`，gitcode 钩子检查 PASSED；本补记提交随后同推，三远端与本地位图一致。
