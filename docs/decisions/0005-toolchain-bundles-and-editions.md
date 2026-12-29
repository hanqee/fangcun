# 决策 0005：工具链内置与完整版／轻量版双形态设计（v2）

状态：**方向已定稿，待实施评审，未改任何代码**。v1 的六个待决问题已全部裁定（见第十三节决策记录）；调试路线由"自编 gdb 链 Python 3.8"改为**零 Python 方案**（gdb `--without-python` ＋ IDE 侧 STL 格式化），载荷来源与体积已完成实测。

## 一、产品决策（用户裁定，2026-12-26）

| 事项 | 决定 |
| --- | --- |
| Win7 硬指标 | **机房免联网、免装运行库、解压即用**；MinGW 14.2，能精简的全部精简 |
| 位宽 | 32 位与 64 位各自独立双包，**不合并**为单一多架构包 |
| macOS / Linux | 首发只出轻量形态，可接受 |
| C++ | 完整版**必须**含 C++（g++ + libstdc++），与 C 同为一级支持 |
| 调试 | 自研 GDB/MI 驱动；**零 Python 依赖**——gdb 用 `--without-python` 构建，STL 显示由 IDE 侧 C 代码实现 |
| OpenMP | 载荷**保留 libgomp**（2026-12-27 追加裁定）：信奥学生是重要用户群，`-fopenmp` 须开箱可用 |
| 版本变体 | 同一个内核 + 载荷有无，禁止编译期分叉 |

## 二、现状盘点

部分考虑了检测，完全没考虑发布形态，调试器整层缺失：

| 事项 | 现状 | 证据 |
| --- | --- | --- |
| 内置目录约定 | **已有槽位**：`<安装目录>/compilers` 已实现并参与扫描，且优先于 PATH | src/toolchain.c `fc_toolchain_bundled_root`；src/main.c `rescan_toolchains` |
| 实际打包 | **没有载荷**：`package-win` 只拷 exe、字体、README | Makefile:165-176；packaging/win/README.txt |
| make | 有：`fc_suite.make` 随套件配对 | src/toolchain.h:17；src/project.c:421-424 |
| ninja | **无**：不参与探测，生成器硬编码 | src/project.c:412-416 |
| gdb | **全无** | docs/fangcun-vs-panda-cpp-settings-gap.md:60（唯一 ★★★ 缺口） |
| 版本变体概念 | **无**："轻量版"是事实状态而非设计 | src/ui_settings.h v14 散字段 |

今天的方寸C 实际就是"无意的轻量版"；本方案是把检测雏形补成完整的工具链供给层，不是推翻重来。

## 三、内核通用的硬约束

定义：**完整版＝同一个内核 + 一份工具链载荷；轻量版＝同一个内核、载荷缺席。**

- 禁止任何 `#ifdef FC_EDITION_FULL` 式功能分叉进入 `src/`；变体差异只存在于打包目标、载荷目录、README。
- 内核启动时探测 `<安装目录>/compilers` 是否有合法 kit，结果作为能力位上报 UI，两版走同一条代码路径。
- **两版是同一个 exe**：轻量用户放入载荷目录即变完整版，无需换程序；CI 只产一个二进制；两版行为不可能漂移。

**设计红线：解析与选择的最小单位是 kit（编译器 + make + ninja + gdb + sysroot），不是单个工具。** 不允许"内置 gcc 配系统 gdb"——DWARF 版本错配会让断点命中但变量视图乱码，这类 bug 极难归因。缺 gdb 的 kit 只能降级为"可编译、不可调试"，禁止跨 kit 补槽位。

## 四、kit 数据模型

```c
typedef enum { FC_KIT_BUNDLED, FC_KIT_PINNED, FC_KIT_SYSTEM } fc_kit_origin;

typedef struct {
    char root[FC_PATH_CAP];          /* 工具集根，<root>/bin 为实际目录 */
    fc_kit_origin origin;            /* 决定 UI 徽标与只读性 */
    int abi;                         /* 32 / 64，调试器位宽必须与被调试程序一致 */
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP];
    char make[FC_PATH_CAP], ninja[FC_PATH_CAP], gdb[FC_PATH_CAP];
    unsigned has;                    /* 槽位位图，构成能力位 */
    char libc_flavor[8];             /* "msvcrt" / "ucrt" / "system"：Win7 关键 */
    char id[64], version[96];
    int probe_state;                 /* 未探测 / 通过 / 失败 */
} fc_kit;
```

