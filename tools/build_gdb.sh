#!/bin/bash
# 0102（0005 §十 来源A）：交叉构建零 Python gdb 15.2（--without-python），
# 产出可直接放进 kit 的 gdb.exe（导入表不含 libpython*，兼容裸 Win7）。
#
# 用法：tools/build_gdb.sh [x86_64|i686|both] [--install <winlibs树根>]
#   例：tools/build_gdb.sh x86_64 --install ~/fangcun-payload/work/mingw64
#   （--install 仅对 x86_64 生效；i686 请指向 mingw32 树根。）
#
# 前置：宿主侧 llvm-mingw（LLVM_MINGW，默认 /Users/hanqee/toolchain/llvm-mingw，
#   提供 *-w64-mingw32 三元组＝msvcrt 运行时）；GNU make；bsdtar/tar。
#   注意不能用 WinLibs 树自身的 gcc 做宿主编译——那是 Windows 二进制。
# gdb 源码自动下载到 ~/fangcun-payload/cache（sha256 见 toolchains.lock.json）。
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$PWD"
LLVM_MINGW="${LLVM_MINGW:-/Users/hanqee/toolchain/llvm-mingw}"
CACHE="${CACHE_DIR:-$HOME/fangcun-payload/cache}"
BUILD_ROOT="${BUILD_ROOT:-$HOME/fangcun-payload/gdb-build}"
GDB_VERSION=15.2
TARBALL="gdb-${GDB_VERSION}.tar.xz"
GDB_URL="https://sourceware.org/pub/gdb/releases/${TARBALL}"

ARCH=""
INSTALL_TREE=""
while [ $# -gt 0 ]; do
  case "$1" in
    x86_64|i686|both) ARCH="$1" ;;
    --install) INSTALL_TREE="${2:-}"; shift ;;
    *) echo "用法: $0 [x86_64|i686|both] [--install 树根]" >&2; exit 2 ;;
  esac
  shift
done
ARCH="${ARCH:-both}"
[ -x "$LLVM_MINGW/bin/x86_64-w64-mingw32-clang" ] || {
  echo "找不到 llvm-mingw（LLVM_MINGW=$LLVM_MINGW）" >&2; exit 1; }

# 1) 源码就位（首跑后把实测 sha256 回写 tools/toolchains.lock.json 的 gdb.source）
mkdir -p "$CACHE"
if [ ! -f "$CACHE/$TARBALL" ]; then
  curl -fSL -o "$CACHE/$TARBALL" "$GDB_URL"
fi
echo "源码 sha256: $(shasum -a 256 "$CACHE/$TARBALL" | cut -d' ' -f1)"

SRC="$CACHE/gdb-$GDB_VERSION"
[ -d "$SRC" ] || tar xJf "$CACHE/$TARBALL" -C "$CACHE"
# 1a) clang 18+ 把枚举越界折叠（T(-1)<T(0)）判为非常量表达式且无标志可豁免
# （2026-12-29 实测，-fno-strict-enums 等无效）；改用 __underlying_type 扩展
# 探测符号性，与 GCC 原语义按各自 ABI 一致。构建期补丁，仅一处，幂等。
EF="$SRC/gdbsupport/enum-flags.h"
if ! grep -q '__underlying_type (T)' "$EF"; then
  sed -i.bak 's/static_cast<bool>(T (-1) < T (0))/static_cast<bool>((__underlying_type (T)) (-1) < 0)/' "$EF"
fi

# 1b) gdb-15.2 顶层 configure 硬要求 GMP 4.2+/MPFR 3.1.0+（实测报错，无
# --without 开关），先交叉构建两枚静态依赖装进 per-arch prefix。
GMP_VERSION=6.3.0
MPFR_VERSION=4.2.2
# gmplib.org 本机不可达（curl 28，2026-12-29 实测）；按可用性排序回退。
fetch() {
  local TARB="$1"; shift
  [ -f "$CACHE/$TARB" ] && return 0
  for URL in "$@"; do
    if curl -fSL --connect-timeout 20 --retry 2 -o "$CACHE/$TARB.part" "$URL"; then
      mv "$CACHE/$TARB.part" "$CACHE/$TARB"; return 0
    fi
    rm -f "$CACHE/$TARB.part"
  done
  echo "下载失败：$TARB（所有镜像均不可达）" >&2; return 1
}
build_dep() {
  local NAME="$1" A="$2" TRIPLE="${2}-w64-mingw32"
  local TARB VER SRC DIR OBJ EXTRA
  case "$NAME" in
    gmp)  VER=$GMP_VERSION;  TARB="gmp-${VER}.tar.xz"; EXTRA="" ;;
    mpfr) VER=$MPFR_VERSION; TARB="mpfr-${VER}.tar.xz"
          EXTRA="--with-gmp=$BUILD_ROOT/prefix-$A" ;;
  esac
  case "$NAME" in
    gmp) fetch "$TARB" \
           "https://ftp.gnu.org/gnu/gmp/gmp-${VER}.tar.xz" \
           "https://mirrors.tuna.tsinghua.edu.cn/gnu/gmp/gmp-${VER}.tar.xz" \
           "https://gmplib.org/download/gmp/gmp-${VER}.tar.xz" ;;
    mpfr) fetch "$TARB" \
            "https://www.mpfr.org/mpfr-${VER}/mpfr-${VER}.tar.xz" \
            "https://ftp.gnu.org/gnu/mpfr/mpfr-${VER}.tar.xz" \
            "https://mirrors.tuna.tsinghua.edu.cn/gnu/mpfr/mpfr-${VER}.tar.xz" ;;
  esac
  echo "[$NAME $A] sha256: $(shasum -a 256 "$CACHE/$TARB" | cut -d' ' -f1)"
  SRC="$CACHE/${NAME}-${VER}"
  [ -d "$SRC" ] || tar xJf "$CACHE/$TARB" -C "$CACHE"
  DIR="$BUILD_ROOT/prefix-$A"; OBJ="$BUILD_ROOT/$NAME-$A-build"
  mkdir -p "$DIR" "$OBJ"
  ( cd "$OBJ"
    [ -f Makefile ] || "$SRC/configure" --host="$TRIPLE" --build="$("$SRC"/config.guess)" \
      --prefix="$DIR" --disable-shared --enable-static $EXTRA \
      CC="${TRIPLE}-clang" AR="${TRIPLE}-ar" RANLIB="${TRIPLE}-ranlib"
    make -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)" && make install
  )
}
prep_deps() {
  export PATH="$LLVM_MINGW/bin:$PATH"
  build_dep gmp "$1"
  build_dep mpfr "$1"
}

