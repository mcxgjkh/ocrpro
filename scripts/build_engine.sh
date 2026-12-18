#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_TYPE="${1:-Release}"
cmake -S "$ROOT" -B "$ROOT/build" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DOCRPRO_BUILD_TESTS=ON -DOCRPRO_BUILD_SHARED=ON
cmake --build "$ROOT/build"
echo "Engine built in $ROOT/build"
