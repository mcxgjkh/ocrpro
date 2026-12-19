param(
  [string]$Version = "1.18.1",
  [string]$OutputDir = "OCRProData/Runtime"
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $Root $OutputDir
New-Item -ItemType Directory -Force -Path $out | Out-Null
$name = "onnxruntime-win-x64-$Version"
$url = "https://github.com/microsoft/onnxruntime/releases/download/v$Version/$name.zip"
$zip = Join-Path $env:TEMP "$name.zip"
Write-Host "Downloading $url"
Invoke-WebRequest -Uri $url -OutFile $zip
$extract = Join-Path $env:TEMP $name
if (Test-Path $extract) { Remove-Item -Recurse -Force $extract }
Expand-Archive -Path $zip -DestinationPath $extract -Force
$dll = Join-Path $extract "$name\lib\onnxruntime.dll"
if (-not (Test-Path $dll)) { throw "onnxruntime.dll not found in archive" }
Copy-Item $dll (Join-Path $out "onnxruntime.dll") -Force
Write-Host "Runtime copied to $(Join-Path $out 'onnxruntime.dll')"
Write-Host "Set OCRPRO_ONNXRUNTIME_LIB to this path or copy it next to OCRPro.App.exe."
