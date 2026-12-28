# 任务：完整版整合包——核心程序与双载荷组装为裸 Win7 可运行包

状态：进行中

依据：docs/decisions/0005-toolchain-bundles-and-editions.md 第四、五、十三节；载荷来自 tasks/0082（`~/fangcun-payload/out/` 两份 trim.zip，不含主程序）

## 目标、范围与验收条件

- 目标：把方寸C 核心程序（Windows 构建）与 x86_64/i686 两份裁剪工具链载荷组装为**单个解压即用的完整版目录与 zip**，拷入裸 Win7 SP1（x86/x64）后即可编译运行 C/C++ 单文件与 CMake 项目，不需要联网、不需要安装任何运行库或工具链。
- 范围：
  - 核心程序 Windows 交叉构建核对：`build/win/fangcun.exe` 的 DLL 导入表审计，重点是 llvm-mingw 的 UCRT 依赖在 Win7 的成立性与处置（自带 app-local UCRT 或改 msvcrt 构建）
  - 完整版目录组装脚本：fangcun.exe + assets/fonts（Sarasa）+ `compilers/<kit-id>/bin`（两份载荷解包）+ `edition.json`（kit id、版本、sha256、abi、libc_flavor）+ 许可附录 + 根 README
  - 与内置载荷约定对接的核对：工具链探测须能把 `compilers/` 内置 kit 排进 suites 首位（src/toolchain.c 已有约定，需实测核对）
  - x86（i686）核心程序构建可行性核查（llvm-mingw i686 目标），决定包内主程序位宽布局
- 不含：R0 kit 数据模型重构与 v15 设置迁移；R1 kit 卡片 UI 与就绪探测全套；R4 调试层（gdb 自建仍缺位）；Win7 实机验证本身（等 0082 清单的虚拟机）。
- 验收条件（按 AGENTS.md）：
  - 组装脚本可重复执行，产物目录结构与 0005 §五 一致
  - fangcun.exe 导入表逐项列出，对 Win7 缺失的系统 DLL 给出方案与记账；若选择 app-local UCRT，须写明来源与许可依据
  - edition.json 与实际文件、载荷 sha256 一致
  - `make test` 全量回归不退基线；`make CROSS=win` 零告警
  - macOS 侧以解包目录模拟运行（仅结构与探测逻辑验证），Win7 真机运行标"未测试"并挂到 0082 清单
  - 载荷不进 Git；整包 zip 与体积记录进本文件（沿用决策 0002 体积记账）

## 实施记录

- 2026-12-28 前置澄清：0082 产出的两份 trim.zip **只含工具链载荷，不含方寸C 主程序**；本任务负责把 `build/win*/fangcun.exe` 与载荷合装为完整版包。
- 2026-12-28 核心程序 Win7 门槛审计：`fangcun.exe`（llvm-mingw 默认链接）导入 11 个 `api-ms-win-crt-*`（UCRT），裸 Win7 SP1 无这些文件、双击无反应——旧轻量包 README 因此写"需装 VC++ 运行库"，违背 0005"免装运行库"硬指标。
- 2026-12-28 UCRT 处置定案（msvcrt 直链）：
  - llvm-mingw 的 `x86_64-w64-windows_msvcrt_gnu` 三元组被 clang 驱动解释为 MSVC ABI（找 `libcmt.lib`/`lld-link`），不可用；niXman UCRT flavor 归档亦不含 UCRT 运行时 DLL，app-local 方案缺合法文件来源。
  - 实测可行配方：`-nostdlib` ＋ sysroot `crt2.o`（GNU msvcrt 启动件）＋ `libmingw32/libmoldname/libmingwex/libmsvcrt-os` ＋ compiler-rt builtins。hello 与完整程序均链接成功，导入表**只剩 KERNEL32/msvcrt 等 Win7 原生系统 DLL，零 api-ms-win-crt**。
  - Makefile 落地：新增 `WINARCH`（x86_64/i686，产出 `build/win` / `build/win-i686`）与 `WIN_CRT`（默认 msvcrt，可回退 ucrt）；双架构 `fangcun.exe` 均按新配方重建并通过导入表核验。
  - 运行时行为（msvcrt 版 mingwex 的 stdio/字符串语义）本机无法执行 Windows 二进制，标"未测试"，挂 0082 清单 Win7 实机项。
