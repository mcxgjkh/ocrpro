$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
cmake --build "$Root\build" --config Release
$env:OCRPRO_LIBRARY_PATH = "$Root\build\Release\ocrpro.dll"
dotnet run --project "$Root\apps\windows\tests\OCRPro.Core.Tests\OCRPro.Core.Tests.csproj"