- 解析顺序沿用现有雏形并正式化：**用户钉住 > 内置 > 系统 PATH**。
- `fc_toolchains`（src/toolchain.h:20-27）改为持有 `fc_kit kits[]`。
- **cmake 与 git 不属于 kit**（与编译器无 DWARF 耦合），保持独立槽位但记录 origin。
- 设置迁移 v14 → v15：散字段命中某 kit 则转"选中该 kit"，否则生成"手动指定"伪 kit，老用户配置无损。

## 五、载荷目录与 manifest

```
fangcun/
├── fangcun.exe
├── edition.json              # 载荷清单；缺失或 bundle=false → 轻量形态
├── compilers/<kit-id>/bin/   # cc/cxx/make/ninja/gdb
├── tools/cmake/
├── assets/fonts/
└── config/
```

`edition.json`：内核兼容下限、kit id 与版本、每文件 sha256、abi、libc_flavor、许可文件指针、平台前置条件。

三条行为约束：

1. **只读**：内核绝不写 `compilers/` 与 `tools/`（机房常有只读目录/还原卡）。
2. **校验失败即不列出**：sha256 不匹配的 kit 摘除并在选项页给出可操作提示，不得静默回退系统同名工具。
3. **探测不阻塞**：就绪探测走后台线程，复用 `clone_job` / `model_check` 的异步任务模式。

## 六、就绪探测

`fc_toolchain_detect_ex` 目前只用 `--version` 验证（src/toolchain.h:29-31），对内置载荷不够。新增 `fc_kit_probe(kit)`，在 IDE 管理的临时目录内：

- **编译探测**：三段 C 源 → 链接 → 运行 → 校验退出码；C++ 同上验证 libstdc++。
- **make / ninja 探测**：`--version` 加一次最小构建。
- **gdb 探测**：`gdb --batch -ex "break main" -ex run -ex bt` 对探测产物跑通才置 `has_gdb`；**并校验 gdb.exe 导入表不含 libpython**（零 Python 约束的代码级哨兵，防止误打包链了 Python 的 gdb）。
- **sysroot 探测**：标准库头与库目录可定位。

探测结果按 kit id + 校验和缓存，"重新检测"强制重跑。UI 只显示探测通过的结论。

## 七、载荷来源与实测体积

### 7.1 锁定的上游归档

**WinLibs `gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3`（非 LLVM 变体），双架构各一份**：

- `winlibs-x86_64-posix-seh-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`
- `winlibs-i686-posix-dwarf-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`

单归档即含 GCC 14.2.0、Binutils 2.43.1、GDB 15.2、Make 4.4.1、CMake 3.30.4、Ninja 1.12.1。选 msvcrt flavor 的原因：编译产物链系统 `msvcrt.dll`（所有 Windows 自带），**免装 UCRT 运行库、无需 KB2999226**——此前 llvm-mingw `-static` 无法消除 `api-ms-win-crt-*` 导入的实测教训直接排除 ucrt flavor。

### 7.2 裁剪清单（两架构均已端到端验证）

自归档解压后删除（保留项验证通过后才压缩）：

- LLVM/clang 全套（非 LLVM 归档本就没有）、Python 3.9（`libpython3.9.dll`、`lib/python3.9`、site-packages、`gdb` 的 python printer 目录）
- Fortran 前端与运行时（cc1-*.exe 的 fortran 部分、libgfortran*）、Objective-C 前端（cc1obj/cc1objplus，约 68MB）、D 若存在
- `lto-dump.exe`、libquadmath/libssp
- 非教学工具 exe：doxygen、cppcheck、ctags、yasm、nasm、jwasm、dos2unix、pexports、ccache、`libexec/` 的 ccc-analyzer/intercept-\* 插件
- UWP/OneCore apiset 库目录、locale/文档/man 页

**libgomp 保留**（用户裁定 2026-12-27）：OpenMP 运行时，信奥学生用 `#pragma omp parallel for` 并行化暴搜/对拍的必要支撑，约 1–2MB，与"免装运行库、解压即用"的编译能力无死角目标一致。

保留核验项：gcc、g++、gdb、cmake、ninja、mingw32-make、ld、as、ar、objdump、libstdc++（.a + dll）、libwinpthread、libgomp（.a + dll）、readline/iconv/intl/expat/ncurses（gdb 依赖）。发布用 **ZIP 不用 7z**（裸 Win7 无解压工具）。归档 gdb 整件剔除后，本行 gdb 依赖项中 readline/ncurses 实测已无引用者（见 §7.5），iconv/intl 因 gcc 驱动与 binutils 依赖仍须保留。

