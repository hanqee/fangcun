# 任务：0112 载荷 sha256 启动校验（0005 §五/§82 / 清单代码剩余第 3 步）

状态：已完成（2026-12-30；Windows 7/10 实机校验走 VM 批次挂账，见"遗留"）

依据：docs/decisions/0005 §五（edition.json 携带每文件 sha256 级校验信息；三条行为约束：只读、校验失败即不列出并给可操作提示且不得静默回退系统同名工具、探测不阻塞走后台线程）、§227（P2 对话框栈增项：载荷校验失败提示）。现网 edition.json 的 kits 只有 `source_zip_sha256`（上游归档摘要，装完后无从核对），edition.h:45 明注"逐文件 sha256 校验不在本层"——本任务补上发行包内的逐文件清单与启动期核对。

## 目标与验收条件

1. **哈希模块**：src/sha256.c/h——流式 SHA-256（FIPS 180-4）＋`fc_sha256_file()`；Windows 用 `_wfopen(fc_wide(path))` 开文件（路径含非 ASCII 原则，AGENTS §二）。测试：NIST 标准向量 ＋ POSIX 下与系统 `shasum -a 256` 交叉核对同一随机文件（Windows 侧仅向量）。
2. **打包生成**：tools/package_win_full.sh 在 stage 根写 `payload.sha256`：`find compilers -type f | LC_ALL=C sort | xargs shasum -a 256`，GNU sha256sum 兼容格式（`<hex>  <relpath>`）；只盖 `compilers/<kit>/` 全树（载荷＝工具链；exe/字体/edition.json 本身不进清单，不自我引用）。
3. **校验层**：edition.c 增 `fc_edition_verify(install_dir, ed, out)`（同步纯函数）：读清单→逐行哈希核对；文件缺失与哈希不符分别计数；`bad_sample[3]` 存首批样例；`kit_bad[FC_EDITION_KITS_MAX]` 按探测出的 `ed->kits` 顺序归因（两侧同读一份 edition.json，顺序确定性一致）。无 payload.sha256 → state=不可校验（0），轻量版/旧包行为零变化。清单外多出的文件不计失败（清单是下限不是上限，机房用户可能往里放东西）。
4. **接线（不阻塞）**：后台 pthread 作业（参数快照进作业体，镜像 run_job 模式；进行中不重入）——启动（fangcun_main 初始化尾）与工具链"重新检测"两处触发；完成态存静态结果；draw_shared_dialogs 每帧轮询消费；**失败弹一次 FC_DIALOG_PAYLOAD_VERIFY**（每次启动至多一次，§227）；工具链页"捆绑载荷清单"段加一行状态（校验中…／通过／失败红字——失败 kit 保留在列表如实显示，不自动改选、不静默回退系统同名工具）。
5. 验收：sha256 向量与交叉核对过；伪造目录三态（通过/篡改/缺失）单测过；注入篡改文件后 IDE 侧判定失败并出对话框（无头驱动）；全量回归 ≥32 PASS / 0 FAIL；`make CROSS=win` 过；打包脚本 stage 产物核对（payload.sha256 存在、行数＝compilers 文件数、抽查 3 行 `shasum -c` 复算一致）。整包实机（Win7/Win10）校验仍挂 VM 批次。

## 明确不做

- 就绪探测缓存（§六"探测结果按 kit id＋校验和缓存"）——属编译/运行探测改造，不在本任务；
- fangcun.exe 与字体的完整性（载荷语义＝compilers 树）；
- 校验进度条（纯文本"校验中…"，进度可见性收益低于复杂度）；
- 清单缺失即整包拒绝（轻量版退化门禁保持现状）。

## 实施切分

- ① sha256 模块＋sha256_test（NIST＋交叉核对）。
- ② package_win_full.sh 生成 payload.sha256。
- ③ fc_edition_verify＋edition_test 伪造目录三态用例。
- ④ main.c 后台作业／对话框／工具链页状态行／i18n；dialog 层测试。
- ⑤ 全量回归＋CROSS=win＋打包 dry-run 核对；任务档定稿与分组提交。

## 实施记录

### 第一批（①②③④ 代码落地，2026-12-30）

