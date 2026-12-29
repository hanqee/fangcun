# 任务：0098 载荷裁剪树体积超估分析与二轮深裁候选

状态：分析完成；trim.sh 未改动；深裁执行按门禁待用户拍板

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §7.2–7.4；tools/toolchains.lock.json；交接清单第 7 项

## 目标、范围与验收条件

- 目标：查清裁剪树 528/515MB（x64/i686）较 0005 §7.3 的 477/463MB 超出约 50MB 的去向，产出可执行的分层深裁候选清单。
- 范围：只读分析（体积分类实测 + PE 依赖交叉扫描 + 重复文件核验）；不修改 trim.sh、不重跑载荷构建。
- 验收条件：每个候选删除项有引用扫描证据；明确标注哪些删除依赖 Win7 实机验证或 CMake 定版决策（第 5 项）。

## 分析方法

- 分类体积：`du -sk` 逐目录/逐文件实测（单位 MB，du 口径）。
- 引用扫描：macOS 无可用 objdump PE 解析（llvm-objdump -p 对 PE 无输出），改用 `strings -a` 对 bin + libexec 全部 exe/dll 交叉搜索目标 DLL 名，行级全字匹配；"无引用"仅指工具链自身不导入，运行时库另判。
- 重复核验：`cmp -s` 确认 `x86_64-w64-mingw32/bin/*` 与顶层 `bin/*` 逐字节相同；`stat -f "%l"` 链接数 1 → 是真实重复拷贝而非硬链接。
- 环境：macOS 本机，`~/fangcun-payload/work/mingw64`（528MB）与 `work/mingw32`（515MB），即 12-28 按 tools/trim.sh 产出的两份裁剪树。

## 超估去向（x64 实测，i686 同构）

| 组成 | x64 | i686 | 性质 |
| --- | --- | --- | --- |
| 归档 CMake 全套 + TLS 依赖链（见 Tier B） | ≈90.9 MB | ≈90.5 MB | 12-26 测量后 gdb/CMake 替换复测口径变化所致；§7.3 预估未单列 |
| sysroot `<triplet>/bin` 重复 binutils | ≈18.8 MB | ≈18.9 MB | trim.sh 从未处理 |
| trim 遗漏杂项工具 + 孤儿 DLL（见 Tier A） | ≈11.5 MB | ≈11.2 MB | trim.sh 清单缺口 |
| gcov 三件套 + gprof + gstack | ≈4.3 MB | ≈4.6 MB | §7.2 保留核验项之外，未列删 |

0005 §7.4 记"归档自带 3.30.4"，实测树内 Modules 目录为 `share/cmake-3.31`、lock 已记 3.31，以 3.31 为准。

## 依赖关系关键证据（strings 交叉扫描）

- TLS 链（libcurl→libgnutls→{libnettle-8,libhogweed-6,libunistring-5,libidn2-0,libpsl-5,libtasn1-6,libgpg-error-0,libintl}；libcurl→{libssh2→libgcrypt,librtmp}；libcurl/libarchive/libzip/libuv/librhash）唯一消费方是 `cmake.exe/ctest.exe/cpack.exe/cmcldeps.exe/premake5.exe`；删 CMake 套件即整链释出。libhogweed-8.dll 无任何引用者（死文件，本就可删）。
- 孤儿 DLL（全树 bin+libexec 无引用）：libhiredis、libncursesw6、libncurses6、libpcre-1、libpcre2-8、libreadline8、libsource-highlight-4、libspdlog、libsqlite3-0、libfmt-11（fmt/spdlog 被 cmake/ctest/cpack 引用，属 Tier B 随删）、mman-win、xxhash、libyaml-0、liblzma、libxml2-2（仅被 optscript 引用，两者同删）、libgss-3、libjansson-4、libgomp-plugin-nvptx-1。
- **不可删**（有明确引用者）：libgmp-10/libmpfr-6/libisl-23/libmpc-3（cc1.exe、cc1plus.exe、lto1.exe 动态导入）；libzstd（ld/as/objdump 等 binutils 与 libarchive）；libiconv-2（gcc/g++/cpp 驱动与 cc1、libintl、libunistring）；libintl-8（binutils 全家、mingw32-make）；libexpat-1（cmake/archive，随 Tier B）。
- 运行时库 libgcc_s_seh-1/libstdc++-6/libwinpthread-1/libgomp-1/libatomic-1：用户编译产物运行依赖，§7.1 已裁定保留 libgomp；libatomic 无工具引用但属 GCC 原子操作运行时，保留。

