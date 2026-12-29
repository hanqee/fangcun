# 任务：0100 THIRD-PARTY-NOTICES 许可附录定稿（清单第 21 项 / 0005 遗留待决 3）

状态：完成（三处待核项见产物文件第五节与遗留问题）

依据：docs/decisions/0005-toolchain-bundles-and-editions.md §十二（载荷不进 Git、licenses/ + THIRD-PARTY-NOTICES.md）与遗留待决 3；AGENTS.md §四（外部内容可追溯）；tools/package_win_full.sh 已预留 `assets/licenses/THIRD-PARTY-NOTICES.md` 拷贝点；packaging/win/README-full.txt 已指向该文件。

## 目标、范围与验收条件

- 目标：定稿 `assets/licenses/THIRD-PARTY-NOTICES.md`，覆盖随发行交付的全部第三方组件：源码依赖（cui/cjson/adam 及其内嵌资源）、字体（Sarasa Fixed SC）、完整版工具链载荷（WinLibs 派生）；含 GPL/AGPL 源码获取与书面要约措辞。
- 范围：新建该文件；如打包脚本提示逻辑需微调则一并核对；**不改**载荷内容与版本。
- 验收条件：
  - 每个组件有：名称、版本/提交、许可、来源 URL、在本仓库/发行包中的位置。
  - 不确定项（mingw-w64 内嵌许可细节、字体字节级来源）如实标注"待核"，不宣称已核实。
  - 三远仓地址出现在书面要约条款中；措辞与 AGPL/GPL 义务一致。
  - `package_win_full.sh` 能找到并拷贝该文件（不再打警告）。

## 事实核对来源

- 方寸C 自身：仓库根 LICENSE = AGPL-3.0。
- CUI：v1.5.0 → `f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3`（tasks/0004 经 `git ls-remote` 核对），MIT；内嵌 Inter/Geist（OFL-1.1）、Lucide（ISC）、Unicode 17.0.0 数据（Unicode License V3）、stb（公共领域/MIT），见 third_party/cui/THIRD_PARTY.md 与 LICENSE-*.txt。
- cJSON：MIT（third_party/cjson/LICENSE）。
- Adam：sqliteai/adam `d1b1d19`（0.7.0），MIT；子模块 sqlite-vector `44c2329…`、sqlite-memory `359e768…`（各带 LICENSE.md）；sqlite3 amalgamation 公有领域声明——均见 third_party/adam/UPSTREAM.md。
- Sarasa Fixed SC 1.0.44：OFL-1.1；许可副本 assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt；字节级来源核对边界见 assets/fonts/README.md（尚未完成，维持"待核"表述）。
- 载荷：WinLibs `14.2.0posix-12.0.0-msvcrt-r3` 双归档（tools/toolchains.lock.json 实测 sha256），含 GCC 14.2.0 / Binutils 2.43.1 / CMake 3.31 / Ninja 1.12.1 / GNU make 4.4.1（mingw32-make）；gdb 缺位（libpython 链接问题，见 0082）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| assets/licenses/THIRD-PARTY-NOTICES.md | 第三方组件许可附录与源码要约 | 已建 |
| README.md | 许可节新增附录指针（0005 待决 3 的 README 指针要求） | 已改 |
| tasks/0100-third-party-notices.md | 本记录 | 持续更新 |

## 验证结果

- 组件覆盖核对：CUI v1.5.0（提交 `f9597a30…`，经 tasks/0004 `git ls-remote` 核对）、CUI 内嵌 Inter/Geist/Lucide/Unicode/stb、cJSON、Adam 0.7.0（`d1b1d19`）及两个子模块与 SQLite amalgamation、Sarasa Fixed SC 1.0.44、WinLibs r3 载荷（GCC 14.2.0/Binutils 2.43.1/CMake 3.31/Ninja 1.12.1/GNU make 4.4.1，mingw-w64 12.0.0）逐项写入，来源路径均可在仓库内核对。
- 打包接线：`test -f assets/licenses/THIRD-PARTY-NOTICES.md` 通过，路径与 `tools/package_win_full.sh` 的 cp 目标一致；完整打包本轮未重跑（无载荷树变更），标记未执行。
- 书面要约：三远仓地址＋三年有效期措辞已写入第四节；GPL 组件以"上游未修改发布形态＋指向官方源码"履行，符合预期口径。
- 待核项如实标注三处（见文件第五节），未宣称任何未验证的核实结论。

## 遗留问题与下一步

- mingw-w64 归档内 LICENSE 全文逐文件核对需载荷树在手时补做（当前按项目公开许可撰写并标注）。
- 字体字节级来源核对仍属 0005 待办，发布前完成。
- CMake 定版结论回写 lock 文件后需同步本附录第三节。
