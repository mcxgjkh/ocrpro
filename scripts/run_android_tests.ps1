$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Push-Location "$Root\apps\android"
try { gradle testDebugUnitTest } finally { Pop-Location }
