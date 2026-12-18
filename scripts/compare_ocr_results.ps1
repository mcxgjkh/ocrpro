param([Parameter(Mandatory=$true)][string]$Baseline, [Parameter(Mandatory=$true)][string]$Candidate)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
python "$Root\tools\compare_results.py" $Baseline $Candidate
if ($LASTEXITCODE -ne 0) { throw "regression detected" }
