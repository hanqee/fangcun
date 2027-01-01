# 方寸C 第三方组件许可附录（THIRD-PARTY-NOTICES）

本文件列出随方寸C发行（源代码仓库与各发布包）交付或链接的全部第三方组件、
适用许可及获取方式。方寸C 本体以 **AGPL-3.0-only** 授权（见仓库根目录
`LICENSE`）；下列各组件的许可仅适用于其自身，不与方寸C 许可混同。

版本与提交以 `tools/toolchains.lock.json`、`third_party/` 内许可文件与
`tasks/` 记账为准；发现与本表不符时以上述文件实际内容为准并回报修订。

---

## 一、源码依赖（随仓库构建）

### 1. CUI 界面库

- 项目：CUI（<https://github.com/yappologistic/CUI>）
- 版本：`v1.5.0`，提交 `f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3`
- 许可：MIT（全文见 `third_party/cui/LICENSE`）
- 位置：`third_party/cui/`（vendor 源码，随仓构建）
- 引入与本地补丁记账：见仓库提交 `bb6aa4b` 及相关任务记录

CUI 自身内嵌以下第三方资源，许可随 CUI 生效（详见
`third_party/cui/THIRD_PARTY.md` 与各许可文件）：

| 组件 | 许可 | 许可文件 |
| --- | --- | --- |
| Inter 字体（Rasmus Andersson，子集） | SIL OFL 1.1 | `third_party/cui/LICENSE-Inter.txt` |
| Geist / Geist Mono 字体（Vercel，子集） | SIL OFL 1.1 | `third_party/cui/LICENSE-Geist.txt` |
| Lucide 图标（子集 `Lucide-CUI.ttf` 与 `cui_icons.h`） | ISC | `third_party/cui/LICENSE-Lucide.txt` |
| Unicode 17.0.0 数据（双向/连写/emoji 生成表） | Unicode License V3 | `third_party/cui/LICENSE-Unicode.txt` |
| stb 系列单头文件库（Sean Barrett） | Public domain / MIT（双许可，按上游声明） | 随上游文件头 |

### 2. cJSON

- 项目：cJSON（<https://github.com/DaveGamble/cJSON>）
- 许可：MIT（全文见 `third_party/cjson/LICENSE`）
- 位置：`third_party/cjson/`

### 3. Adam（AI 代理库，含子模块）

- 项目：sqliteai/adam（<https://github.com/sqliteai/adam>）
- 版本：`0.7.0`，提交 `d1b1d19`；许可 MIT（全文见 `third_party/adam/LICENSE`）
- 子模块：
  - `modules/sqlite-vector`，提交 `44c23291454766963d912c40090f0528900a0596`，
    许可见 `third_party/adam/modules/sqlite-vector/LICENSE.md`
  - `modules/sqlite-memory`，提交 `359e768b8635fec4a3bacfdb4a3685a0ae59f514`，
    许可见 `third_party/adam/modules/sqlite-memory/LICENSE.md`（其内嵌
    jsmn、md4c 等组件许可以该 LICENSE.md 为准）
  - `modules/sqlite/sqlite3.{c,h}`：SQLite 官方 amalgamation，公有领域声明
    随文件头
- 位置：`third_party/adam/`；引入范围、编译开关与本地补丁记账见
  `third_party/adam/UPSTREAM.md`

### 4. libvterm（终端仿真核心）

- 项目：libvterm（<https://www.leonerd.org.uk/code/libvterm/>，镜像
  <https://github.com/neovim/libvterm>）
- 版本：tag `v0.3.3`，sha256
  `0babe3ab42c354925dadede90d352f054aa9c4ae6842ea803a20c9741e172e56`
- 许可：MIT（全文见 `third_party/libvterm/LICENSE`；上游版权
  Copyright (c) 2008 Paul Evans）
- 位置：`third_party/libvterm/`（vendor 源码，随仓构建；仅取核心仿真源文件，
  拷贝范围与预生成表记账见 `third_party/libvterm/UPSTREAM.md`）
- 用途：内嵌终端的 VT100/xterm 仿真（字节流 → 屏幕网格），见
  `docs/decisions/0008-integrated-terminal.md`

---

## 二、界面字体

### Sarasa Fixed SC

- 项目：Sarasa-Gothic（<https://github.com/be5invis/Sarasa-Gothic>）
- 版本：`1.0.44`；许可：SIL Open Font License 1.1
  （全文副本 `assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt`）
- 位置：仓库根 `SarasaFixedSC-TTF-1.0.44/`（发行时仅随附 Regular 字重）
- 来源核对边界：上游发行清单仅列压缩包整体 SHA-256，TTF 字节级比对尚未
  完成，详见 `assets/fonts/README.md`；此项标记为**待核**，不影响 OFL
  随附义务的履行。

---

## 三、完整版工具链载荷（Windows 发行包 `compilers/`）

