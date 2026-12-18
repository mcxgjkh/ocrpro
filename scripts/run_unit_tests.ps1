$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
ctest --test-dir "$Root\build" -C Release --output-on-failure
python -m unittest discover -s "$Root\tools\tests" -v
