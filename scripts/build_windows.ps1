param([string]$Configuration = "Release", [string]$Platform = "x64")
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
cmake -S $Root -B "$Root\build" -A $Platform
cmake --build "$Root\build" --config $Configuration
$env:OCRPRO_LIBRARY_PATH = "$Root\build\$Configuration\ocrpro.dll"
dotnet build "$Root\apps\windows\src\OCRPro.App\OCRPro.App.csproj" -c $Configuration -p:Platform=$Platform
Write-Host "Windows build finished."