完整版发行包内附编译工具链载荷，基底为 WinLibs MinGW-w64 官方归档（裁剪
记录见 `tools/trim.sh` 与 `tasks/0082-r2-win7-spike.md`）：

- 发行项目：WinLibs（builds of MinGW-w64 工具链，维护者 brechtsanders，
  <https://github.com/brechtsanders/winlibs_mingw>，发行页
  <https://winlibs.com/>）
- 锁定归档（来源、URL 与本机实测 sha256 见 `tools/toolchains.lock.json`）：
  - `winlibs-x86_64-posix-seh-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`
  - `winlibs-i686-posix-dwarf-gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3.7z`

载荷内各工具适用的主要许可：

| 组件 | 版本 | 许可 |
| --- | --- | --- |
| GCC（cc1/cc1plus/lto 等编译器本体） | 14.2.0 | GPL-3.0-or-later，运行时库（libgcc 等）附 GCC Runtime Library Exception |
| Binutils（ld/as 等） | 2.43.1 | GPL-3.0-or-later |
| MinGW-w64 运行时与头文件（msvcrt） | 12.0.0 | 以归档内 LICENSE/头文件声明为准（公共领域、BSD、ISC、Apache-2.0 等混合），**细节待逐文件核对** |
| CMake | 3.31 | BSD-3-Clause |
| Ninja | 1.12.1 | Apache-2.0 |
| GNU make（mingw32-make） | 4.4.1 | GPL-3.0-or-later |
| 静态链入 GCC/Binutils 的库（GMP、MPFR、MPC、ISL、zlib、zstd、expat、libintl 等） | 随 WinLibs 构建 | 各库原始许可（LGPL/GPL/MIT 等），清单见下一节 |

载荷仅按 0005 §7.2 裁剪（删除文档、locale、未用工具与重复 sysroot 内容），
未修改任何归档内二进制与许可声明。归档自带的链 libpython 的 gdb 已剔除；
随包 gdb 为**自编译 GNU gdb 15.2**（GPL-3.0-or-later，`--without-python`，
源码 tarball 与构建脚本 `tools/build_gdb.sh` 见第四节约定）。构建时对
`gdbsupport/enum-flags.h` 做了唯一一处适配补丁（clang 枚举折叠兼容，脚本内
以 sed 施加、可复现），属修改版 GPL 源码，同样按第四节书面要约提供。

---

## 四、GPL/AGPL 源码获取与书面要约

1. **方寸C 本体（AGPL-3.0）**：完整对应源码（含构建脚本与本附录）持续公开
   于以下三个远端仓库，发布 tag 与 `VERSION` 一致：
   - GitHub：`git@github.com:hanqee/fangcun.git`（<https://github.com/hanqee/fangcun>）
   - Gitee：`git@gitee.com:azureroots/fangcun.git`（<https://gitee.com/azureroots/fangcun>）
   - GitCode：`git@gitcode.com:azureroots/fangcun.git`（<https://gitcode.com/azureroots/fangcun>）

2. **GPL 组件（GCC、Binutils、GNU make）与 LGPL 库（GMP、MPFR、MPC 等）**：
   本载荷以上游 WinLibs 官方发布形态提供、未修改二进制；其完整对应源码可
   自上游公开渠道获取：
   - WinLibs 构建源码与补丁：<https://github.com/brechtsanders/winlibs_mingw>
   - GCC：<https://gcc.gnu.org/>　Binutils：<https://www.gnu.org/software/binutils/>
   - GNU make：<https://www.gnu.org/software/make/>
   - GMP <https://gmplib.org/>、MPFR <https://www.mpfr.org/>、MPC
     <https://gitlab.inria.fr/mpc>、ISL <https://libisl.sourceforge.io/>、
     zlib <https://zlib.net/>、zstd <https://github.com/facebook/zstd>、
     expat <https://libexpat.github.io/>、gettext/libintl
     <https://www.gnu.org/software/gettext/>

3. **书面要约**：对任何持有本发行包的接收者，自本发行包最后一片交付之日起
   三年内，可通过上述仓库地址或书面联系版权持有人（见各仓库署名信息），
   以不超过实际分发成本的费用，获得本包所附 GPL/LGPL 组件的完整机器可读
   对应源码（含与载荷版本一致的 WinLibs 发布归档校验信息）。本要约同时满
   足 GPL-3.0 §6(b) 与 LGPLv3 §4(d) 随对象代码附书面要约的要求。

---

## 五、待核对项（不阻塞本附录随包分发，发布前须收口）

- MinGW-w64 12.0.0 归档内各 LICENSE 全文与逐组件归属核对（第三节标注处）。
- Sarasa Fixed SC TTF 与上游 v1.0.44 发行包的字节级比对（第二节标注处）。
- CMake 载荷版本定版（内嵌 3.31 vs Kitware ≥4.2.2）依 Win7 VM 验证结论回写
  `tools/toolchains.lock.json` 后同步本文件。