### 7.3 实测体积（macOS 本机压缩，2026-12-26）

| 项 | x64 版 | i686 版 |
| --- | --- | --- |
| 归档解压 | 863 MB | 859 MB |
| 裁剪后载荷（解压态） | 477 MB | 463 MB |
| 载荷 zip | **136.3 MB** | **135.9 MB** |
| 完整包（+exe+字体） | ≈ 165 MB zip / ≈510 MB 解压 | 同左 |
| 轻量包 | ≈ 28 MB | ≈ 28 MB |

实测口径说明：该次裁剪把 libgomp 一并删了；定案保留 libgomp 后载荷约 +1MB（压缩态），整体预算不变。gdb／CMake 替换后的复测见 7.4。

### 7.4 两处整件替换（替换后需复测体积）

- **gdb**：两份归档的 gdb（含 i686）均链 `libpython3.9.dll`，裸 Win7 起不来（Python 3.9 起不支持 Win7，msys2 issue #4119 同结论）→ **剔除归档 gdb**，换 `--without-python` 构建（来源见第十节）。替换后包体积略降（自编译无 Python gdb 更小，且不再需要任何 python 资源）。
- **CMake**：归档自带 3.31（Modules 目录实测为 `share/cmake-3.31`）**可直接留用**——与载荷同源同构建、版本在 CMake 官方放弃 Win7 之前，零额外工作量。升级候选为 Kitware 官方 zip ≥4.2.2（其 4.2.2 变更日志明确 "Restore support for Windows 7 in official precompiled binaries"），若采用则只取 `bin/cmake.exe` + `share/cmake-*/Modules`。R2 在裸 Win7 实机各跑一次构建后二选一（见遗留待决 2）。

### 7.5 528/515MB 复测细分（2026-12-29，只读分析，见 tasks/0098）

对 12-28 两份裁剪树 `du` 分类 + bin/libexec 全树 `strings` 引用交叉扫描（macOS 无 PE objdump 可用，按导入字符串名全字匹配）：

- 归档 CMake 全套（cmake/ctest/cpack/cmcldeps/premake5 + `share/cmake-3.31`）及其 TLS 依赖链（curl→gnutls→nettle/hogweed/unistring/idn2/psl/tasn1；curl→ssh2→gcrypt、rtmp；archive/uv/rhash/zip）：x64 ≈90.9MB、i686 ≈90.5MB。**唯一消费方就是 CMake 五件套**——Tier B，随 §7.4 CMake 定版二选一整体处置；采用 Kitware 官方版则整链释出（官方版自带静态依赖），留用归档版则全保留。
- sysroot `<triplet>/bin` 与顶层 bin 逐字节重复（链接数 1，非硬链接）：≈19MB/树，Tier A 可删，删后以 Windows 实机编译验证 collect2 工具回退检索。
- trim.sh 遗漏杂项（ndisasm/ytasm/readtags/optscript/genidl/widl/dllwrap/mac2unix/unix2mac/iconv.exe/copypedeps/listpedeps）与孤儿 DLL（hiredis/ncurses/readline/pcre/pcre2/source-highlight/sqlite3/mman/xxhash/yaml/lzma/xml2/gss/jansson/nvptx 插件；libhogweed-8 无任何引用者）：≈11.5MB/树，Tier A。
- gcov 三件套 + gprof + gstack ≈4.5MB/树：教学覆盖剖析若立项则需要，Tier C 暂缓。
- **不可删**（交叉扫描证实的活引用）：libgmp/libmpfr/libisl/libmpc（cc1/cc1plus/lto1 动态导入）、libzstd（binutils）、libiconv（gcc 驱动与 cc1）、libintl（binutils、mingw32-make）、libexpat（cmake/archive，随 Tier B 处置）；运行时库按 §7.1 原则保留。
- Tier A 全执行后 x64 ≈498MB / i686 ≈485MB；Tier A+B 执行后 ≈407MB / ≈394MB，回落至 §7.3 预算之下。深裁 go/no-go 待 Win7 实机验证通过后拍板。

## 八、分平台可行性

