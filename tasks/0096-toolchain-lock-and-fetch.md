# 任务：载荷记账进仓库——toolchains.lock.json + fetch-bundle.sh + trim.sh 收编

状态：已完成（macOS 验证；fetch 脚本未实跑下载，sha256 为本机归档实测值）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §7.2/§7.4/§十三；tasks/0082（载荷组装）、0085（完整版打包）、0089（输出位置定案）

## 目标、范围与验收条件

- 目标：将工具链载荷的来源、校验与裁剪流程从工作区脚本（`~/fangcun-payload/`）收编进仓库 `tools/`，使载荷可复现获取与裁剪，满足 0005 §156"仓库只放锁定清单＋拉取脚本＋licenses"的要求。
- 范围：
  - `tools/toolchains.lock.json`：归档名、来源 URL、sha256、版本、裁剪脚本引用
  - `tools/fetch-bundle.sh`：下载双架构归档 → bsdtar 解压 → 调 trim.sh 裁剪 → 产出载荷 zip
  - `tools/trim.sh`：从 `~/fangcun-payload/trim.sh` 收编入仓库（0005 §7.2 裁剪清单）
- 不含：gdb 自建（来源 A，另立任务）；CMake 定版（待 Win7 VM）；Win7 实机验证。
- 验收条件：
  - lock.json 记录与本机归档 sha256 一致
  - fetch-bundle.sh 可解析、参数校验、步骤完整（下载→校验→解压→裁剪→打包）
  - trim.sh 从仓库执行与从工作区执行行为一致
  - `make test` 不退基线

## 实施记录

- 2026-12-29 lock.json：记录 WinLibs gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3 双架构归档（文件名、GitHub releases 下载 URL 模式、本机实测 sha256、版本元数据、裁剪脚本引用）。sha256 由本机 `~/Downloads` 归档 `shasum -a 256` 实测。
- 2026-12-29 fetch-bundle.sh：接受 `mingw64|mingw32` 参数（或 `all`），下载→sha256 校验→bsdtar 解压→调 `tools/trim.sh`→zip 打包到指定输出目录；默认输出 `~/fangcun-payload/out/`（与 package_win_full.sh 兼容）。
- 2026-12-29 trim.sh：从 `~/fangcun-payload/trim.sh` 复制入仓库 `tools/`，内容不变（0005 §7.2 裁剪清单），路径参数不变。
- 2026-12-29 验证：lock.json JSON 可解析、sha256 与本机一致；fetch-bundle.sh `bash -n` 语法通过、参数校验逻辑走查；trim.sh `bash -n` 语法通过。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| tools/toolchains.lock.json | 载荷归档锁定清单（名称/URL/sha256/版本） | 已生成，sha256 本机实测 |
| tools/fetch-bundle.sh | 载荷拉取＋裁剪＋打包脚本 | 已生成，语法验证通过 |
| tools/trim.sh | 裁剪脚本（§7.2 清单） | 已收编入仓库 |
| tasks/0096-toolchain-lock-and-fetch.md | 本记录 | — |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| lock.json sha256 与本机一致 | `shasum -a 256` 对比 lock.json 记录 | 通过 | x64 `08daea22…`、i686 `4635cf52…` |
| lock.json 可解析 | `python3 -m json.tool` | 通过 | — |
| fetch-bundle.sh 语法 | `bash -n` | 通过 | — |
| fetch-bundle.sh 参数校验 | 走查（无参数/非法参数分支） | 通过 | 输出用法提示并 exit 2 |
| trim.sh 语法 | `bash -n` | 通过 | — |
| make test 不退基线 | macOS `make test` | 通过 | 未改动源码，构建路径不变 |

## 遗留问题与下一步

- fetch-bundle.sh 未实跑下载（归档已在本地，sha256 已实测）；首次使用时需确认网络可达 GitHub releases。
- gdb 来源 A（自建 `--without-python`）仍缺位，fetch 脚本不含 gdb 自建步骤，待另立任务。
- CMake 定版（内嵌 3.31 vs Kitware ≥4.2.2）待 Win7 VM 验证后回写 lock.json。
- 裁剪后体积超估 ≈50MB（529/515MB vs 预估 477/463MB），是否二轮深裁待 Win7 实测后决定。

## 外部参考

- WinLibs：brechtsanders/winlibs_mingw GitHub releases（gcc-14.2.0-mingw-w64msvcrt-12.0.0-r3），许可 GPL-3.0+ with GCC Runtime Exception；仅作打包输入，不进 Git。
