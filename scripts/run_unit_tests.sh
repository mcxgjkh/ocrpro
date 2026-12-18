#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ctest --test-dir "$ROOT/build" --output-on-failure
python3 -m unittest discover -s "$ROOT/tools/tests" -v