| 平台 | 完整版载荷 | 说明 |
| --- | --- | --- |
| Windows x64 / x86 | **可行**，待发 R2 实机证明 | 来源与裁剪已实测（第七节）；"解压即用、离线编译运行、断点命中"须在干净 Win7 SP1 实机验证后才能写进 README |
| macOS | 首发轻量 | Xcode CLT 许可不允许再分发；要完整版须自建 upstream 工具链并处理签名公证，另立决策。**系统 lldb 非 MI 原生，首发不支持 macOS 调试**，如实标注 |
| Linux | 首发轻量；后续完整版只带 cmake + ninja + gdb（系统 gdb 自带 Python 但发行版 Python 兼容本机系统，无 Win7 问题），编译器用系统的 | 内置 gcc 受最旧 glibc 下限约束，不划算 |

## 九、许可合规

| 组件 | 许可 | 义务 |
| --- | --- | --- |
| gdb、binutils | GPLv3 | 独立进程 + 管道通信，不链接进内核；书面要约（§6(b)）+ 上游链接，不随包塞源码 tarball |
| mingw-w64 运行时 | Mingw-w64 disclaimer（近 ISC/Zlib） | 保留声明 |
| libgcc / libstdc++ | GPLv3 + GCC Runtime Library Exception | README 说明 |
| CMake | BSD-3 | 保留声明 |
| Ninja | Apache-2.0 | 保留声明与 NOTICE |

- 载荷**不进 Git**：仓库只放锁定清单（建议 `tools/toolchains.lock.json`：归档名、URL、sha256、版本）+ 拉取脚本（`tools/fetch-bundle.sh`）+ `licenses/` + THIRD-PARTY-NOTICES.md。`third_party/` 目录语义保持"源码依赖随仓构建"（cui/cjson/adam），工具链载荷与之分开记账。
- **IDE 侧 STL 格式化模块（第十一节）属独立实现**：可阅读 gdb 的 GPL pretty printer 理解布局，但代码须依 libstdc++ 头文件的成员定义独立编写，不得转写 Python 源码——布局事实不受版权保护，代码逻辑照搬会把 GPLv3 带进方寸C 主体。任务记录中按 AGENTS.md 第四节标注"仅作研究，独立实现"。

## 十、调试层：零 Python GDB/MI

### 10.1 为什么零 Python

- gdb 链 `libpython3.9.dll` → 裸 Win7 上 gdb 直接起不来；换链 Python 3.8 自编是可行解，但引入"构建 MinGW 版 Python 3.8"这条又重又脆的依赖链。
- Python 在 gdb 里只做三件事：pretty printer、gdb Python 脚本 API、少数内置功能。方寸C 经 MI 协议驱动 gdb，用不到脚本 API；pretty printer 的**显示效果**改由 IDE 侧实现（第十一节）。
- 零 Python 的 gdb：无 libpython 依赖 → Win7 兼容问题**整类消失**；包更小；格式化逻辑收归 IDE 自有代码，可控可测。

### 10.2 无 Python gdb 的两个来源

| 来源 | 成本 | 说明 |
| --- | --- | --- |
| A. 自编 gdb 15.2 `--without-python` | 一次性构建（MSYS2 或 kit 自身引导），configure/make 数小时 | **首选**：版本与 kit 对齐（15.2）、可复现、纳入 lock 清单 |
| B. niXman 归档内的 `gdborig.exe` | 零构建 | **已证伪（R2 spike 2026-12-28）**：双架构 14.2.0 归档中 `gdborig.exe` 静态导入 `libpython3.12.dll`（无延迟加载），是带 Python 的本体；84KB 的 `gdb.exe` 只是设 PYTHONHOME 拉起它的外壳。不满足零 Python，详见 tasks/0082 |

R2 spike 已验 B：不可用，**A（自编 `--without-python`）为唯一路径**。

### 10.3 MI 协议与分层

`gdb --interpreter=mi2` 子进程 + 管道：方寸C 写命令（`-break-insert`、`-exec-run`、`-var-create`…），读结构化文本（`^done`/`*stopped`/`=`/`~` 前缀记录）。选 MI 不选 DAP：DAP 适配器普遍 Node/JS 实现且要求 Win10+，与 Win7 优先冲突；将来需要对接外部生态可在 MI 驱动上再包 DAP façade。

模块分层（全部新代码不进 main.c，与决策 0004 接口）：

```
传输层   fc_proc_spawn_pipes（src/process.c 新原语：双向管道、非阻塞读、可取消；
         现有 fc_process_run/fc_process_run_live 都是"跑完取输出"，不够 MI 用）
解析层   src/mi_parse.c —— 纯函数，MI 文本 → 记录结构，可 headless 单测
会话层   src/debugger.c —— fc_debug_state 状态机：断点模型、帧、varobj、attach、终止语义
渲染层   src/stl_render.c —— 第十一节 STL 格式化（消费会话层）
UI 层    变量视图 / 调用栈 / 断点标记，只消费 fc_debug_state 与渲染结果，不碰 MI 文本
```

