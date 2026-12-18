$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Push-Location "$Root\apps\android"
try {
    if (Test-Path ".\gradlew.bat") { .\gradlew.bat assembleDebug } else { gradle assembleDebug }
    Write-Host "APK output: apps/android/app/build/outputs/apk/debug/"
} finally { Pop-Location }
