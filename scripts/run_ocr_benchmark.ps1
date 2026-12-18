$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Bin = Join-Path $Root "build\Release\ocrpro_bench.exe"
if (-not (Test-Path $Bin)) { throw "ocrpro_bench.exe not built; run build_engine.ps1 first" }
& $Bin --testdata (Join-Path $Root "testdata") --out (Join-Path $Root "benchmarks\results\bench_latest.json")