build_one() {
  local A="$1" TRIPLE OBJ
  TRIPLE="${1}-w64-mingw32"
  OBJ="$BUILD_ROOT/$A-build"
  mkdir -p "$OBJ"
  export PATH="$LLVM_MINGW/bin:$PATH"
  [ -f "$BUILD_ROOT/prefix-$A/lib/libmpfr.a" ] || prep_deps "$A"
  ( cd "$OBJ"
    # 依赖口径（gdb-15.2 tarball 已内嵌）：readline/zlib/libiberty/
    # gdbsupport/libdecnumber/libbacktrace 随源码；外部依赖一律裁掉：
    #   --without-python 零 Python（本任务核心，Win7 前提）
    #   --without-expat  XML target 描述退化（gdb/configure.ac 支持该开关）
    #   --disable-binutils 只产 gdb；MAKEINFO=true 跳过 texinfo
    #   GMP/MPFR 为硬依赖（2026-12-29 configure 实测报错），用同三元组
    #   交叉构建的静态库经 --with-gmp/--with-mpfr 指入。
    [ -f Makefile ] || "$SRC/configure" \
      --host="$TRIPLE" --target="$TRIPLE" --build="$("$SRC"/config.guess)" \
      --without-python --without-expat \
      --with-gmp="$BUILD_ROOT/prefix-$A" --with-mpfr="$BUILD_ROOT/prefix-$A" \
      --disable-binutils --disable-werror \
      --with-pkgversion="Fangcun C ${TRIPLE} (no-python)" \
      CC="${TRIPLE}-clang" CXX="${TRIPLE}-clang++" \
      CXXFLAGS="-g -O2 -fno-strict-enums" \
      AR="${TRIPLE}-ar" RANLIB="${TRIPLE}-ranlib" STRIP="${TRIPLE}-strip" \
      MAKEINFO=true
    make -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)" MAKEINFO=true
  )
  # libtool 交叉链 Windows 目标时真身落 .libs/，顶层 gdb.exe 可能是残壳
  # （2026-12-29 实测：顶层 22KB 仅 3 个 api-ms 导入，.libs 126MB 完整）。
  local BIN="$OBJ/gdb/.libs/gdb.exe"
  [ -f "$BIN" ] || BIN="$OBJ/gdb/gdb.exe"
  [ -f "$BIN" ] || { echo "[$A] 未产出 gdb.exe" >&2; return 1; }
  if [ "$(wc -c < "$BIN")" -lt 1048576 ]; then
    echo "[$A] 失败：gdb.exe 仅 $(wc -c < "$BIN") 字节，疑似 libtool 残壳" >&2; return 1
  fi
  # 2) 零 Python 哨兵：导入表与字符串双重检查（0005 §四 gdb 探测同口径）
  if "$LLVM_MINGW/bin/${TRIPLE}-objdump" -p "$BIN" | grep -qi 'libpython'; then
    echo "[$A] 失败：导入表含 libpython" >&2; return 1
  fi
  if strings -a "$BIN" | grep -qi 'libpython'; then
    echo "[$A] 失败：字符串含 libpython 引用" >&2; return 1
  fi
  "$LLVM_MINGW/bin/${TRIPLE}-strip" "$BIN"
  echo "[$A] OK: $BIN ($(du -h "$BIN" | cut -f1), 零 libpython)"
  # 3) 可选装进 winlibs 解压树（供 fetch-bundle/打包流程带出）
  if [ -n "$INSTALL_TREE" ] && [ "$A" = "x86_64" ]; then
    cp "$BIN" "$INSTALL_TREE/bin/gdb.exe"
    echo "[$A] 已安装 $INSTALL_TREE/bin/gdb.exe（重打载荷 zip 前请复核 0005 §7.2 清单）"
  fi
}

case "$ARCH" in
  x86_64) build_one x86_64 ;;
  i686)   build_one i686 ;;
  both)   build_one x86_64; build_one i686 ;;
esac
