# 任务：0121 发行包统一套一层 fangcun 目录

状态：进行中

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
| `Makefile` | package-win 压包路径改层级 | 已改，待打包验证 |
| `dist/*.zip` | 四包重打（含新提交） | 待产出 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 轻量包顶层结构 | unzip -l 抽查 | 待执行 |  |
| 完整版顶层结构 | unzip -l 抽查 | 待执行 |  |
| payload 行数不变 | wc -l | 待执行 |  |

## 遗留问题与下一步

- 无。

## 外部参考（如适用）

- 无。
