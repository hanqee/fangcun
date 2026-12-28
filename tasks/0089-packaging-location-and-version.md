# 任务：固化打包位置与版本约定并产出 v0.1.1-alpha 首包

状态：已完成（本地产物与约定；三远端 Release 上传、Win7 实机验证除外）

## 目标、范围与验收条件

- 目标：确定并固定每次打包的输出位置与命名，使打包产物与三个远仓（GitHub/Gitee/GitCode）发行版一一对应；从本次起所有发行包统一为 alpha 版本，版本号 v0.1.1 起。
- 范围：
  - 仓库根新增 `VERSION` 文件作为版本唯一真源（当前 `v0.1.1-alpha`，功能规划全部完成前一律 alpha）
  - 打包输出统一固定到仓库内 `dist/`（gitignored）：轻量包 `make package-win`（含 WINARCH=i686 的 x86 轻量包）、完整版 `tools/package_win_full.sh` 双包；命名对齐 docs/decisions/0005 §十三发布矩阵并追加版本后缀
  - 包内 README 构建信息段与 edition.json 记录版本
  - 产出 v0.1.1-alpha 首包四份：轻量 x64/x86 + 完整版 x64/x86
- 不含：三远端 Release 页面上传（本地产物就位后另行执行）；Win7 实机验证（沿用 0082 清单）。
- 验收条件：
  - 重复执行打包脚本输出路径与文件名完全一致，不因目录漂移而变化
  - 四份 zip 命名形如 `fangcun-win-x64-full-v0.1.1-alpha.zip`，与 §十三矩阵名一一对应
  - 包内 README 构建信息含"版本：v0.1.1-alpha"，完整版 edition.json 的 version 字段一致
  - `make -n package-win` 双架构解析正常；`make package-win` 与 `tools/package_win_full.sh` 实跑产出四包

## 实施记录

- 2026-12-28 现状盘点：轻量包 0046 已固定 `dist/fangcun-win.zip`（仅 x64、无版本号、位宽行写死 x86-64）；完整版双包输出在仓库外 `~/fangcun-payload/out/`，两处位置不一致；全仓库无版本号概念，三远端无 Release 对应关系。
- 2026-12-28 约定定案：输出统一 `dist/`；命名 `fangcun-win-<arch>-<light|full>-<VERSION>.zip`；版本真源为仓库根 `VERSION`（Makefile 与打包脚本共用读取）；功能规划全部完成前版本一律 `-alpha` 后缀。
- 2026-12-28 Makefile：`package-win` 支持 `WINARCH=i686`，输出名与位宽行动态化，构建信息段加"版本"行；`FC_VERSION` 从 VERSION 文件读取。
- 2026-12-28 tools/package_win_full.sh：OUT_DIR 默认改仓库 `dist/`，输出名追加版本，README 与 edition.json 记录版本。
- 2026-12-28 约定落档：AGENTS.md 新增打包固定条款、决策 0005 §十三补版本后缀说明、仓库 README 新增"发行包"节、tasks/0085 补迁移说明。
- 2026-12-28 首包实跑：轻量双包（make package-win 与 make package-win WINARCH=i686）各 14MB；完整版双包（tools/package_win_full.sh）各 163MB；包内 README 构建信息含"版本：v0.1.1-alpha"，完整版 edition.json version 字段一致（x64 kit abi=64、x86 kit abi=32）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| VERSION | 版本唯一真源（v0.1.1-alpha） | 已生成 |
| Makefile | package-win 双架构＋版本号 | 已改，待实跑验证 |
| tools/package_win_full.sh | 完整版输出固定 dist/＋版本 | 已改，待实跑验证 |
| dist/fangcun-win-x64-light-v0.1.1-alpha.zip | 轻量 x64 包（14MB） | 已产出、抽查通过 |
| dist/fangcun-win-x86-light-v0.1.1-alpha.zip | 轻量 x86 包（14MB） | 已产出、抽查通过 |
| dist/fangcun-win-x64-full-v0.1.1-alpha.zip | 完整版 x64 包（163MB，8741 文件） | 已产出、抽查通过 |
| dist/fangcun-win-x86-full-v0.1.1-alpha.zip | 完整版 x86 包（163MB） | 已产出、抽查通过 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 输出位置与命名固定 | 双架构 make package-win 实跑 | 通过 | dist/fangcun-win-{x64,x86}-light-v0.1.1-alpha.zip，重复执行同名覆盖 |
| 完整版双包固定输出 | tools/package_win_full.sh 实跑（exit 0） | 通过 | dist/fangcun-win-{x64,x86}-full-v0.1.1-alpha.zip |
| 包内版本一致 | unzip 抽查 README 构建信息与 edition.json | 通过 | 四包均记 v0.1.1-alpha；x86 轻量包位宽行"x86（32 位）" |
| Win7 实机 | 用户虚拟机 | 未测试 | 沿用 0082 清单 |

## 遗留问题与下一步

- 三远端 Release 上传：本地四包就位后，按用户指示逐远端上传并记录（见 AGENTS.md 第六节）。
- 功能规划全部完成（调试层 R4、Win7 实机门禁等）前，VERSION 保持 alpha；届时改为正式版号需用户确认。
- 轻量包 README 模板中写死的"本包为 x86-64 构建"已改为打包时按架构生成。

## 外部参考（如适用）

- 无外部内容引入；命名矩阵沿用本仓库 docs/decisions/0005 §十三。
