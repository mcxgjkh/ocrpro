# Windows GPU/CPU benchmark for OCR Pro (plan task 5).
# Run on a real Windows machine with the target GPU; the script records hardware,
# driver/runtime versions, model and image hashes, timings, peak working set /
# private bytes / CPU time, NVIDIA memory+utilisation peaks, the engine actually
# used (engine_info) and stderr tails for every provider x batch combination.
#
# Example (CPU + CUDA + DirectML, batch 1 and 8, strict no-fallback mode):
#   powershell -ExecutionPolicy Bypass -File scripts\run_windows_benchmark.ps1 `
#     -Cli build\Release\ocrpro_cli.exe -Det <det.onnx> -Rec <rec.onnx> `
#     -Images <page1.png> <page2.png> -Providers cpu,cuda,dml -BatchSizes 1,8 `
#     -Strict -Out benchmarks\results\windows_gpu.json
#
# DirectML needs a DirectML.dll >= 1.13 (1.15.4 verified) next to the executable;
# the script records both the app-local and the Windows inbox version.
#
# No GPU present: the script still runs (probes report unavailable providers and
# the runs record the real CPU fallback / failure). Never invent GPU data.

#requires -Version 5.1

param(
  [Parameter(Mandatory = $true)][string]$Cli,
  [Parameter(Mandatory = $true)][string]$Det,
  [Parameter(Mandatory = $true)][string]$Rec,
  [Parameter(Mandatory = $true)][string[]]$Images,
  [string[]]$Providers = @('cpu'),
  [int[]]$BatchSizes = @(1, 8),
  [int]$PageThreads = 1,
  [switch]$Strict,
  [string]$Out = "benchmarks\results\windows_gpu.json",
  [int]$SampleIntervalMs = 100
)

$ErrorActionPreference = 'Stop'

function Get-FileSha256 {
  param([string]$Path)
  if (-not $Path -or -not (Test-Path -LiteralPath $Path)) { return $null }
  $sha = [System.Security.Cryptography.SHA256]::Create()
  try {
    $full = (Resolve-Path -LiteralPath $Path).Path
    $stream = [System.IO.File]::OpenRead($full)
    try {
      return ([System.BitConverter]::ToString($sha.ComputeHash($stream)) -replace '-', '').ToLowerInvariant()
    } finally { $stream.Dispose() }
  } finally { $sha.Dispose() }
}

function Get-FileVersionString {
  param([string]$Path)
  if (-not $Path -or -not (Test-Path -LiteralPath $Path)) { return $null }
  try {
    $vi = (Get-Item -LiteralPath $Path).VersionInfo
    if ($vi.FileVersion) { return $vi.FileVersion }
    if ($vi.ProductVersion) { return $vi.ProductVersion }
  } catch {}
  return $null
}

function Get-NvidiaGpus {
  $list = @()
  if (-not (Get-Command nvidia-smi -ErrorAction SilentlyContinue)) { return $list }
  try {
    $lines = & nvidia-smi --query-gpu=index,name,driver_version,memory.total,memory.free --format=csv,noheader,nounits 2>$null
    foreach ($line in @($lines)) {
      $parts = "$line" -split ',\s*'
      if ($parts.Count -ge 5) {
        $list += [ordered]@{
          index = [int]$parts[0]
          name = $parts[1]
          driver_version = $parts[2]
          memory_total_mb = [int]$parts[3]
          memory_free_mb = [int]$parts[4]
        }
      }
    }
  } catch {}
  return $list
}

function Get-HardwareInfo {
  $os = Get-CimInstance Win32_OperatingSystem
  $cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
  $gpus = @(Get-CimInstance Win32_VideoController | ForEach-Object {
    # Win32_VideoController.AdapterRAM is 32-bit and overflows for >4 GB cards;
    # prefer nvidia_smi[].memory_total_mb whenever it is available.
    $adapterMb = $null
    if ($_.AdapterRAM) { $adapterMb = [math]::Round($_.AdapterRAM / 1MB, 0) }
    [ordered]@{
      name = $_.Name
      driver_version = $_.DriverVersion
      adapter_ram_mb = $adapterMb
    }
  })
  return [ordered]@{
    os = $os.Caption
    os_version = $os.Version
    cpu = $cpu.Name
    physical_cores = $cpu.NumberOfCores
    logical_cores = $cpu.NumberOfLogicalProcessors
    total_memory_mb = [math]::Round($os.TotalVisibleMemorySize / 1024, 0)
    gpus = $gpus
    nvidia_smi = @(Get-NvidiaGpus)
  }
}

