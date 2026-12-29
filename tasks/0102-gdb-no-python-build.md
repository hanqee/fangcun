# 任务：0102 零 Python gdb 15.2 交叉构建脚本与依赖梳理（清单第 4 项 / 0005 来源A）

状态：完成（双架构交叉构建与双哨兵通过、已装载荷树；Win7 实机未测，留 VM 批次）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §十（来源 A 唯一路径：自编 `--without-python`；来源 B niXman gdborig 已证伪）；§四 gdb 探测哨兵（导入表不含 libpython）；tasks/0082 实测记录。

## 目标、范围与验收条件

- 目标：固化可复现的 gdb 无 Python 交叉构建路径（脚本＋依赖记账＋哨兵检查），为 R4（MI 调试核心）与完整版载荷 gdb 槽铺路。
- 范围：`tools/build_gdb.sh`（新建）、`tools/toolchains.lock.json` 增 gdb 段、本记录；**不做** MI 客户端代码（第 20 项）、不改选项页。
- 验收条件：
  - 依赖口径以 gdb-15.2 源码实测为准（内嵌组件清单、configure 开关有效性逐一核对）。
  - 构建宿主为 llvm-mingw 的 `*-w64-mingw32`（msvcrt）三元组，不使用 WinLibs 树内 Windows 二进制做编译。
  - 产物双哨兵：`objdump -p` 导入表与 `strings` 均无 libpython。
  - gdb.exe 装入解压树后重打载荷 zip 的清单联动（0005 §7.2"保留核验项"）在记录中写明。

## 依赖梳理结论（源码 tarball 实测，2026-12-29）

- 源码：`gdb-15.2.tar.xz`（sourceware 官方 releases；本机 sha256 `83350ccd35b5b5a0cba6b334c41294ea968158c573940904f00b92f76345314d`，23.2MB，下载核对通过）。
- tarball 顶层已内嵌：`readline/ zlib/ libiberty/ gdbsupport/ libdecnumber/ libbacktrace/ libsframe/ libctf/ bfd/ opcodes/ gdbserver/ gnulib/`——无需外部 readline/zlib。
- configure 开关逐一核对（`gdb/configure.ac`）：
  - `--without-python` 有效（with-python 包支持 without 形态）。
  - `--without-expat` 有效（`with_expat=no` → `HAVE_LIBEXPAT=no`，仅警告功能退化）。
  - gmp 无强制依赖（top-level 的"requires GMP"报错仅针对 GCC 构建；gdb 子项目无 gmp 必需检查，交叉环境自然缺席）——脚本不加 `--without-gmp`。
  - `--disable-binutils` 只产 gdb；`MAKEINFO=true` 跳过 texinfo。
- 交叉工具链：`/Users/hanqee/toolchain/llvm-mingw` 提供 `x86_64/i686-w64-mingw32-clang`（msvcrt 运行时三元组）与配套 objdump/strip；方寸C 本体 Windows 包即用该三元组构建（Makefile WINARCH）。
- 载荷树：`~/fangcun-payload/work/mingw64`、`work/mingw32` 解压树仍在，可直接 `--install` 装 gdb.exe。
- 历史坑（沿用 0005 §7.2）：归档 gdb 双架构均链 libpython3.9 已剔除；`gdb-check/` 为当时验证目录。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| tools/build_gdb.sh | 交叉构建脚本（configure/make/双哨兵/可选装树） | 已建 |
| tools/toolchains.lock.json | gdb 段锁定（版本/URL/sha256/开关/依赖哈希/补丁与产物口径） | 已改 |
| tasks/0102-gdb-no-python-build.md | 本记录 | 持续更新 |

## 验证结果

