#!/usr/bin/env bash
set -euo pipefail
VERSION="${1:-1.18.1}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/OCRProData/Runtime"
mkdir -p "$OUT"
uname_s="$(uname -s)"
if [ "$uname_s" = "Darwin" ]; then
  PKG="onnxruntime-osx-universal2-$VERSION"
elif [ "$uname_s" = "Linux" ]; then
  PKG="onnxruntime-linux-x64-$VERSION"
else
  echo "Unsupported platform; on Windows use scripts/fetch_onnxruntime.ps1" >&2; exit 1
fi
URL="https://github.com/microsoft/onnxruntime/releases/download/v$VERSION/$PKG.tgz"
TMP="$(mktemp -d)"
curl -fL "$URL" -o "$TMP/ort.tgz"
tar -xzf "$TMP/ort.tgz" -C "$TMP"
LIB="$TMP/$PKG/lib/libonnxruntime.so"
[ -f "$LIB" ] || LIB="$TMP/$PKG/lib/libonnxruntime.dylib"
[ -f "$LIB" ] || { echo "runtime library not found" >&2; exit 1; }
cp "$LIB" "$OUT/"
echo "Runtime copied to $OUT/$(basename "$LIB")"
