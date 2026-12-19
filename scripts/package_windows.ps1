# Package the Windows app for distribution (plan P8).
#
#   powershell -ExecutionPolicy Bypass -File scripts\package_windows.ps1 -Configuration Release
#
# Produces a zip with the WinUI app, the native library, the ONNX Runtime DLL (when
# present under OCRProData\Runtime) and the model registry. Models themselves are NOT
# bundled: the app downloads and verifies them on demand.

param(
  [string]$Configuration = "Release",
  [string]$OutDir = "dist"
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

Write-Host "== build native core + shared library"
& cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=$Configuration
& cmake --build build

Write-Host "== build WinUI app"
& dotnet publish apps/windows/src/OCRPro.App/OCRPro.App.csproj -c $Configuration -r win-x64 --self-contained false -o "$OutDir/app"

Write-Host "== collect runtime files"
$runtime = Join-Path $root "OCRProData/Runtime/onnxruntime.dll"
if (Test-Path $runtime) {
  Copy-Item $runtime "$OutDir/app/" -Force
} else {
  Write-Warning "onnxruntime.dll not found in OCRProData/Runtime; the app will ask the user to install it."
}
Copy-Item "ml/models/model_registry.json" "$OutDir/app/" -Force

$zip = Join-Path $root "$OutDir/OCRPro-win-x64.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$OutDir/app/*" -DestinationPath $zip
Write-Host "wrote $zip"
Write-Host "NOTE: an MSIX/installer package and code signing must be produced on a Windows"
Write-Host "      machine with a signing certificate; this script only creates a portable zip."
