#!/bin/bash
# 0082：按 docs/decisions/0005 §7.2/§7.4 裁剪 winlibs 解压树。用法: trim.sh mingw64|mingw32
set -u
T="$1"
case "$T" in
  mingw64) TR=x86_64-w64-mingw32 ;;
  mingw32) TR=i686-w64-mingw32 ;;
  *) echo "用法: trim.sh mingw64|mingw32" >&2; exit 2 ;;
esac
G="$T/libexec/gcc/$TR/14.2.0"

# Python3.9 相关（gdb 嵌入 Python 的整套载荷）
rm -f  "$T/bin/libpython3.9.dll"
rm -f  "$T/lib/libpython3.9.a" "$T/lib/libpython3.9.dll.a"
rm -rf "$T/lib/python3.9"
rm -rf "$T/share/gcc-14.2.0"          # libstdcxx pretty-printer
rm -rf "$T/share/gdb/python"          # gdb 自带 python 脚本

# 带 libpython3.9 导入的归档 gdb（§7.4 待无 Python 构建替换；gdbserver 无依赖保留）
rm -f  "$T/bin/gdb.exe"

# Fortran 前端与运行时
rm -f  "$G/f951.exe"
rm -f  "$T/bin/gfortran.exe" "$T/bin/$TR-gfortran.exe"
rm -f  "$T/bin/libgfortran-5.dll" "$T/bin/libquadmath-0.dll"
rm -f  "$T/lib/libgfortran.a" "$T/lib/libgfortran.dll.a" "$T/lib/libgfortran.spec"
rm -f  "$T/lib/libquadmath.a" "$T/lib/libquadmath.dll.a"
rm -f  "$T/$TR/14.2.0/libcaf_single.a"
rm -rf "$T/lib/gcc/$TR/14.2.0/finclude"

# Objective-C 前端（约 68MB）与 D 链接器
rm -f  "$G/cc1obj.exe" "$G/cc1objplus.exe" "$G/g++-mapper-server.exe"

# libssp
rm -f  "$T/bin/libssp-0.dll"
rm -f  "$T/lib/libssp.a" "$T/lib/libssp.dll.a" "$T/lib/libssp_nonshared.a"

# 附带工具与 LTO 转储
rm -f  "$T/bin/lto-dump.exe" "$T/bin/doxygen.exe" "$T/bin/cppcheck.exe" \
       "$T/bin/ctags.exe" "$T/bin/yasm.exe" "$T/bin/vsyasm.exe" "$T/bin/nasm.exe" \
       "$T/bin/jwasm.exe" "$T/bin/dos2unix.exe" "$T/bin/unix2dos.exe" \
       "$T/bin/pexports.exe" "$T/bin/gendef.exe" "$T/bin/ccache.exe"
rm -f  "$T/lib/libyasm.a"
rm -rf "$T/share/Cppcheck"

# clang 分析器包装（如存在）
rm -f  "$T/libexec/ccc-analyzer" "$T/libexec/c++-analyzer" \
       "$T/bin/intercept-build" "$T/bin/scan-build" "$T/bin/scan-build-py" "$T/bin/scan-view"

# UWP / OneCore apiset 导入库
rm -f  "$T/$TR/lib"/libonecore*.a "$T/$TR/lib"/libuwp*.a \
       "$T/$TR/lib"/libwindowsapp*.a "$T/$TR/lib"/libwindowscoreheadless*.a

# 本地化、文档、man、info
rm -rf "$T/share/locale" "$T/share/info" "$T/share/man" "$T/share/doc" "$T/man" "$T/locale"

echo "== $T 裁剪后 =="
du -sh "$T"
