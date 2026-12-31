# 任务：选项窗口深色底色统一并贴合主窗口背景

状态：已完成（macOS 截图像素证据与全量回归通过；Windows 实机目验未执行，与既有批次同留 VM 批次）

## 目标、范围与验收条件

- 目标：深色主题下，选项对话框内部的“黑色”底色当前不统一，且与主窗口背景的黑色不一致；将选项窗底色修正为与主窗口背景颜色相同。
- 范围：`src/main.c` 的 `options_palette`（0105 S2 引入的选项窗帧级主题覆写）深色分支；不改动亮色分支观感、不改 CUI 主题预设与其他界面。
- 验收条件：
  1. 像素证据确认现状与修正效果（`CUI_THEME=dark` + `CUI_SCREENSHOT` 截图采样）；
  2. 修正后选项窗面板底＝主窗口背景色（窗口清屏色 `CUI_TOKEN_BACKGROUND`＝#121212），窗内不再出现第二种大块黑；
  3. 亮色分支像素不变（no-op 覆写）；
  4. 全量回归通过；界面最终观感由用户目验。

## 实施记录

- 2026-12-31 复现与定位（`CUI_THEME=dark` + `FC_SMOKE_WORKSPACE` + `FC_SMOKE_PAGE=oX`，`CUI_SCREENSHOT_FRAMES=40`，2400×1560 PNG 像素统计）：
  - 主窗口深色背景＝#121212（`cui.c` 以 `CUI_TOKEN_BACKGROUND` 清屏，实测整窗约 96% 占比）；rail 为 #242424（`SURFACE_MUTED`）。
  - 修改前选项窗：面板底 #45494A（options_palette 覆写的 `SURFACE_RAISED`，76%），窗内另有 11.7% 的 #1D1D1D 大块＝`cui__well_bg`（`mix(SURFACE #181818, SURFACE_MUTED #242424, 0.45)`，即 step_slider 控件井）——即“不统一的第二种黑”，且两者都不是主窗口的 #121212。
- 2026-12-31 修改（src/main.c）：
  - `fc_opt_tokens` 8→10 项：新增 `CUI_TOKEN_SURFACE`、`CUI_TOKEN_SURFACE_MUTED` 覆写；`opt_pal_save`/`cols` 数组同步 10。
  - 深色分支：`SURFACE`/`SURFACE_MUTED`/`SURFACE_RAISED` 三面帧内统一取 `th->colors[CUI_TOKEN_BACKGROUND]`（随主题联动，不写死色值）；面板、well 井、`well_inset` 嵌入面等 mix 派生色全部自然落到同一底色；描边 #5C5F60、导航选中块 #4C5052（用户拍板值）、文字色维持不变。
  - 亮色分支：`SURFACE` 覆写为纯白（与主题原生值相同）、`SURFACE_MUTED` 直取主题原生值，均为 no-op，亮色观感零变化。
  - 顺手删除 `draw_options_dialog` 内 HEAD 存量死变量 `oqs`（唯一告警来源，恢复零告警构建）。
- 2026-12-31 验证（截图 + 像素统计，临时 HOME／临时工作区，`build/config` 快照比对逐字节还原）：
  - 修改后深色 o0/o2/o4：面板底采样（导航列中点、内容列中点、面板左缘、右缘）全部 #121212；o0 基底 88.2%、o2 93.7%、o4 89.3% 为 #121212；#45494A 与 #1D1D1D 大块消失。剩余色均为控件层与文字：#1E/#20（segmented 轨道＝6% 前景叠加）、#202020（次级按钮＝`mix(SURFACE,FOREGROUND,0.04)`）、#4C5052（导航选中）、#353535（`CONTROL_TRACK` 沟槽）、#E8E8E8（拇指）、正文 #DFE1E5/#F5F5F5 等。
  - 修改后浅色 o0：基底 #FFFFFF 77.2%、井 #FAFAFA（与改前公式一致）、选中 #DAE3F3——亮色无回归。
  - 主窗口深色截图不受影响（改动仅在选项窗帧内覆写并帧尾还原）。
  - `make` 零告警；全量回归：`zsh .temp/run_tests2.sh` pass=38 fail=0 全绿（含选项草稿、对话框布局、无头键盘等用例）。
- 2026-12-31 收口：用户拍板提交并推送三远端。代码提交 `6fc454e`（fix(options): 深色底色统一为主窗口背景）；提交区间与三端推送结果补记于下节。

## 提交与推送

- 本任务提交区间：`6fc454e`（fix(options) 代码修正）、`56776c2`（docs(tasks) 收口记录）。
- 三端推送：`git push origin/gitee/gitcode main`，均自 `64e1069` 快进至 `56776c2`，返回成功；`git ls-remote` 核对三端 main 指针均为 `56776c2` 与本地一致（gitcode 钩子检查 PASSED）。
- 每端一次推送成功，无补推与重试。

## 发行包重打（2026-12-31 20:12）

- 动因：dist/ 四包为 11:08–11:10 旧产物（不含 0119 修复），用户要求重新打包。
- 命令序列：`make package-win` → `make package-win WINARCH=i686` → `bash tools/package_win_full.sh`（载荷取 `~/fangcun-payload/out` 12-28 trim 包，sha256 同 0112 记录口径重建）。
- 产物（dist/，全部含 931f4b4 构建、构建日期 2026-12-31 20:12，交叉编译零告警）：
  - `fangcun-win-x64-light-v0.1.1-alpha.zip`（13.6 MB，7 文件，无 edition.json——轻量退化门禁保持）
  - `fangcun-win-x86-light-v0.1.1-alpha.zip`（13.7 MB）
  - `fangcun-win-x64-full-v0.1.1-alpha.zip`（161 MB，payload.sha256 8577 行、edition.json kernel_min=931f4b4、THIRD-PARTY-NOTICES 在位）
  - `fangcun-win-x86-full-v0.1.1-alpha.zip`（160 MB，payload.sha256 8112 行）
- SHA-256：
  - x64-full `bc0a19f15eb3ce25bcbe5b7bc50ed2420fe66c33845c7adc893444f82ebc90b2`
  - x64-light `17cab532ae91535c1c6fea9fcb90777c690a7b52807a928f566e0b82c761bffb`
  - x86-full `ca24ae2587532098b0590ee96ed7031376a739c165565ef4854ced420f0ccec2`
  - x86-light `b88ccbb3b90f978c71521ff97f654609f3f7022008edfd884f5e7c5b36978501`
- Windows 实机运行验证未执行（与批次 VM 验证同留）；本记录待随下轮提交入库。

## 产物清单

- `src/main.c`：`options_palette`/`fc_opt_tokens` 扩展与深色底色统一（唯一代码变更）。
- `tasks/0119-options-dark-theme-unification.md`：本记录。
- 截图与脚本为临时产物（`/tmp/fc0119.*`），不入库。
