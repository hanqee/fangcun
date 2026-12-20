# 任务：优先使用更纱黑体简体中文常规体

状态：部分完成（许可已补齐，字体二进制来源及目标平台待验）

## 目标与验收

- 从程序旁 `assets/fonts/SarasaFixedSC-Regular.ttf` 加载，统一替换 CUI 的正文、中等、标题和等宽字体角色（含代码编辑器）；缺失则报错退出，不自动尝试系统字体。
- `make` 只复制用户目录中的 Regular.ttf 到各构建目录资源位置；不复制整个字体目录，不覆盖旧 ZIP。未来发行包需此字体及对应许可/版权声明，待核实后打包。
- macOS 构建、字体角色及中文/代码渲染、现有测试和 Windows 交叉编译通过；目标 Windows 运行待测。用户主动选择系统字体的设置留待后续实现。

- 2026-12-20：本轮目标是取得 v1.0.44 原始许可与版权文本，核对 Regular.ttf 的发布资产来源与哈希，并将必要文件纳入未来资源布局；不以网页摘要代替许可全文，也不修改旧 ZIP。

## 来源与许可

- 用户提供 `SarasaFixedSC-TTF-1.0.44/SarasaFixedSC-Regular.ttf`，内嵌家族 `Sarasa Fixed SC`、Regular、Version 1.0.44；本地 SHA-256 `5fb60c1a0dd5648ca9b0fa121fd83de068d7c1792e4ec52a0f0cb2762a2dcc29`。上游项目 `https://github.com/be5invis/Sarasa-Gothic` 的 v1.0.44 发行页与标签 LICENSE 表示 SIL OFL 1.1。已取得上游许可原文并以 GitHub API 同标签返回的 4702 字节核对一致，存入 `assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt`，SHA-256 `32c932e0dbae4f6e6386964bbc2d04178707665a05ca65cf636241af13d50a53`。
- 上游 `SHA-256.txt` 文件哈希与发布 API 中资产 digest 相同（`17af5307e6b1267957d29a991a8bc5c2dff10ea8d085202b946ea7cf2eeb0d53`），但其中只列压缩包 `SarasaFixedSC-TTF-1.0.44.7z` 的 SHA-256 `4a21da0f8761f0895e284ab3ad9a629116892e09c719140108c9d4b7895ee277`。压缩包下载极慢且超时，未获取完整档案；不能声称本地 TTF 与官方发布资产字节相同。旧 ZIP 未修改，不宣称已制作或验证正式发行包。

## 实施与验证

- 添加 `src/font_support.[ch]`：按可执行文件位置查找 `assets/fonts/SarasaFixedSC-Regular.ttf`，开发构建再找仓库目录，最后按系统字体回退；Windows 使用宽字符文件路径读取。`src/main.c` 两处窗口初始化均调用此逻辑；`Makefile` 增加链接。
- `tests/font_support_test.c` 验证开发构建加载来源为 `FC_FONT_DEV`；macOS/Windows 交叉编译通过；CUI 截图 `sarasa-dev.png` 显示中文可读，无明显缺字或裁切。独立发行目录和无字体系统回退未测试：组合临时目录执行被运行时拒绝，未换方式规避。
- `README.md` 更新资源路径与打包边界。未修改旧 ZIP，也未复制或打包整个字体目录。
- 2026-12-20：用户明确要求程序包字体作为界面及编辑器字符的默认字体，不自动使用系统字体。调整为构建时仅复制 Regular.ttf 至 `build/assets/fonts/`（Windows 构建为 `build/win/assets/fonts/`），加载后替换 BODY、MEDIUM、DISPLAY、MONO 四个角色（图标角色保留）；字体缺失则启动失败并报错，避免无提示改用系统字体。macOS 构建与 Windows 交叉编译成功；`tests/font_support_test.c` 确认加载来源为程序旁字体且正文/等宽角色可测量，构建字体哈希与源文件一致。`sarasa-all-text.png` 显示中文菜单、英文/数字代码和行号可读，未见明显裁切重叠；标签/设置状态回归 PASS。未实测 Windows、字体缺失的独立运行场景或真实菜单点击；用户主动选择系统字体的设置尚无入口，本轮不实现。
- 2026-12-20：补入 v1.0.44 原始许可全文和来源说明；Makefile 构建时把许可与单个字体复制到同一资源目录。`make`、`make CROSS=win` 后两处构建资源目录均仅有 Regular.ttf 与许可文本，逐字节比对源文件通过；`git diff --check` 通过。字体二进制上游逐字节核验因压缩包下载超时未完成，已记录在 `assets/fonts/README.md`；未修改旧 ZIP。

## 本轮验证与遗留

- 许可：上游 v1.0.44 标签 LICENSE 的 GitHub API base64 内容与取得的原文为同一 4702 字节；`assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt` 的 SHA-256 为 `32c932e0dbae4f6e6386964bbc2d04178707665a05ca65cf636241af13d50a53`，包含版权和 OFL 1.1 全文。macOS/Windows 构建目录中的许可均逐字节相同。
- 字体：本地及两个构建副本 SHA-256 均为 `5fb60c1a0dd5648ca9b0fa121fd83de068d7c1792e4ec52a0f0cb2762a2dcc29`；`fontTools` 读取内嵌家族 `Sarasa Fixed SC`、`Regular`、`Version 1.0.44`。
- 来源缺口：上游 SHA-256 清单与 GitHub 资产 digest 一致，但只校验压缩包；该包下载不足且超时，**尚未与压缩包内 Regular.ttf 做字节比对**。本轮仅完成许可原文来源核对和字体版本/家族一致性核对，不能把本地字体判定为官方原样发布物。待获取完整上游档案后先验压缩包 SHA-256，再提取该单个 TTF 对比；不需下载/打包其余字重。
