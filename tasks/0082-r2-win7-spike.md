# 任务：R2 spike——完整版载荷裸 Win7 实机验证

状态：进行中（载荷组装与本机核验完成；裸 Win7 实机验证待用户虚拟机就绪）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md 第七、十五节（门禁①）

## 目标、范围与验收条件

- 目标：用最小成本证实或证伪"完整版方寸C 在裸 Win7 解压即用"，关闭 0005 遗留待决 1、2，产出可写进 README 的支持边界。
- 范围：
  - 按 0005 第 7.2 清单从 WinLibs r3 双归档组装两份载荷（libgomp 回留）
  - 核验 niXman 归档 `gdborig.exe`（双架构存在性、版本、裸 Win7 可用性），定案无 Python gdb 来源 A/B
  - CMake 3.30.4 与 Kitware ≥4.2.2 各跑一次真实构建，定版
  - 断网 Win7 SP1（x86/x64）验证：单文件 C/C++ 编译运行、`-fopenmp` 冒烟、CMake 项目构建、gdb 断点/单步（IDE 未实现前用 CLI 代验）、gdb 导入表零 libpython
  - 替换组件后复测整包体积
- 不含：IDE 侧任何代码改动；R0/R1 实施。
- 验收条件：逐项记录系统版本、组件版本、通过/失败/未测试；结论回写 0005（状态改"已实施"或记录证伪项与修正方案）。

## 实施记录

- 2026-12-28 载荷来源定案（macOS 侧）：采用 `~/Downloads` 既有归档，未重新下载——
  - `winlibs-x86_64-posix-seh-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`（97M）与 `winlibs-i686-posix-dwarf-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`（96M）：载荷基底（含 LLVM 的 r3 变体不用）。
  - niXman mingw-builds 14.2.0 msvcrt 归档 `x86_64-14.2.0-release-posix-seh-msvcrt-rt_v12-rev2.7z`、`i686-14.2.0-release-posix-dwarf-msvcrt-rt_v12-rev2.7z`：仅用于核验 gdb 备选来源 B。
- 2026-12-28 解压：py7zr 1.0.0 不支持 WinLibs r3 的 BCJ2 滤镜（实测 `Unsupported compression method`，归档尾部 folder 含 `0303011B`），改用 macOS 系统 `bsdtar`（libarchive）解压成功；niXman 归档为 LZMA2，py7zr 可用。
- 2026-12-28 gdb 核验（**证伪 0005 §7.4 备选来源 B**）：niXman 打包语义与假设相反——84KB 的 `gdb.exe` 只是设 `PYTHONHOME` 后拉起 `gdborig.exe` 的外壳（导入表仅 KERNEL32/msvcrt），真正的 11.9MB `gdborig.exe` 静态导入 `libpython3.12.dll`（无延迟加载），缺 libpython 无法启动。WinLibs 归档 `gdb.exe` 亦静态导入 `libpython3.9.dll`。两来源均不满足零 Python。定案：gdb 只能走来源 A（自建 `--without-python`），本轮未实施；两份载荷按清单**移除 gdb.exe**、保留 `gdbserver.exe`（导入表无 libpython，实测）与 gdb 运行库依赖（readline/iconv/intl/expat/ncurses 等，留待自建 gdb 复用）。
- 2026-12-28 裁剪（`~/fangcun-payload/trim.sh`，两树各一遍）：按 §7.2 删除 Python3.9（libpython dll/a、lib/python3.9、share/gcc-14.2.0 打印机、share/gdb/python）、gdb.exe、Fortran（f951、gfortran、libgfortran/libquadmath dll+a、finclude、libcaf_single）、ObjC 前端（cc1obj/cc1objplus 约 68MB）、g++-mapper-server、libssp、lto-dump、doxygen/cppcheck/ctags/yasm/vsyasm/nasm/jwasm/dos2unix/unix2dos/pexports/gendef/ccache/libyasm.a、share/Cppcheck、clang 分析器包装（本归档无）、UWP/OneCore/WindowsApp 导入库（6 个约 30MB）、locale/info/man/doc。libgomp（含 nvptx 插件 dll）按用户裁决保留。
- 2026-12-28 裁剪后体积：x64 树 529MB（原 863MB）、i686 树 515MB（原 859MB），比 §7.3 预估（477/463MB）各多约 50MB——差额为预估未列明的保留项（如 nettle/gnutls/curl/archive 等 DLL 链与 sysroot 导入库），未再激进裁剪以保功能完整。
- 2026-12-28 KEEP 清单核验（双树）：gcc/g++/cpp/ld/as/ar/nm/ranlib/objdump/gcc-{ar,nm,ranlib}/cmake/ninja/mingw32-make 全在；libstdc++-6、libgcc_s_seh-1（x64）/libgcc_s_dw2-1（i686）、libwinpthread-1、libgomp-1、zlib1、libzstd、libintl-8、libgmp-10、libmpfr-6、libisl-23 及 gdb 依赖 DLL 就位；全树无残留 python 文件；无符号链接。nettle/hogweed 被 libcurl/libgnutls/libarchive/libzip 等 DLL 引用，保留。
- 2026-12-28 打包：`zip -r -9 -X` 生成两份载荷（ZIP 格式决策不变，裸 Win7 资源管理器可解压）——
  - x86_64：141MiB、8731 项，SHA-256 `5f5dc975…ccf22e03`
  - i686：141MiB、8268 项，SHA-256 `25e02296…4adeaa0f`
  - 对比 §7.3 预估（≈136MB zip）：树体积多出约 50MB 但 zip 压缩率相近，实际接近预估。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| ~/fangcun-payload/work/mingw64/ | x86_64 裁剪后工具链树（529MB） | 本机核验通过；不进 Git |