常驻内存预算：MI 流式解析、varobj 树按需展开（折叠节点只保留引用），符合启动 <50MB 约束的记账要求。

### 10.4 构建参数联动

调试要求 `-g`（Windows 上建议 `-O0`）。v13 构建配置无 Debug/Release 区分 → 新增最小构建配置概念（仅研究 CodeLite 思路，不复制代码）；断点打到无调试信息产物时**明确提示**，不得静默失效。

## 十一、IDE 侧 STL 格式化（替代 pretty printer）

在会话层与 UI 之间做"类型 → 规则 → MI 取值"三步渲染，普通类型直接透传：

1. **类型识别**：对 MI 返回的声明类型串做规范化（去 `const`、模板参数按深度计数切分），规则表匹配家族并提取元素类型：`std::vector<T,...>`→VECTOR、`std::basic_string<...>`→STRING、`std::map/set/pair/unique_ptr/shared_ptr` 同理。百行级确定性 C 代码。
2. **布局规则表**：按 libstdc++ 头文件独立登记的私有成员布局——vector 取 `_M_impl._M_start/_M_finish`；string 分 SSO/堆两路；map/set 走 `_M_t._M_impl._M_header` 红黑树中序；规则随 kit 的 libstdc++ 版本（GCC 14.2）对齐，成员名十余年未变。
3. **MI 取值**：连续区间用 gdb 数组强制语法一步取回（`-var-create` 表达式 `"*(T*)0xADDR @ n"`），子节点展开复用现有 varobj 机制；树结构逐节点读 `_M_value_field`，设展开上限防失控。
4. **兜底**：类型不认识、成员查找失败、求值报错 → 回落原始成员视图（即无 printer 的现状显示），**识别失败不等于报错**。

分期：**P-a** vector / string / pair / 智能指针（信奥与教学场景 90% 的变量）→ **P-b** map / set / unordered / deque（红黑树与分段遍历）→ **P-c** 嵌套容器（规则表递归，随 P-a/P-b 自然获得）。

macOS/Linux 的发行版 gdb 若链系统 Python，在各自系统上可正常运行——IDE 侧格式化仍统一生效（不依赖 gdb 是否带 printer），行为一致。

## 十二、对决策 0004 重构方案的影响

0004 的 P1–P3 全部成立，外加：

- **P0（与 P1 并行）**：`src/toolkit.c`（kit 模型）、`src/edition.c`（manifest 探测）、`src/mi_parse.c` + `src/debugger.c`（无 UI 纯模块，headless 可测，扩展 `tests/toolchain_test.c`）。
- **P1 子结构表增加 `kit`**：选中 kit、重扫状态、探测结果；`dlg` 组为 P2 铺垫。
- **P2 对话框栈增项**：载荷校验失败提示、kit 详情、无调试信息确认。
- **P3 后选项页重做**：工具链页从散路径输入框改为 **kit 卡片列表**（root、成员可用性、来源徽标、探测状态），高级抽屉才暴露逐工具覆盖。轻量版只有自定义/系统卡片，完整版多一排内置卡片，其余界面完全相同——内核通用在交互层的唯一可见体现。
- **退化门禁**：删 `edition.json` + `compilers/` 后行为必须与轻量版逐路径一致，每次改动跑。

## 十三、发布矩阵

实际产物名在矩阵名后追加版本后缀（`<VERSION>` 来自仓库根 `VERSION` 文件，功能规划全部完成前一律 `-alpha`），输出固定仓库内 `dist/`：

| 包 | 体积（zip） | 内容 |
| --- | --- | --- |
| `fangcun-win-x64-light-<VERSION>.zip` | ≈ 28 MB | exe + Sarasa 字体 |
| `fangcun-win-x64-full-<VERSION>.zip` | ≈ 165 MB | + x64 msvcrt kit（gcc/g++/binutils/gdb 无Python/make/ninja/cmake 官方） |
| `fangcun-win-x86-light-<VERSION>.zip` | ≈ 28 MB | 32 位构建 |
| `fangcun-win-x86-full-<VERSION>.zip` | ≈ 165 MB | + i686 msvcrt kit（dwarf） |

