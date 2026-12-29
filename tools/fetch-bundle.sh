#!/bin/bash
# 0096：从 toolchains.lock.json 拉取工具链载荷归档 → 解压 → 裁剪 → 打包。
# 用法：tools/fetch-bundle.sh [mingw64|mingw32|all] [输出目录，默认 ~/fangcun-payload/out]
# 前置：macOS 需 bsdtar（系统自带）；网络可达 GitHub releases。
# 产出：裁剪后载荷 zip（文件名见 lock.json），供 tools/package_win_full.sh 组装完整版。
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$PWD"
LOCK="$REPO/tools/toolchains.lock.json"
TRIM="$REPO/tools/trim.sh"
OUT_DIR="${2:-$HOME/fangcun-payload/out}"
CACHE_DIR="${CACHE_DIR:-$HOME/fangcun-payload/cache}"

# 参数校验
BUNDLE="${1:-}"
if [ -z "$BUNDLE" ]; then
  echo "用法: tools/fetch-bundle.sh [mingw64|mingw32|all] [输出目录]" >&2
  exit 2
fi

# 从 lock.json 提取归档信息
get_field() {
  python3 -c "
import json, sys
lock = json.load(open('$LOCK'))
for b in lock['bundles']:
    if '$BUNDLE' == 'all' or b['id'] == '$BUNDLE':
        print(b['$1'], end='')
        break
"
}

fetch_one() {
  local BID="$1"
  local NAME ARCHIVE SHA URL DIR ZIP_NAME
  NAME="$(get_field id | head -1)"
  ARCHIVE="$(get_field archive_name | head -1)"
  SHA="$(get_field sha256 | head -1)"
  URL="$(get_field download_url | head -1)"
  DIR="$(get_field extracted_dir | head -1)"
  ZIP_NAME="$(get_field zip_name | head -1)"

  if [ -z "$ARCHIVE" ] || [ -z "$SHA" ]; then
    echo "[$BID] lock.json 中未找到归档信息" >&2
    return 1
  fi

  local ARCHIVE_PATH="$CACHE_DIR/$ARCHIVE"
  local WORK_DIR="$CACHE_DIR/work-$BID"
  local OUT_ZIP="$OUT_DIR/$ZIP_NAME"

  echo "[$BID] 下载 $ARCHIVE"
  mkdir -p "$CACHE_DIR" "$OUT_DIR"
  if [ ! -f "$ARCHIVE_PATH" ]; then
    curl -fSL -o "$ARCHIVE_PATH" "$URL"
  else
    echo "[$BID] 归档已存在，跳过下载"
  fi

  echo "[$BID] 校验 SHA-256"
  local ACTUAL_SHA
  ACTUAL_SHA="$(shasum -a 256 "$ARCHIVE_PATH" | cut -d' ' -f1)"
  if [ "$ACTUAL_SHA" != "$SHA" ]; then
    echo "[$BID] SHA-256 不匹配：期望 $SHA，实际 $ACTUAL_SHA" >&2
    return 1
  fi
  echo "[$BID] SHA-256 校验通过"

  echo "[$BID] 解压 → $WORK_DIR"
  rm -rf "$WORK_DIR"
  mkdir -p "$WORK_DIR"
  bsdtar -xf "$ARCHIVE_PATH" -C "$WORK_DIR"

  echo "[$BID] 裁剪"
  bash "$TRIM" "$DIR" 2>/dev/null || true
  # trim.sh 期望在解压根目录执行；adjust path
  ( cd "$WORK_DIR" && bash "$REPO/tools/trim.sh" "$DIR" )

  echo "[$BID] 打包 → $OUT_ZIP"
  rm -f "$OUT_ZIP"
  ( cd "$WORK_DIR" && zip -r -q -X9 "$OUT_ZIP" "$DIR" )
  echo "[$BID] 完成 → $OUT_ZIP（$(du -h "$OUT_ZIP" | cut -f1)）"
}

for BID in $([ "$BUNDLE" = "all" ] && echo "mingw64 mingw32" || echo "$BUNDLE"); do
  fetch_one "$BID"
done
