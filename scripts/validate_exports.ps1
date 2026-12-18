param([string]$Docx, [string]$Pdf, [switch]$Fidelity, [string[]]$Expect)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$argsList = @()
if ($Docx) { $argsList += @("--docx", $Docx) }
if ($Pdf) { $argsList += @("--pdf", $Pdf) }
if ($Fidelity) { $argsList += "--fidelity" }
foreach ($e in $Expect) { $argsList += @("--expect", $e) }
python "$Root\tools\validate_exports.py" @argsList
if ($LASTEXITCODE -ne 0) { throw "export validation failed" }