| ~/fangcun-payload/work/mingw32/ | i686 裁剪后工具链树（515MB） | 本机核验通过；不进 Git |
| ~/fangcun-payload/out/fangcun-mingw-x86_64-gcc-14.2.0-winlibs-trim.zip | 完整版 x64 载荷（141MiB，SHA-256 `5f5dc97597cc545a2b50a5cbea86a039924fbd6606650554c7d845a0ccf22e03`） | 待 Win7 实机验证 |
| ~/fangcun-payload/out/fangcun-mingw-i686-gcc-14.2.0-winlibs-trim.zip | 完整版 i686 载荷（141MiB，SHA-256 `25e022968c20dfdd372a19cf9d747bc9c77084d20dbf2164e2624ee74adeaa0f`） | 待 Win7 实机验证 |
| ~/fangcun-payload/trim.sh | 可复现裁剪脚本（§7.2 清单） | 已用于双树 |
| ~/fangcun-payload/gdb-check/ | niXman gdb 核验样本 | 结论已出（来源 B 证伪） |
| 本记录 + 0005 更新 | spike 证据与定案 | 0005 §7.4 待回写 |
| tools/toolchains.lock.json（拟） | 定案后的锁定清单起点 | 待验证 |

## 逐项验证操作清单（裸 Win7 SP1 虚拟机，断网执行）

前置：Win7 SP1 x64 与 x86 各一台（干净系统、无运行库预装），载荷 zip 经共享目录/拷贝入虚拟机。逐项记录系统版本、命令输出关键行与通过/失败。