function Get-SoftwareInfo {
  $exeDir = Split-Path -Parent (Resolve-Path -LiteralPath $Cli).Path
  $ortCandidates = @()
  if ($env:OCRPRO_ONNXRUNTIME_LIB) { $ortCandidates += $env:OCRPRO_ONNXRUNTIME_LIB }
  $ortCandidates += (Join-Path $exeDir 'onnxruntime.dll')
  $ortCandidates += (Join-Path $exeDir 'OCRProData\Runtime\onnxruntime.dll')
  $ort = $null
  foreach ($candidate in $ortCandidates) {
    if (Test-Path -LiteralPath $candidate) {
      $ort = [ordered]@{
        path = $candidate
        version = Get-FileVersionString $candidate
        sha256 = Get-FileSha256 $candidate
      }
      break
    }
  }
  $dmlLocal = Join-Path $exeDir 'DirectML.dll'
  $dmlSystem = Join-Path $env:SystemRoot 'System32\DirectML.dll'
  $dmlLocalPath = $null
  if (Test-Path -LiteralPath $dmlLocal) { $dmlLocalPath = $dmlLocal }
  # Which file the process will actually load: app-local wins over the inbox copy.
  $dmlEffective = Get-FileVersionString $dmlSystem
  if ($dmlLocalPath) { $dmlEffective = Get-FileVersionString $dmlLocal }
  $dml = [ordered]@{
    app_local_path = $dmlLocalPath
    app_local_version = Get-FileVersionString $dmlLocal
    system_version = Get-FileVersionString $dmlSystem
    effective_version = $dmlEffective
  }
  $nvcc = $null
  if (Get-Command nvcc -ErrorAction SilentlyContinue) {
    try { $nvcc = ((& nvcc --version 2>&1 | Select-Object -First 4) -join ' ').Trim() } catch {}
  }
  return [ordered]@{
    onnxruntime = $ort
    directml = $dml
    cuda_toolkit = $nvcc
    nvcuda_dll_version = Get-FileVersionString (Join-Path $env:SystemRoot 'System32\nvcuda.dll')
    powershell = $PSVersionTable.PSVersion.ToString()
  }
}

function Get-ModelInfo {
  param([string]$Path)
  $bytes = $null
  if (Test-Path -LiteralPath $Path) { $bytes = (Get-Item -LiteralPath $Path).Length }
  return [ordered]@{
    path = $Path
    bytes = $bytes
    sha256 = Get-FileSha256 $Path
  }
}

