#!/bin/bash
# 0085：完整版整合包组装——方寸C 主程序 + 0082 工具链载荷 → 裸 Win7 解压即用。
# 用法：tools/package_win_full.sh [载荷目录，默认 ~/fangcun-payload/out]
# 前置：make CROSS=win 与 make CROSS=win WINARCH=i686 已构建。
# 输出：固定 dist/fangcun-win-{x64,x86}-full-<VERSION>.zip（与轻量包同目录，载荷 zip 不进 Git）。
# 版本唯一真源：仓库根 VERSION 文件（功能规划全部完成前一律 alpha）。
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$PWD"
PAYLOAD_DIR="${1:-$HOME/fangcun-payload/out}"
OUT_DIR="${OUT_DIR:-$REPO/dist}"
FC_VERSION="$(tr -d '[:space:]' < "$REPO/VERSION" 2>/dev/null || echo v0.1.1-alpha)"
DATE_TAG="$(date '+%Y-%m-%d %H:%M')"
GIT_REV="$(git describe --always --dirty)"
STAGE_ROOT="$(mktemp -d)"
trap 'rm -rf "$STAGE_ROOT"' EXIT

zip_of() { case "$1" in x64) echo "$PAYLOAD_DIR/fangcun-mingw-x86_64-gcc-14.2.0-winlibs-trim.zip";; x86) echo "$PAYLOAD_DIR/fangcun-mingw-i686-gcc-14.2.0-winlibs-trim.zip";; esac; }
kit_id() { case "$1" in x64) echo "winlibs-gcc-14.2.0-msvcrt-x86_64";; x86) echo "winlibs-gcc-14.2.0-msvcrt-i686";; esac; }
kit_src() { case "$1" in x64) echo "mingw64";; x86) echo "mingw32";; esac; }
exe_of() { case "$1" in x64) echo "build/win/fangcun.exe";; x86) echo "build/win-i686/fangcun.exe";; esac; }
arch_label() { case "$1" in x64) echo "x86-64";; x86) echo "x86 (32 位)";; esac; }

for A in x64 x86; do
  ZIP="$(zip_of "$A")"; EXE="$(exe_of "$A")"; KIT="$(kit_id "$A")"
  [ -f "$ZIP" ] || { echo "缺载荷 zip：$ZIP（先完成 0082 组装）" >&2; exit 1; }
  [ -f "$EXE" ] || { echo "缺主程序 $EXE（先 make CROSS=win / WINARCH=i686）" >&2; exit 1; }

  S="$STAGE_ROOT/fangcun"
  rm -rf "$S"; mkdir -p "$S/assets/fonts" "$S/config" "$S/compilers"
  cp "$EXE" "$S/fangcun.exe"
  cp SarasaFixedSC-TTF-1.0.44/SarasaFixedSC-Regular.ttf "$S/assets/fonts/"
  cp assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt "$S/assets/fonts/"

  echo "[${A}] 解包载荷 → compilers/${KIT}"
  bsdtar -xf "$ZIP" -C "$S/compilers"
  mv "$S/compilers/$(kit_src "$A")" "$S/compilers/${KIT}"

  PAYLOAD_SHA="$(shasum -a 256 "$ZIP" | cut -d' ' -f1)"

  cp packaging/win/README-full.txt "$S/README.txt"
  printf '\n构建信息\n--------\n版本：%s\n构建日期：%s\n提交：%s\n形态：完整版（内置 %s，msvcrt 载荷）\n载荷 zip SHA-256：%s\n' \
    "$FC_VERSION" "$DATE_TAG" "$GIT_REV" "$KIT" "$PAYLOAD_SHA" >> "$S/README.txt"

  python3 - "$S" "$KIT" "$PAYLOAD_SHA" "$GIT_REV" "$DATE_TAG" "$FC_VERSION" <<'PY'
import json, sys, pathlib
stage, kit, sha, rev, when, ver = sys.argv[1:7]
abi = 64 if kit.endswith('x86_64') else 32
binpath = pathlib.Path(stage) / 'compilers' / kit / 'bin'
tools = {n.lower(): (binpath / f'{n}.exe').exists()
         for n in ('gcc','g++','mingw32-make','ninja','cmake','gdb','gdbserver','as','ld','ar','objdump')}
edition = {
  'edition': 'full', 'platform': 'windows', 'abi': abi, 'version': ver,
  'kernel_min': rev, 'built_at': when,
  'prereq': {'os': 'Windows 7 SP1 及以上', 'network': False, 'vc_redist': False},
  'kits': [{
    'id': kit, 'root': f'compilers/{kit}', 'abi': abi, 'libc_flavor': 'msvcrt',
    'version': 'gcc-14.2.0 / binutils-2.43.1 / cmake-3.31 / ninja-1.12.1 / make-4.4.1',
    'source_zip_sha256': sha,
    'has': {k: v for k, v in tools.items() if k != 'gdb'},
    'gdb': False,
    'gdb_note': '载荷不含 gdb（两来源均链接 libpython，见 tasks/0082）；调试待无 Python 自建 gdb'
  }],
  'licenses': {
    'fangcun': '见仓库 LICENSE',
    'toolchain': 'GCC/Binutils 为 GPL-3.0+（含 GCC Runtime Exception），CMake 为 BSD-3，详见 THIRD-PARTY-NOTICES',
    'font': 'Sarasa Fixed SC 为 OFL-1.1，副本见 assets/fonts/',
    'offer': '完整源码与书面要约获取方式见 README'
  }
}
pathlib.Path(stage, 'edition.json').write_text(json.dumps(edition, ensure_ascii=False, indent=2) + '\n')
missing = [k for k, v in edition['kits'][0]['has'].items() if not v]
if missing: sys.exit(f'载荷缺少关键工具: {missing}')
PY

  # 0112（0005 §五）：compilers/ 全树逐文件 sha256 清单，GNU sha256sum 兼容格式
  # `<hex>  <relpath>`。只盖载荷（工具链树）；exe/字体/edition.json 不进清单，无自引用。
  ( cd "$S" && find compilers -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256 > payload.sha256 )
  echo "[${A}] payload.sha256：$(wc -l < "$S/payload.sha256" | tr -d ' ') 个文件，$(du -h "$S/payload.sha256" | cut -f1)"

  cp assets/licenses/THIRD-PARTY-NOTICES.md "$S/" 2>/dev/null \
    || echo "提示：assets/licenses/THIRD-PARTY-NOTICES.md 不存在，许可附录待 0005 遗留待决 3 定稿" >&2

  OUT="$OUT_DIR/fangcun-win-${A}-full-${FC_VERSION}.zip"
  rm -f "$OUT"
  ( cd "$STAGE_ROOT" && zip -r -q -X9 "$OUT" fangcun )
  echo "[${A}] 完成 → $OUT（$(du -h "$OUT" | cut -f1)，解压后 $(du -sh "$S" | cut -f1)）"
done
