#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/ocrpro_bench"
if [ ! -x "$BIN" ]; then
  echo "ocrpro_bench not built; run scripts/build_engine.sh first" >&2
  exit 1
fi
"$BIN" --testdata "$ROOT/testdata" --out "$ROOT/benchmarks/results/bench_latest.json" "$@"