function Invoke-BenchmarkRun {
  param([string]$Provider, [int]$Batch)

  $tmpBase = Join-Path ([System.IO.Path]::GetTempPath()) ("ocrpro_bench_" + [guid]::NewGuid().ToString('N'))
  $outJson = "$tmpBase.json"
  $stdoutLog = "$tmpBase.out.log"
  $stderrLog = "$tmpBase.err.log"
  $argList = @('recognize', $outJson, '--det', $Det, '--rec', $Rec, '--provider', $Provider,
               '--batch-size', "$Batch", '--page-threads', "$PageThreads", '--title', 'bench')
  if ($Strict) { $argList += '--no-cpu-fallback' }
  $argList += $Images

  $hasNvidiaSmi = (Get-Command nvidia-smi -ErrorAction SilentlyContinue) -ne $null
  $peakWorkingSet = [int64]0
  $peakPrivate = [int64]0
  $peakVram = $null
  $peakGpuUtil = $null
  $cpuSeconds = 0.0
  $nextGpuSample = 0

  $sw = [System.Diagnostics.Stopwatch]::StartNew()
  $proc = Start-Process -FilePath $Cli -ArgumentList $argList -NoNewWindow -PassThru `
    -RedirectStandardOutput $stdoutLog -RedirectStandardError $stderrLog
  do {
    try {
      $proc.Refresh()
      if ($proc.WorkingSet64 -gt $peakWorkingSet) { $peakWorkingSet = $proc.WorkingSet64 }
      if ($proc.PrivateMemorySize64 -gt $peakPrivate) { $peakPrivate = $proc.PrivateMemorySize64 }
      $t = $proc.TotalProcessorTime.TotalSeconds
      if ($t -gt $cpuSeconds) { $cpuSeconds = $t }
    } catch {}
    if ($hasNvidiaSmi -and $sw.ElapsedMilliseconds -ge $nextGpuSample) {
      $nextGpuSample = $sw.ElapsedMilliseconds + [math]::Max(50, $SampleIntervalMs)
      try {
        $line = (& nvidia-smi --query-gpu=memory.used,utilization.gpu --format=csv,noheader,nounits 2>$null | Select-Object -First 1)
        if ($line) {
          $parts = "$line" -split ',\s*'
          if ($parts.Count -ge 2) {
            $mem = [double]$parts[0]
            $util = [double]$parts[1]
            if ($null -eq $peakVram -or $mem -gt $peakVram) { $peakVram = $mem }
            if ($null -eq $peakGpuUtil -or $util -gt $peakGpuUtil) { $peakGpuUtil = $util }
          }
        }
      } catch {}
    }
    if ($proc.HasExited) { break }
    Start-Sleep -Milliseconds $SampleIntervalMs
  } while ($true)
  $proc.WaitForExit()
  $sw.Stop()

  $nodes = 0; $pages = 0; $engine = $null; $odmVersion = $null
  if (Test-Path -LiteralPath $outJson) {
    try {
      $doc = Get-Content -LiteralPath $outJson -Raw -Encoding UTF8 | ConvertFrom-Json
      $odmVersion = $doc.odm_version
      if ($doc.pages) {
        foreach ($pg in @($doc.pages)) {
          $pages += 1
          if ($pg.ocr_results) { $nodes += @($pg.ocr_results).Count }
        }
      }
      $engine = $doc.engine_info
    } catch {}
  }
  $stdoutTail = ""
  if (Test-Path -LiteralPath $stdoutLog) { $stdoutTail = (Get-Content -LiteralPath $stdoutLog -Raw -ErrorAction SilentlyContinue) }
  $stderrTail = ""
  if (Test-Path -LiteralPath $stderrLog) { $stderrTail = (Get-Content -LiteralPath $stderrLog -Raw -ErrorAction SilentlyContinue) }
  if ($stdoutTail -and $stdoutTail.Length -gt 600) { $stdoutTail = $stdoutTail.Substring($stdoutTail.Length - 600) }
  if ($stderrTail -and $stderrTail.Length -gt 1200) { $stderrTail = $stderrTail.Substring($stderrTail.Length - 1200) }
  Remove-Item -LiteralPath $outJson, $stdoutLog, $stderrLog -ErrorAction SilentlyContinue

  $providerActual = $null; $backend = $null; $detId = $null; $recId = $null; $fallback = $null
  if ($engine) {
    $providerActual = $engine.provider
    $backend = $engine.backend
    $detId = $engine.detector_id
    $recId = $engine.recognizer_id
    $fallback = $engine.fallback_reason
  }
  $seconds = [math]::Round($sw.Elapsed.TotalSeconds, 3)
  return [ordered]@{
    provider_requested = $Provider
    provider_actual = $providerActual
    recognition_backend = $backend
    detector_id = $detId
    recognizer_id = $recId
    fallback_reason = $fallback
    strict = [bool]$Strict
    batch_size = $Batch
    page_threads = $PageThreads
    exit_code = $proc.ExitCode
    seconds = $seconds
    seconds_per_page = [math]::Round($seconds / [math]::Max(1, $Images.Count), 3)
    pages = $pages
    nodes = $nodes
    odm_version = $odmVersion
    peak_working_set_mb = [math]::Round($peakWorkingSet / 1MB, 1)
    peak_private_mb = [math]::Round($peakPrivate / 1MB, 1)
    cpu_time_s = [math]::Round($cpuSeconds, 2)
    # Whole-device nvidia-smi values; WDDM hides DirectML GPU memory (stays flat).
    peak_gpu_memory_used_mb = $peakVram
    peak_gpu_utilization_pct = $peakGpuUtil
    stdout_tail = $stdoutTail
    stderr_tail = $stderrTail
  }
}

$results = [ordered]@{}
$results.generated_at = (Get-Date).ToString('o')
$results.script = 'scripts/run_windows_benchmark.ps1'
$results.host = $env:COMPUTERNAME
$results.hardware = Get-HardwareInfo
$results.software = Get-SoftwareInfo
$results.model = [ordered]@{
  det = Get-ModelInfo $Det
  rec = Get-ModelInfo $Rec
}
$imagesInfo = @()
foreach ($img in $Images) {
  $imgBytes = $null
  if (Test-Path -LiteralPath $img) { $imgBytes = (Get-Item -LiteralPath $img).Length }
  $imagesInfo += [ordered]@{
    path = $img
    bytes = $imgBytes
    sha256 = Get-FileSha256 $img
  }
}
$results.dataset = [ordered]@{
  image_count = $Images.Count
  images = $imagesInfo
}

$probesText = ""
$probesExit = $null
try {
  $probesText = (& $Cli backends 2>&1 | Out-String).Trim()
  $probesExit = $LASTEXITCODE
} catch {
  $probesText = "backends probe failed: $($_.Exception.Message)"
}
$results.probes = [ordered]@{
  backends = $probesText
  backends_exit_code = $probesExit
}
$runList = @()
foreach ($provider in $Providers) {
  foreach ($batch in $BatchSizes) {
    Write-Host "running provider=$provider batch=$batch strict=$([bool]$Strict) ..."
    $run = Invoke-BenchmarkRun -Provider $provider -Batch $batch
    $line = "  -> exit={0} provider_actual={1} {2}s nodes={3} peak_ws={4}MB" -f $run.exit_code, $run.provider_actual, $run.seconds, $run.nodes, $run.peak_working_set_mb
    Write-Host $line
    $runList += $run
  }
}
$results.runs = $runList

$outDir = Split-Path -Parent $Out
if ($outDir) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }
$results | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 -LiteralPath $Out
Write-Host "wrote $Out"
