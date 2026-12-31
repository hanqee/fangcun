# 任务：0121 发行包统一套一层 fangcun 目录

状态：已完成（2026-12-31；Windows 实机运行验证仍留 VM 批次，与既有挂账同批）

## 目标、范围与验收条件

- 目标：用户要求所有发行 zip 内先有一层 `fangcun/` 目录，`fangcun.exe` 与 `assets/`、`config/`、`compilers/` 等都位于该目录下，避免解压时把文件散落到当前目录。
- 范围：仅改 Makefile `package-win` 的压包行（完整版 `tools/package_win_full.sh` 已是 `fangcun/` 结构，不动）；重打四包（含 exe 重构建）。
- 验收条件：
  - 四个 zip（x64/x86 × light/full）顶层均只有 `fangcun/` 目录，`fangcun.exe` 等都在其中；
  - 轻量包内容物与旧包一致（仅多了目录层）：7 文件→8 条目（含目录自身）；
  - 完整版 payload.sha256 行数不变（清单位移与 zip 结构无关）；
  - 打包过程与产物信息记入本记录与 0119 记录。

## 实施记录

- 2026-12-31：核查现状——完整版 zip 已含 `fangcun/` 层（`build/pkg` 结构即已正确），轻量包为平铺（`cd $(PKG_DIR) && zip … fangcun.exe README.txt assets config`）；仅 Makefile 轻量包需改。
- 2026-12-31：Makefile `package-win` 压包行改为 `cd build/pkg && zip -r -q -X ../../$(DIST_ZIP) fangcun`，轻量包同样产出带 `fangcun/` 顶层的结构。
- 2026-12-31：补 `rm -f $(DIST_ZIP)`——zip 对已有包是"更新"语义，若不删旧包，旧平铺条目（`fangcun.exe` 等）会与新 `fangcun/` 层级混在同一 zip 内（完整版脚本本就有 `rm -f "$OUT"`）。
- 2026-12-31：包内 README 文案对齐（packaging/win/README.txt 与 README-full.txt）：解压后得到 fangcun 目录、双击其中 fangcun.exe；apiKey 存储表述由"明文"改为"经 Windows DPAPI 加密"（0118 现状）；完整版补 payload.sha256 目录说明行、调试能力边界改为"界面已就绪、载荷待 gdb"。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `Makefile` | package-win 压包路径改 fangcun 层级＋删旧包 | 已验证 |
| `packaging/win/README.txt` / `README-full.txt` | 包内文案对齐（目录层、DPAPI、payload、调试边界） | 已验证（包内抽查） |
| `dist/fangcun-win-x64-light-v0.1.1-alpha.zip`（14 MB） | 轻量包 x64 重打 | 已验证结构 |
| `dist/fangcun-win-x86-light-v0.1.1-alpha.zip`（14 MB） | 轻量包 x86 重打 | 已验证结构 |
| `dist/fangcun-win-x64-full-v0.1.1-alpha.zip`（156 MB） | 完整版 x64 重打 | 已验证结构 |
| `dist/fangcun-win-x86-full-v0.1.1-alpha.zip`（156 MB） | 完整版 x86 重打 | 已验证结构 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 轻量包顶层结构 | unzip -l 全列（x64/x86） | 通过 | 顶层仅 `fangcun/` 目录自身；8 条目＝旧 7 文件＋目录层；无平铺残留 |
| 完整版顶层结构 | unzip -l 首段路径前缀聚合 | 通过 | 顶层唯一前缀 `fangcun`；顶层直挂文件数 0 |
| payload 行数不变 | 打包脚本行内 echo | 通过 | x64 8577 行 / x86 8112 行，与 0112 口径一致 |
| 包内文案与构建信息 | 解压抽查 README.txt／edition.json | 通过 | 「得到一个 fangcun 目录」、DPAPI 表述、调试边界新文案均在位；kernel_min/提交均为 `v0.1.1-alpha-4-g50c9f98`（干净树、无 -dirty）；构建日期 2026-12-31 21:24–21:25 |
| exe 未回归 | 轻量包内 fangcun.exe 字节数 | 通过 | x64 3,503,104 / x86 3,525,632，与 20:12 包一致（源码未变，仅重打包） |

四包 SHA-256（2026-12-31 21:24–21:25）：

- x64-full `2dacbd48256ec926688e4e2e3c4d2b44427bfe031b5ff20d7aa9d566be557c2a`
- x64-light `04a9a93e1cde1ab597bfdefc2da189b910c2651157430fbb4811ebb3ba5d73bd`
- x86-full `e647200ac60e530e93fe69b09253324ed964c8ed9846fb4c57cdac52538d1298`
- x86-light `503f0722af84cbde7336d0db414b839a7f090d8d182ce374c8f3bc03ae24d81a`

## 遗留问题与下一步

- 无。

## 提交记录

| 笔 | 哈希 | 内容 |
| --- | --- | --- |
| 1 | 50c9f98 | chore(package)：轻量包 zip 统一 fangcun 顶层目录并顺正包内 README（0121） |
| 2 | 891bb16 | docs(tasks)：0121 打包层级任务收口 |

三远端推送（2026-12-31）：origin / gitee / gitcode 均 `git push <remote> main` 自 `c00bd47` 快进至 `fd5adc5`（gitcode 钩子检查 PASSED）；`git ls-remote` 三端 main 指针核对一致 `fd5adc5`。同批还捎带 0122 发行说明（fd5adc5 本笔）。

## 外部参考（如适用）

- 无。
