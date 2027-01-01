# third_party/libvterm 引入记账

按 `AGENTS.md` 第四节与 `docs/decisions/0008-integrated-terminal.md` vendor 引入。

- 上游仓库：neovim/libvterm <https://github.com/neovim/libvterm>，锁定 tag `v0.3.3`，
  tarball <https://codeload.github.com/neovim/libvterm/tar.gz/refs/tags/v0.3.3>，
  sha256 `0babe3ab42c354925dadede90d352f054aa9c4ae6842ea803a20c9741e172e56`，MIT（见 `LICENSE`）。
- 用途：内嵌终端的 VT100/xterm 仿真核心（字节流 → 屏幕网格）。Neovim 内置终端同源实现。
- 上游版权：Copyright (c) 2008 Paul Evans <leonerd@leonerd.org.uk>。

## 文件范围（核心仿真最小集，2027-01-01）

- `include/`：`vterm.h`、`vterm_keycodes.h`（公开头）。
- `src/`：`vterm.c`、`parser.c`、`state.c`、`screen.c`、`pen.c`、`keyboard.c`、`mouse.c`、
  `unicode.c`、`encoding.c` ＋内部头 `vterm_internal.h`、`utf8.h`、`rect.h`。
- `src/fullwidth.inc`、`src/encoding/DECdrawing.inc`、`src/encoding/uk.inc`：
  上游 Makefile 用 perl 脚本自 `.tbl` 生成的表，本仓库预生成入库（构建期不再依赖 perl）。
- **未拷贝**：`bin/`（unterm 等工具）、`t/`（上游 harness 测试）、`*.pc.in`、构建脚本、
  `src/encoding/*.tbl`（.inc 已入库，需要再生成时按上游 `tbl2inc_c.pl` 处理）。

## 编译开关

无（未定义 `HAVE_ICONV` 等可选特性，encoding.c 走内置查表路径；
macOS 与 `make CROSS=win`（msvcrt）均验证纯 C99 编译通过）。
vendor 源不套用本项目 `-Wall -Wextra` 门槛，Makefile 中以 `-w` 静默编译（同 Adam 惯例）。

## 本地补丁

无。