macOS / Linux 首发仅轻量包。`dist/` 内产物即 GitHub/Gitee/GitCode 三远端发行版上传的同一组文件。

## 十四、实施顺序

| 阶段 | 内容 | 量级 | 风险 |
| --- | --- | --- | --- |
| **R2** | **Windows 完整版 spike**：按第七节组装两份载荷（含 gdb 来源 A/B 判定、CMake 4.2.2 Win7 实机确认），干净 Win7 SP1 x86/x64 + Win10/11 实机验证"解压即用、离线编译运行 C 与 C++、断点命中" | 1–2 周 | 最高且先行：成败决定 README 能否写"支持 Windows 7" |
| R0 | kit 模型 + 解析层，替换 `fc_toolchains` 消费点；v14→v15 无损迁移 | 1 周 | 低 |
| R1 | 载荷目录 + `edition.json` 探测校验 + 就绪探测 + 选项页 kit 卡片 | 1 周 | 中 |
| R3 | ninja：探测 + `CMAKE_MAKE_PROGRAM` 注入 + 生成器候选 | 0.5 周 | 低 |
| R4 | `fc_proc_spawn_pipes` → `mi_parse`/`debugger` → 断点/调用栈/变量 UI → `stl_render` P-a | 3–5 周 | 高（唯一 ★★★ 缺口） |
| R5 | 双包发布脚本 + lock 清单 + 许可附录 + 体积回归 | 1 周 | 中 |

顺序 **R2 → R0 → R1 → R3 → R4**；R0 可与决策 0004 的 P1 并行。

## 十五、验证门禁

- **门禁①（R2 spike）**：干净 Win7 SP1（x86/x64）虚拟机 + Win10/11：完整包解压 → 无网络 → 单文件 C 与 C++ 编译运行；`-fopenmp` 最小示例编译运行（验证 libgomp 链路完整）；项目模式构建；断点/单步/变量/调用栈；gdb 导入表零 libpython。逐项记系统版本、工具链、结果，未测环境标"未测试"不外推。
- **门禁②（形态等价）**：轻量版全平台行为与现基线逐路径对照；退化测试（删载荷）每次跑。
- **门禁③（调试格）**：按 AGENTS.md 验证启动调试、命中断点、调用栈、变量；STL 格式化对 P-a 四类各写最小断言用例（headless 驱动 gdb 会话，固定被测程序输出）；Win7 上表达式求值受限项写明边界，不得以"能断点"概括"可调试"。
- **门禁④（体积）**：发布记录前后 zip 体积差（沿用决策 0002 记账习惯）。

## 遗留待决

1. **无 Python gdb 来源定案**：已定案（2026-12-28）——niXman `gdborig.exe` 实测链接 libpython3.12.dll，来源 B 证伪，自编 `--without-python`（来源 A）为唯一路径；R2 载荷暂不含 gdb，保留 gdbserver 与其运行库依赖。
2. **CMake 定版**：归档自带 3.30.4 为零工作量首选候选（与载荷同源、早于官方放弃 Win7 的版本线）；Kitware 官方 ≥4.2.2 zip 为升级候选。两者均在裸 Win7 SP1 实机跑通一次构建后二选一。
3. **GPL 书面要约文本**：措辞与放置位置（THIRD-PARTY-NOTICES.md + README 指针）待 R5 前定稿。
4. Win7 实机/虚拟机环境准备（R2 前置）。

## 参考与追溯

- 现状证据：src/toolchain.h:11-27、src/toolchain.c（内置 `compilers` 槽位）、src/main.c（解析优先级雏形）、src/project.c:412-424（生成器硬编码）、src/process.h:14-31（无双向管道原语）、Makefile:165-176、packaging/win/README.txt。
- 实测记录：WinLibs r3 双归档裁剪与压缩数字见任务记录（2026-12-26）；CMake 4.2.2 变更日志 Win7 恢复条目；msys2 issue #4119（Python 3.9 不支持 Win7）；两归档 gdb 链接 `libpython3.9.dll` 经 `strings`/依赖检查双架构确认。
- 已知教训：llvm-mingw `-static` 不能消除 UCRT 依赖（排除 ucrt flavor 的直接依据）。
- 相关决策：0001（C＋CUI 与 Win7 目标）、0002（Adam 迁移，本方案不动 agent 层）、0004（main.c 分层，P0 与其并行）。
- 编号说明：`docs/decisions/` 现有两个 0002，本文件按空位取 0005，旧号重排由用户定。