- **① sha256 基件** `src/sha256.h/.c`：FIPS 180-4 流式实现（K 表/ROTR/就地封口分块），`fc_sha256_hex` 单次摘要、`fc_sha256_file` 64KB 窗文件摘要，Windows 经 `_wfopen(fc_wide)` 开文件。`tests/sha256_test.c`：NIST 四向量（空/3/56/112 字节两类块边陷阱）＋百万 'a' 多块基准＋奇分块流式一致性（1/2/3/7/13/64/40 步循环再喂，整喂 hex 解码回 32 字节 memcmp）＋与 `shasum -a 256` 交叉核对 3000 字节随机文件＋打不开路径返回 0。登记 `.temp/run_tests2.sh`（NO_CUI＋PURE 双数组）。首稿测试文件有两处坏段（百万 'a' 残留散件、奇分块“哈希再哈希”比对）在编译前重写修正。
- **② 打包生成** `tools/package_win_full.sh`：stage 内在 python 工具自检后、压 zip 前新增 `payload.sha256` 生成——`find compilers -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256`（null 分隔防路径空格；只盖 compilers 全树，exe/字体/edition.json 不进清单无自引用）。真载荷干跑验证（独立解包不动 dist）：8577 行＝8577 文件，首/中/尾三行 `shasum -c` 复算全 OK，GNU sha256sum 兼容格式，清单 2.0M。
- **③ 校验层** `src/edition.h/.c`：`fc_edition_verify_out{state/checked/missing/mismatched/bad_sample[3]/kit_bad[]}`；`fc_edition_verify(install_dir, ed, out)`——读清单逐行核对，`<64hex>␣␣rel` 或 `␣*`（GNU 二进制标记）两形态、CRLF 容忍、行内引号形态拒识；kit 归因按 root 前缀（`compilers/<kit>` 整段命中）；清单外多文件不计差异；整份无有效行返回 0（不可校验）；read_edition_text 泛化为 read_text_at 共用。`tests/edition_test.c` 增六节：ed 缺席闭门／CRLF 正常清单（extra 未列）通过／篡改+缺失分计（bad_sample 序）／两 kit 归因分离＋不可归因行不入 kit_bad／垃圾清单不可校验／段落清理。
- **④ 接线（不阻塞）** `src/main.c`：FC_DIALOG_PAYLOAD_VERIFY＋dlg 增 `payload/payload_ran/payload_shown`；`payload_job` 镜像 run_job（参数快照、worker 只写终态、`payload_pump` 每帧消费）；触发两处＝启动初始化尾（rescan 后）与页内"重新检测"（options_preview_rescan）；pump 挂 draw_frame/draw_welcome_frame；失败且未弹过 → 开一次性 FC_DIALOG_PAYLOAD_VERIFY（§227）。draw_payload_dialog 三样例明细＋"知道了"钮；工具链页清单段尾加状态行四态（校验中…／不可校验（旧包）／通过（%d 个文件）／失败红字，§82：失败 kit 保留不改选不静默回退）；7 个 i18n 键按只追加规则上两表表尾。`tests/dialog_layout_test.c` 增 probe_payload_texts（四态互斥＋pump 一次开窗语义：二连发只弹一次、结果字段仍更新）与 probe_payload_dialog_render（标题/拼参描述/样例/按钮节点存在性）。

### 布局甄别（第一轮探针反馈）

单篇 dialog_layout_test 探针曾报 `kind=-2 1200×780: 142pt 超高`。经查属 0083 S5 遗留债：工具链页带清单段的零裁剪门自 S5 起就是放宽口径（require_no_clip=false），本任务若强化门会在 142pt 上收口失败；其中本任务新增状态行只占 ≤16pt，其余 ~126pt 为既有（判断依据：该段新增行仅一条 12pt 文本行）。处理：门维持原口径不强化，专项 compact 另立挂账（工具链页带清单版正文压缩/分组折叠）。同轮探针 code 3 系测试断言笔误（对话框应保持打开至用户关闭），已修为显式关窗后二连发。

### 第二轮修正（全量回归反馈）

