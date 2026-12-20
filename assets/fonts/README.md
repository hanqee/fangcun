# 方寸 IDE 的 Sarasa 字体资源

- 使用文件：用户提供的 `SarasaFixedSC-TTF-1.0.44/SarasaFixedSC-Regular.ttf`；`make` 仅将这一款复制到 `build/assets/fonts/`（Windows 交叉构建为 `build/win/assets/fonts/`）。其内嵌家族名为 `Sarasa Fixed SC`、字重 `Regular`、版本为 `1.0.44`。当前本地文件 SHA-256：`5fb60c1a0dd5648ca9b0fa121fd83de068d7c1792e4ec52a0f0cb2762a2dcc29`。
- 上游项目：[be5invis/Sarasa-Gothic](https://github.com/be5invis/Sarasa-Gothic)，[v1.0.44 发行页](https://github.com/be5invis/Sarasa-Gothic/releases/tag/v1.0.44)。上游该标签的 [`LICENSE`](https://github.com/be5invis/Sarasa-Gothic/blob/v1.0.44/LICENSE) 为 SIL Open Font License 1.1；本目录的 `OFL-Sarasa-Gothic-1.0.44.txt` 是该标签下许可文件的原文副本，包含版权声明。上游文件 Git blob SHA-1：`aa33b7a8b1da8e6b023f0fb86b20508a3b684167`；本地副本 SHA-256：`32c932e0dbae4f6e6386964bbc2d04178707665a05ca65cf636241af13d50a53`。
- **来源核对边界**：上游发行清单 `SHA-256.txt` 只列 `SarasaFixedSC-TTF-1.0.44.7z` 的 SHA-256 `4a21da0f8761f0895e284ab3ad9a629116892e09c719140108c9d4b7895ee277`，没有列单独 TTF 的哈希。当前尚未取得完整压缩包并与本地 TTF 逐字节比对；文件名、内嵌版本与家族只能证明一致性线索，**不能证明字节级来源**。发行前应取得并校验上游压缩包，然后提取同名 TTF 对比哈希，差异未厘清时不宣称已核实原始二进制。
- 分发时让字体与上述版权/许可全文同时随软件提供，不修改字体或冒称作者背书；不将仓库中的其余字重字体批量纳入发行包。旧的 `fangcun-macos.zip`、`fangcun-windows.zip` 尚未更新，不代表这一资源布局已发布。