## 二轮深裁候选分层

- **Tier A（与决策无关，可立即入 trim.sh，≈30 MB/树）**：
  - 删除 sysroot `<triplet>/bin/` 整目录（≈19 MB，逐字节重复；删后须验证 collect2/gcc_tooldir 回退到顶层 bin 的 as/ld/dlltool 检索，Windows 实机编译跑通为准）。
  - 删除杂项工具 exe：ndisasm、ytasm、readtags、optscript、genidl、widl、dllwrap、mac2unix、unix2mac、iconv.exe、copypedeps、listpedeps（≈5 MB）。
  - 删除孤儿 DLL（上述清单，fmt/spdlog 归 Tier B）（≈6 MB）。
  - 保留：gdb 依赖的 readline/expat/ncurses 一项 §7.2 曾列为 gdb 保留核验项——gdb 已整件剔除，故 readline/ncurses 可删；expat 随 CMake 定版处理。
- **Tier B（绑定第 5 项 CMake 定版 + Win7 R2，≈91 MB/树）**：若 Kitware 官方 ≥4.2.2 采用，删 `cmake/ctest/cpack/cmcldeps/premake5 + TLS 全链 + share/cmake-3.31 + libfmt/libspdlog/libexpat`，只放官方 `bin/cmake.exe + share/cmake-*/Modules`；若留用归档版，则仅 premake5 可挪入 Tier A，其余全部保留。轻量包不含 CMake，Tier B 整段只影响完整版。
- **Tier C（功能取舍，暂缓 ≈4.5 MB/树）**：gcov/gcov-tool/gcov-dump/gprof/gstack——教学覆盖剖析若立项则需要，不动。
- 预期：Tier A 后 x64 ≈498MB / i686 ≈485MB；Tier A+B（官方 CMake 方案）后 x64 ≈407MB / i686 ≈394MB，回落至 §7.3 预算之下。

## 验证结果

| 项 | 方法 | 结果 |
| --- | --- | --- |
| 两树体积与分类 | du -sk 实测 | 完成（数字见上） |
| TLS 链消费方认定 | strings 全树交叉扫描 | 完成（仅 CMake 五件套） |
| gmp/mpfr/isl/mpc/zstd/iconv/intl 不可删 | strings 交叉扫描 | 完成（cc1/binutils/gcc 驱动引用） |
| sysroot/bin 重复性质 | cmp + stat 链接数 | 完成（真实重复拷贝） |
| Tier A 删除后编译可用性 | — | 未测试（需 Windows 实机；本轮未改 trim.sh、未重跑构建） |

## 遗留问题与下一步

- 二轮深裁的 go/no-go 按交接清单第 7 项待 Win7 实机验证（第 1–3 项）通过后由用户拍板；Tier B 与第 5 项 CMake 定版联动。
- 拍板后落点：tools/trim.sh 增补 Tier A 删除段（含 sysroot/bin 条件注释）、重跑两份载荷并复测、回写 tools/toolchains.lock.json 的 trim_size 与 notes。
- tools/toolchains.lock.json 字段名 `trim_size_bytes` 实际存的是 MB 数值，属记账瑕疵，回写时一并更正。
- 记忆库此前误记 trim.sh 删除 ctest/cpack，已按本次核验修正。

## 参考与追溯

- 0005 §7.2 裁剪清单、§7.3 体积表、§7.4 整件替换（本次回写实测细分）
- tools/trim.sh（59 行版）、tools/toolchains.lock.json（提交 84f8299）
- 测量对象：`~/fangcun-payload/work/mingw64`、`work/mingw32`（不进 Git）