- 源码下载与哈希：`gdb-15.2.tar.xz` 实测 sha256 `83350ccd…5314d`，已写入 lock 文件 gdb 段。
- x86_64 交叉 configure 实测（2026-12-29，llvm-mingw `x86_64-w64-mingw32-clang`）：**失败于硬依赖**——`Building GDB requires GMP 4.2+, and MPFR 3.1.0+`，无 `--without` 开关可绕。此前"交叉环境 gmp 自然缺席即可"的判断被源码证伪，脚本已改为先交叉构建 gmp 6.3.0＋mpfr 4.2.2（同三元组、静态、per-arch prefix），再以 `--with-gmp/--with-mpfr` 指入。
- make 阶段实测两坑（2026-12-29）：
  1. **clang 枚举折叠**：`gdbsupport/enum-flags.h:97` 的 `static_cast<bool>(T (-1) < T (0))` 在 llvm-mingw clang 23.1.8 下报 `non-type template argument is not a constant expression`（无点分版本枚举值域越界折叠判非常量），`-fno-strict-enums`/`-fms-extensions`/`-std=gnu++17` 均无效（最小样例逐一实测）。修法：构建期 sed 补丁改为 `static_cast<bool>((__underlying_type (T)) (-1) < 0)`（clang 扩展直接取底层类型符号性；与 GCC 原语义按各自 ABI 自洽）。全源码树该表达式仅此一处（grep 核实）。补丁已入脚本 1a 步（幂等）。
  2. 首轮 make 101 个 error 全部同源于该头文件（各 TU 重复计入）。
- gmp 6.3.0＋mpfr 4.2.2 静态交叉构建：镜像回退下载后编译通过（`prefix-x86_64/lib/libmpfr.a` 产出），configure 过依赖检查。
- 依赖 URL 探测：gmp-6.3.0.tar.xz（gmplib.org）200；mpfr 4.2.1 无 .xz（仅 .gz），改用 mpfr-4.2.2.tar.xz（200）。
- 实际下载时 gmplib.org 连接超时（curl 28，2026-12-29）；镜像探测：ustc 403、tuna gmp 200、ftp.gnu.org gmp/mpfr 均 200。脚本已改为 `fetch()` 多镜像回退（gmp：ftp.gnu.org → tuna → gmplib.org；mpfr：mpfr.org → ftp.gnu.org → tuna），带 `.part` 临时名防半包。
- `bash -n tools/build_gdb.sh` 通过；`--without-python/--without-expat/--disable-binutils` 开关有效性已对 `gdb/configure.ac` 与顶层 `configure.ac` 源码核对。
- make 全量构建（x86_64 与 i686，2026-12-29）：**通过**。链接真身落在 `.libs/gdb.exe`（顶层 gdb.exe 为 22KB libtool 残壳，仅 3 个 api-ms 导入且无符号——首轮"OK 24K"即误检该壳），脚本已改为优先取 `.libs` 真身并加 1MB 下限防呆。
- 双哨兵（`objdump -p` 导入表 grep libpython ＋ `strings -a` grep libpython）：x86_64（PE32+，strip 后 8.6MB）与 i686（PE32，strip 后 8.5MB）均**零命中**。
- i686 构建中一条 `libtool: link: warning: undefined symbols not allowed in ... shared libraries` 出现在中间库链接阶段，最终 exe 链接完整通过，判为无害（未影响产物）。
- 装树：`work/mingw64/bin/gdb.exe`（--install）与 `work/mingw32/bin/gdb.exe`（i686 树根不在 --install 覆盖内，手工 cp，脚本用法注释已说明）；重打载荷 zip 时按 0005 §7.2 复核清单。
- 依赖实测 sha256 已回写 lock（gmp `a3c2b802…8898`、mpfr `b67ba038…ce01`，本机下载核对）。
- Win7 实机跑 `gdb --version`＋MI 冒烟：**未执行**（wine 本机不可用；留 VM 批次）。

## 遗留问题与下一步

- **本步之后**：跑 `tools/build_gdb.sh x86_64` 全流程（gmp/mpfr→gdb），失败点回写本记录。
- 产物需在 Win7 VM 上实跑 `gdb --version` 与 MI 冒烟（wine 本机不可用，已核实）。
- 载荷 zip 重打与体积复测（0005 §7.4 口径：自编译无 Python gdb 替换后包体积应下降）属 R5/第 23 项。
- gdb.exe 进 kit 后 `fc_kit_refresh` 的 has_gdb 探测（含导入表哨兵）属 R1/第 22 后续批次。
- STL 渲染对退化功能面（无 Python printer、无 expat）的覆盖评估属第 20 项。