1. **解压可用性**：资源管理器直接解压对应架构载荷到 `C:\tc\`（另复制一份到含空格与中文的路径如 `D:\机房 工具链\`），确认无“不支持的压缩方式”类错误（裸 Win7 仅原生支持 ZIP）。
2. **组件自检**（cmd，`set PATH=C:\tc\mingwXX\bin;%PATH%`）：`gcc --version`、`g++ --version`（应 14.2.0）、`gfortran --version`（应报“不是内部或外部命令”，证明已裁净）、`where gdb`（应无，gdb 缺位属预期）、`gdbserver --version`、`cmake --version`（记录内嵌版本，约 3.31.x）、`ninja --version`、`mingw32-make --version`、`ld --version`、`objdump --version`。
3. **单文件 C**：`hello.c`（stdio＋`scanf` 交互）`gcc hello.c -o hello.exe` 后双击与 cmd 运行各一次，验证输出、退出码与 stdin。
4. **单文件 C++**：`hi.cpp`（iostream＋fstream 写读 UTF-8 中文与 GBK 文本），`g++ hi.cpp -std=c++17` 运行。
5. **OpenMP 冒烟**：`omp.c` 用 `#pragma omp parallel for`，`gcc -fopenmp` 编译运行（验证 libgomp-1.dll 可加载）。
6. **链接形态**：同一程序分别默认动态链接与 `-static` 链接，均须在裸机直接运行（msvcrt 为系统自带；确认无 mingvcr/UCRT 缺失弹窗）。
7. **非 ASCII 路径**：在步骤 1 的中文空格目录重复 3–5（编译与运行），验证路径处理。
8. **CMake 项目**：最小 `CMakeLists.txt`（C 与 C++ 各一目标），`cmake -G "MinGW Makefiles"` 与 `cmake -G Ninja` 分别配置＋构建＋运行；记录内嵌 CMake 是否全绿。
9. **Kitware ≥4.2.2 对照**：另装 Kitware 官方 zip 版（先确认该版本仍可在 Win7 启动），重复步骤 8；据此定案载荷内 CMake 保留 3.31 还是升级（§7.4）。
10. **gdb（来源 A 就绪后）**：自建 `--without-python` gdb 放入载荷后，CLI 断点/单步/print/continue 全流程；并确认启动无任何 libpython 缺 DLL 报错（导入表本机侧已核 pefile）。
11. **体积与内存记账**：记录解压后整树大小、zip 大小；`gcc` 编译峰值内存（任务管理器或 `testlimit` 近似），对照机房 <50MB 预算说明工具链进程外记忆。
12. **双架构对称**：x86 虚拟机上以 i686 载荷重复 2–8；x64 机器验证 x64 载荷。注明 i686 载荷亦可在 x64 Win7 运行（wow64）。

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 载荷组装（§7.2 裁剪＋ZIP 重打包） | macOS bsdtar 解压＋trim.sh＋zip -9 | 通过 | x64 529MB/i686 515MB；zip 与 SHA-256 见下 |
| gdborig.exe 核验（来源 B） | pefile 解析导入表（macOS） | 失败（证伪） | gdborig.exe 静态导入 libpython3.12.dll，无延迟加载；gdb.exe 仅为外壳 |
| gdb 最终来源 | — | 定为来源 A（自建） | 0005 §7.4 需回写；载荷本轮不含 gdb.exe |
| 组件与 KEEP 清单完整性 | 双树文件存在性＋残留扫描 | 通过 | 工具/DLL 全位、无 python 残留（实施记录） |
| 裸 Win7 x64/x86 全流程（清单 1–12） | 用户虚拟机 | 未测试 | 待虚拟机就绪后按清单执行 |
| CMake 版本定案（3.31 vs Kitware ≥4.2.2） | Win7 实机 | 未测试 | 清单步骤 8–9 |

## 遗留问题与下一步

- Win7 虚拟机环境由用户准备，为本任务唯一硬前置；就绪后按"逐项验证操作清单"1–12 执行并回填验证结果。
- gdb 来源 B（niXman gdborig.exe）已证伪：其本体静态链接 libpython3.12.dll。来源 A（llvm-mingw 交叉自建 `--without-python` gdb）尚未实施，载荷暂不含 gdb；IDE 调试功能（R4）以来源 A 产物为前提。
- 载荷树体积比 §7.3 预估各多约 50MB（保留项见实施记录），是否进一步裁剪（如 nettle/gnutls/curl 链、msvcr1xx 导入库）待 Win7 实测后按“功能不受损”原则评估。
- CMake 定案（内嵌 3.31 vs Kitware ≥4.2.2）待清单步骤 8–9。
- 结论已回写 0005 §7.4（gdb 来源定案段）；完整版整包体积预算（≈165MB）待与方寸C 主程序合并打包后复测。
- spike 通过后进入 R0（kit 模型）；失败则回 0005 修订载荷选型。

## 外部参考（如适用）

- WinLibs / niXman / Kitware 归档：仅作研究与载荷拟引入，来源版本按 AGENTS.md 第四节在本记录留痕；载荷不进 Git。