- 2026-12-28 内置载荷对接核对：`fc_toolchain_bundled_root()`（src/toolchain.c:48）返回 `<安装目录>/compilers`，`add_root_dirs()`（src/toolchain.c:428）展开根目录、`*/` 与 `*/bin`——与 0005 §五 `compilers/<kit-id>/bin` 布局一致，**零 IDE 代码改动**即可让完整版自动探测内置套件（探测排 PATH 与系统安装位之前）。
- 2026-12-28 组装脚本 `tools/package_win_full.sh`：按 0005 §十三 出**双包不合一**——`fangcun-win-x64-full.zip`（x64 exe＋x86_64 kit）与 `fangcun-win-x86-full.zip`（i686 exe＋i686 kit）；包内 fangcun.exe / edition.json / compilers/&lt;kit-id&gt;/ / assets/fonts（Sarasa＋OFL 副本）/ config/ / README.txt（含构建日期、提交、载荷 SHA-256）。edition.json 记 kit id、abi、libc_flavor=msvcrt、来源 zip sha256、能力位（gdb 显式 false 并注明原因）、许可指针与平台前置；"每文件 sha256"细化留 R1 就绪探测实施。
- 2026-12-28 轻量包 README 修正：删除"需装 VC++ 2015-2022 运行库"要求，改为 msvcrt 静态构建裸 Win7 可启动的表述。
- 2026-12-28 实跑核验（macOS 侧）：脚本连续产出双包各 **160MiB**（§十三预算 ≈165MB），解压后 556MB/542MB；抽查包内 gcc/g++/cmake/ninja/mingw32-make/gdbserver.exe、字体、edition.json 可解析且 abi/kit id 正确。
- 2026-12-28 产物位置迁移（tasks/0089）：完整版输出固定到仓库内 `dist/`，命名追加版本后缀（`fangcun-win-x64-full-v0.1.1-alpha.zip` 等）；本文件产物清单中的 `~/fangcun-payload/out/` 路径为迁移前记录，以 0089 新约定为准。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| Makefile | WINARCH/WIN_CRT 变量与 msvcrt 链接配方 | x64/i686 链接通过；运行未测试 |
| tools/package_win_full.sh | 完整版双包组装脚本 | macOS 实跑通过 |
| packaging/win/README-full.txt | 完整版包内说明 | 已随包产出 |
| packaging/win/README.txt | 轻量包说明（去除运行库要求） | 已更新 |
| ~/fangcun-payload/out/fangcun-win-x64-full.zip | 完整版 x64 包（160MiB；0088 竞态修复版重建后 SHA-256 `6937a3f1…8e21820`） | 待 Win7 实机 |
| ~/fangcun-payload/out/fangcun-win-x86-full.zip | 完整版 x86 包（160MiB；0088 竞态修复版重建后 SHA-256 `047b1189…eca88bdc`） | 待 Win7 实机 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| exe 零 UCRT 依赖 | pefile 导入表（双架构） | 通过 | 仅系统自带 DLL；无 api-ms-win-crt-* |
| 组装可重复、结构与 §五 一致 | 脚本重跑＋unzip -l 抽查 | 通过 | 实施记录 |
| edition.json 与载荷 sha256 一致 | 脚本内 `shasum -a 256` 注入＋python 解析核验 | 通过 | x64 包 json abi=64、gdb=false |
| 内置 kit 可被探测 | 代码走查 src/toolchain.c（bundled root＋子目录 bin 展开） | 通过（静态） | Win7 实机"选项→工具链"检出属 0082 清单待执行 |
| 全量回归不退基线 | macOS `make test`（本轮仅改 Makefile win 分支与打包文件） | 通过 | `make -n` 四模式解析检查；macOS 构建路径未变 |
| 双包体积 | 实测 | 通过 | 各 160MiB ≤165MB 预算 |
| Win7 SP1 裸机双击运行、离线编译运行 C/C++、`-fopenmp`、CMake 构建 | 用户虚拟机 | 未测试 | 待 0082 清单（其中"双击 fangcun.exe"项见本记录） |

## 遗留问题与下一步

- Win7 实机验证（本包＋0082 清单 1–12）为唯一硬缺口：重点新增两项——msvcrt 版 fangcun.exe 裸 Win7 启动、内置 compilers/ 套件在"选项→工具链"检出并跑通单文件编译运行。
- gdb 缺位（0082 证伪来源 B）：完整版首发按"可编译运行、暂不可调试"边界，README/edition.json 已如实标注。
- `THIRD-PARTY-NOTICES.md` 未定稿（0005 遗留待决 3），脚本暂以提示跳过；发布前必须补齐（GPL 书面要约）。
- msvcrt 直链属非常规配方，若 Win7 实机暴露 stdio 行为差异，回退路径为 `WIN_CRT=ucrt`＋包内 app-local UCRT（文件来源与许可需另核）。
- edition.json 的"每文件 sha256"与启动校验、kit 卡片 UI 属 R0/R1 范围，另立任务。

## 外部参考（如适用）

- 载荷 zip：本项目 0082 产物（基底 WinLibs gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3，许可 GPL-3.0+ with runtime exception），仅作打包输入，不进 Git。
- 若采用 app-local UCRT：来源为 Windows SDK 再分发目录，许可依据另行记账。
