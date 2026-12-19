# Windows GPU/CPU benchmark for OCR Pro (plan 6.5).
# Run on a real Windows machine with the target GPU; it records hardware, driver and
# runtime facts together with timings so results are comparable across machines.
#
#   powershell -ExecutionPolicy Bypass -File scripts\run_windows_benchmark.ps1 `
#     -Cli build\Release\ocrpro_cli.exe -Det <det.onnx> -Rec <rec.onnx> `
#     -Images <page1.png> <page2.png> -Providers cpu,cuda,tensorrt,dml -Out benchmarks\results\windows_gpu.json

param(
  [Parameter(Mandatory=$true)][string]$Cli,
  [Parameter(Mandatory=$true)][string]$Det,
  [Parameter(Mandatory=$true)][string]$Rec,
  [Parameter(Mandatory=$true)][string[]]$Images,
  [string[]]$Providers = @('cpu'),
  [int[]]$BatchSizes = @(1, 8),
  [string]$Out = "benchmarks\results\windows_gpu.json"
)

$ErrorActionPreference = 'Stop'

function Get-HardwareInfo {
  $cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name
  $gpus = @(Get-CimInstance Win32_VideoController | ForEach-Object {
    [ordered]@{ name = $_.Name; driver = $_.DriverVersion; vram_gb = [math]::Round($_.AdapterRAM / 1GB, 1) }
  })
  $nvidia = $null
  if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) {
    $nvidia = (& nvidia-smi --query-gpu=name,driver_version,memory.total --format=csv,noheader) -join '; '
  }
  $cuda = $null
  if (Get-Command nvcc -ErrorAction SilentlyContinue) { $cuda = (& nvcc --version | Select-String 'release') -join '' }
  [ordered]@{
    os = (Get-CimInstance Win32_OperatingSystem).Caption
    cpu = $cpu
    logical_cores = $env:NUMBER_OF_PROCESSORS
    gpus = $gpus
    nvidia_smi = $nvidia
    cuda = $cuda
  }
}

$results = [ordered]@{ hardware = Get-HardwareInfo; runs = @() }
foreach ($provider in $Providers) {
  foreach ($batch in $BatchSizes) {
    $outJson = [System.IO.Path]::GetTempFileName()
    $args = @('recognize', $outJson, '--det', $Det, '--rec', $Rec, '--provider', $provider,
              '--batch-size', "$batch", '--title', 'bench') + $Images
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $proc = Start-Process -FilePath $Cli -ArgumentList $args -NoNewWindow -PassThru -Wait
    $sw.Stop()
    $nodes = 0; $engine = $null
    if (Test-Path $outJson) {
      $doc = Get-Content $outJson -Raw | ConvertFrom-Json
      foreach ($p in $doc.pages) { $nodes += $p.ocr_results.Count }
      $engine = $doc.engine_info
    }
    $results.runs += [ordered]@{
      provider_requested = $provider
      batch_size = $batch
      exit_code = $proc.ExitCode
      seconds = [math]::Round($sw.Elapsed.TotalSeconds, 2)
      seconds_per_page = [math]::Round($sw.Elapsed.TotalSeconds / $Images.Count, 2)
      nodes = $nodes
      engine_info = $engine
    }
    Remove-Item $outJson -ErrorAction SilentlyContinue
  }
}

New-Item -ItemType Directory -Force -Path (Split-Path $Out) | Out-Null
$results | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 $Out
Write-Host "wrote $Out"
