#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LIB="${OCRPRO_LIBRARY_PATH:-$ROOT/build/libocrpro.so}"
if [ ! -f "$LIB" ]; then
  echo "Missing $LIB; run scripts/build_engine.sh first" >&2
  exit 1
fi
OCRPRO_LIBRARY_PATH="$LIB" dotnet run --project "$ROOT/apps/windows/tests/OCRPro.Core.Tests/OCRPro.Core.Tests.csproj"
