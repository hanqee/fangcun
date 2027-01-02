# 任务：面板间距设置项（0124）

状态：已完成（Windows 运行时目测未测试）

## 目标、范围与验收条件

- 目标：主界面各面板（左侧窄条、左侧工具窗、编辑区、Agent 面板、底部面板）之间预留可调空白，间距大小在选项对话框「外观」页调整并持久化，对应布局讨论第 3 条。
- 范围：`ui_settings` 新增 `panel_gap`（0..16px，默认 6）；`draw_main_layout` 接线；选项页滑条与中英文案；设置往返测试与布局几何测试。不含标题栏自绘与 rail 按钮表化（第 1、2 条另议）。
- 验收条件：
  1. 选项→外观拖动「面板间距」，应用/确定后主界面间距即时变化并落盘，重启保持；
  2. 越界值拒载拒存，缺键回落默认；
  3. `ui_settings_test`、`main_layout_test` 通过，全量回归无新增失败；
  4. macOS 本机与 `make CROSS=win` 交叉编译零新告警。

## 实施记录

- 2027-01-02（回归整改）：首轮全量 fail=3，逐一定位——
  1. `build_flags_test` 假红：新键最初插在 `UI_RADIUS_DEFAULT` 之后，违反 `i18n.h` 的“只追加不插入”约定，枚举整体后移，而 Makefile 中 `single_file.o`/`debug_ui.o` 未声明 `i18n_keys.inl` 依赖、未随 `make` 重编，旧对象按旧序号取文案。修复：`UI_PANEL_GAP` 移到键表末尾，并给 `single_file.o`（补 `src/i18n.h`＋`src/i18n_keys.inl`）与 `debug_ui.o`（补 `src/i18n_keys.inl`）两条规则补依赖；
  2. `dialog_layout_test`：外观页新增滑条后 1200×780 默认窗正文溢出 33pt（该页原本顶到页高上限）。修复：字号 `cui_step_slider` 改 `plain`（与圆角三档同款，省 24pt），选项正文列距 10→8（省约 10pt），闸门转绿且四档窗×两档字号×七页全过；
  3. `startup_last_project_test`：其点击目标“启动”开关原被上述溢出裁掉致点击落空，随页高修复转绿。
- 2027-01-02（布局修正）：首版把底部面板间距挂在 `content-area` 列 gap 上，无头帧实测无效——工作区与底部面板是 `"content-v"` 分割的两个 pane 而非列的兄弟子项，改为两格外包容器 `pad_bottom`／`pad_top`；因此分屏把手两侧总间距＝2×gap＋把手宽（约 1px），布局测试按“随设定线性变化”断言而不锁把手宽度。立即模式逐帧读 prefs，应用后下一帧即生效，无需副作用挂点；选项窗内不做草稿实时预览（radius 的预览靠覆写对话框自身主题，间距属主窗布局，留待后续）。

## 产物清单

| 路径 | 用途 | 状态 |
| --- | --- | --- |
| `src/ui_settings.h` | `panel_gap` 字段 | 已生成 |
| `src/ui_settings.c` | 默认值／加载／校验／保存 | 已生成 |
| `src/i18n_keys.inl` / `i18n_en.c` | 「面板间距」文案键 | 已生成 |
| `src/main.c` | 外观页滑条 + 主布局间距接线 + 页高回收（字号滑条 plain、正文列距 10→8） | 已生成 |
| `Makefile` | `single_file.o`／`debug_ui.o` 补 `i18n_keys.inl` 依赖 | 已生成 |
| `tests/ui_settings_test.c` | 往返／缺键／越界断言 | 已生成 |
| `tests/main_layout_test.c` | 间距几何断言 | 已生成 |

## 验证结果

| 验收项 | 方法与环境 | 结果 | 证据 |
| --- | --- | --- | --- |
| 设置往返与范围校验 | `ui_settings_test`（macOS clang） | 通过 | 默认 6、12 往返、缺键回落、越界拒载拒存断言全绿 |
| 布局几何 | `main_layout_test`（CUI_NO_APP 无头帧） | 通过 | gap=0/8 时窄条-面板、内容-底部间距随设定线性变化 |
| 选项页一屏闸门 | `dialog_layout_test`（四档窗×两档字号×七页） | 通过 | 外观页加滑条后无裁切 |
| 全量回归 | `.temp/run_tests2.sh`（macOS） | 通过 | pass=39 fail=0（`.temp/run0124b.log`） |
| Windows 交叉编译 | `make CROSS=win`（llvm-mingw，msvcrt 直链） | 通过 | done=0、零告警，`build/win/fangcun.exe` 链接成功 |
| 选项页交互目测 | 本机截图冒烟（`CUI_SCREENSHOT`） | 通过 | `.temp/shot0124-options.png`：外观页「Panel gap 6 px」滑条渲染正常 |
| 主界面间距目测 | 本机截图冒烟（预置 workspace.json 开三面板） | 通过 | `.temp/shot0124-main3.png`：窄条↔项目面板、项目面板↔编辑区、内容↔底部面板、底部↔状态栏四处窗体底色空白均可见 |
| Windows 运行时 | 无 Win7/10/11 环境 | 未测试 | 仅交叉编译通过；待有环境后按最小验证矩阵补测 |

- 截图冒烟会写 `build/config`（recentFolders 等），完毕后已从 `.temp/cfgbak0124/config` 字节级还原并 `diff -r` 确认一致。

## 遗留问题与下一步

- Windows 实机目测间距观感与分屏把手命中区（gap=0 时把手仍原生可拖）未测试；macOS 目测已通过截图冒烟确认。
- 选项窗内拖动滑条不做主界面实时预览（需应用/确定后生效），与 radius 的窗内预览不同款，留待后续。
- 标题栏自绘与 rail 按钮表化未涉及。

## 外部参考（如适用）

- 无外部源码引入；布局参照仅为用户提供的 IntelliJ IDEA 界面截图（仅作研究，未引入素材）。

## 交付记录

- 提交两笔：`2d64882` feat(ui)（ui_settings 字段／加载／校验／保存＋i18n 键＋外观页滑条＋主布局接线＋两项测试＋本记录）、
  `9402559` fix(build)（Makefile 补 single_file.o／debug_ui.o 的 i18n_keys.inl 依赖）。
- 推送区间 `ee407b3..9402559` 至 origin（GitHub）、gitee、gitcode 三端，均快进成功；
  `git ls-remote refs/heads/main` 逐端核对 tip 一致为 `9402559`。
