# 任务：固化 Windows 打包位置（make package-win → dist/fangcun-win.zip）

状态：完成

## 目标、范围与验收条件

- 目标：用户指出打包产物位置此前不固定（最早一次直接放在仓库根目录，`.gitignore` 中遗留的 `/fangcun-*.zip` 规则可证；0045 复测包又放在 `.temp/` 下且文件名带日期），要求把打包位置固化为可预期路径。
- 方案：打包从"一次性手工命令"升级为 Makefile 目标 `make package-win`，输出永远为 `dist/fangcun-win.zip`（固定名，每次覆盖）；包内静态说明改为仓库内受版本管理的模板 `packaging/win/README.txt`，"构建信息"段（日期 + `git describe --always --dirty`）在打包时自动生成，不再手工维护。
- 范围：仅打包流程；不改变包内布局（fangcun.exe 在 zip 根目录 + assets/fonts + config/），与 0045 前的手工包保持一致。
- 验收条件：`make package-win` 一条命令完成交叉构建、组装与压缩；产物路径与文件名固定；README 构建信息自动生成且如实反映工作区是否含未提交改动；zip 内容与既有手工包布局一致。

## 实施记录

- 2026-12-22：Makefile 新增 `package-win` 目标（先 `$(MAKE) CROSS=win`，构建失败即中止、不会用旧产物打包；清理并重建 `build/pkg/fangcun` 暂存目录；复制 exe、Sarasa 字体与 OFL 许可、README 模板；追加生成的构建信息段；Info-ZIP 压缩到 `dist/fangcun-win.zip`）。原 `build/win/README.txt` 为一次性手工文件，由 `packaging/win/README.txt` 模板 + 动态生成取代。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `Makefile` | 新增 package-win 目标与 PKG_DIR/DIST_ZIP 变量 | 已验证 |
| `packaging/win/README.txt` | 包内说明的受版本管理模板（构建信息段由打包时追加） | 已验证 |
| `.gitignore` | 新增 `/dist/` 忽略打包产物 | 已验证 |
| `tasks/0046-package-target.md` | 本记录 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 一条命令打包 | `make package-win`（macOS，llvm-mingw 交叉构建无增量重编） | 通过 | dist/fangcun-win.zip 13MB |
| 产物路径固定 | 固定名 dist/fangcun-win.zip，重复执行覆盖 | 通过 | zip 内 7 个条目，布局与 0045 手工包一致 |
| 构建信息自动生成 | 解包检查 README.txt 尾部 | 通过 | "构建日期：2026-12-22 20:08 / 提交：3675a02-dirty"（如实反映 0045 修复未提交） |
| Windows 解包实测 | 需 Windows 实机 | 未测试 | 包内容与 0045 已交付包一致（同一 exe），可沿用复测结论 |

## 遗留问题与下一步

- `.temp/fangcun-win-20261222.zip` 为 0045 复测用的旧手工包，已被 dist/fangcun-win.zip 取代，可自行删除。
- 此前打包位置飘忽的直接原因：打包从未进构建系统，是临时手工操作；本任务后以 `make package-win` 为唯一打包入口。
- 尚无 macOS 包目标；如需可按同样模式加 `package-mac`。

## 提交

- 2026-12-22：`19c685c` build(packaging) Makefile 目标、说明母版、忽略规则与任务记录一同提交。
- 同日推送三远端 `main`（3675a02..a20e5f6，共 3 个提交，含 0045）：origin（GitHub）、gitee、gitcode 均快进成功，最终提交 `a20e5f6`。

## 外部参考（如适用）

- 不适用，未引入外部内容。