- 全量首轮 31 PASS / 2 FAIL：① edition_test BUILD-FAIL——测试内变量 K 用作字面量拼接（`K "/bin"` 非法）；修为完整字符串常量（REL_GCC 三条与 mkdir/remove/rmdir 全部展开）。② i18n_test 断言表内不得残留 printf 转换符——首批 i18n 键值以 `%d` 写占位，违反既有 i18n 纪律（既有键均走 `{0}` + fc_format）；改键值为 `{0}/{1}` 占位，main.c 与 dialog_layout_test 的三处拼接同步改走 fc_format（UI_PAYLOAD_VERIFY_DESC/STATE_OK/STATE_FAIL）。
- 修正后先 `make`（i18n 表值变更须重建 i18n*.o），edition_test 单跑 PASS（含 payload 三态段）。
- 双架构交叉重编（i18n 修正后的终版源码）：`make CROSS=win` 与 `WINARCH=i686` 通过，x64 3491840 / i686 3514368 字节（与旧值同尺寸）。

### 验证与产物对账（2026-12-30 定稿前）

- 打包干跑两轮：第二轮用终版交叉 exe 重打 `tools/package_win_full.sh`，双包 x64/x86 输出 160M（解压 558M/544M），payload 行数 8577/8112 与各 compilers 文件数一致（脚本行内 echo 复核）。
- 终版 zip 内 payload.sha256 三行抽查（首/中/尾）：从 dist zip 解出清单，独立解包同一上游载荷 zip，`shasum -a 256 -c -` 逐行复算 OK。前几次抽查失败为 shell 拼接笔误（sed `^` 锚不生效/awk -v 路径双 compilers），产物本身无误。
- x86 包（8112 行）未做逐行全量复算，按对称管线＋x64 抽查通过认账；全量复算属打包机冒烟，后续可加为打包脚本自检（未列本任务范围）。

### 第三轮修正（占位符形态引发的段崩）

- 二轮全量 32 PASS / 1 FAIL：dialog_layout_test RUN-FAIL（SIGSEGV，崩点 fc_format）。根因：i18n 整数占位符既有形态是 `{0:d}`，我二轮改成的 `{0}` 会被 fc_format 按字符串槽取 va_arg——传入 int 8577 被当指针解引用，崩溃地址 0x2181 恰等于 8577 的十六进制，自证。i18n_test 拦不住：占位符签名比对只查两表序列一致（`{0}` 对 `{0}` 一致）＋表内禁 `%d`，形态合法性在变参消费层才暴露。
- 修正：三处键（VERIFY_DESC/STATE_OK/STATE_FAIL）zh/en 两表改为 `{0:d}`/`{1:d}`；重建＋整测重链后全量回归 **pass=33 fail=0**（基线 32＋新增 sha256_test），含 dialog_layout_test 新探针（四态状态行、pump 一次性开窗语义、payload 对话框渲染）。
- 交叉构建在 i18n 值修正后须复验（0111 同款纪律），复验通过后重打整包替代 dist 旧件。

## 遗留与未测项

- Windows 7/10 实机启动校验（后台核对真实速度、失败弹窗在实系统的表现）：走既定 Win7 VM 批次统一验证，本任务到"macOS 无头驱动＋交叉构建"层。
- 工具链页带清单段的 142pt 既有布局债（0083 S5 起）：另立专项 compact 收口，本任务不夹带。
- 打包机行级全量复算自检（`shasum -c` 全清单）未加入脚本，按抽查认账（x64 首中尾三行）；后续可挂打包尾部校验。

## 提交记录

- b642112 feat(sha256): 新增载荷校验用 SHA-256 哈希基件（0112 切①）
- 6414752 test: 新增 sha256_test 覆盖 NIST 向量与文件摘要交叉核对（0112 切①）
- 971cae0 feat(edition): 载荷清单逐文件 sha256 核对层 fc_edition_verify（0112 切③）
- 99ebbed feat(main): 载荷校验后台作业与一次性失败提示接线（0112 切④）
- e649ecc feat(package): 完整版打包生成 payload.sha256 载荷清单（0112 切②）
- cab48ac docs(tasks): 0112 任务记录收口

三远端推送（2026-12-30）：origin/gitee/gitcode 均 d6919c3..cab48ac main→main 快进成功，ls-remote 三处 tip 一致为 cab48ac；gitcode 钩子检查 PASSED。本次区间含 0111 六笔与 0112 七笔共 17 笔（含先前补记）。


