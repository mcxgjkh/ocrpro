param([string]$Configuration = "Release")
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
cmake -S $Root -B "$Root\build"
cmake --build "$Root\build" --config $Configuration
