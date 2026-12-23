param(
    [string]$AppDir = $PSScriptRoot,
    [string[]]$Images = @(),
    [string]$Pdf = "",
    [string]$OutDir = "",
    [switch]$NoGui,
    [switch]$Interactive
)
$ErrorActionPreference = "Continue"
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
if (-not $OutDir) {
    $OutDir = Join-Path ([Environment]::GetFolderPath("Desktop")) "OCRPro-Windows-验收-$stamp"
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$log = New-Object System.Collections.ArrayList
function Note([string]$m) { [void]$log.Add($m); Write-Host $m }
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

$exe = Join-Path $AppDir "OCRPro.App.exe"
if (-not (Test-Path $exe)) { Write-Host "未找到 $exe，请用 -AppDir 指到解压后的 OCRPro-Windows-x64 目录"; exit 1 }

# ---------- 1) environment ----------
$envLines = @()
$envLines += "timestamp: $(Get-Date -Format o)"
$envLines += "ps_version: $($PSVersionTable.PSVersion)"
$os = Get-CimInstance Win32_OperatingSystem
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$envLines += "os: $($os.Caption) $($os.Version) build $($os.BuildNumber)"
$envLines += "cpu: $($cpu.Name) / $($cpu.NumberOfCores)C$($cpu.NumberOfLogicalProcessors)T"
$envLines += "memory_gb: $([math]::Round($os.TotalVisibleMemorySize/1MB,1))"
$envLines += "exe: $exe"
$envLines += "file_version: $((Get-Item $exe).VersionInfo.FileVersion)"
$envLines += "app_dir_files: $((Get-ChildItem $AppDir -File | Measure-Object).Count) files, $((Get-ChildItem $AppDir -Directory | Measure-Object).Count) dirs"
$envLines | Set-Content (Join-Path $OutDir "environment.txt") -Encoding UTF8

# ---------- 2) important files & model hashes ----------
$files = @("OCRPro.App.exe","ocrpro.dll","libz.dll","onnxruntime.dll","vcruntime140.dll","msvcp140.dll","Microsoft.WindowsAppRuntime.dll","README.txt","windows_acceptance.ps1")
$fileLines = @()
foreach ($f in $files) {
    $p = Join-Path $AppDir $f
    $fileLines += "{0}: {1}" -f $f, (Test-Path $p)
}
$models = @(
    "Assets\BundledModels\General\ppocrv6-tiny-onnx\3.10.0\PP-OCRv6_det_tiny.onnx",
    "Assets\BundledModels\General\ppocrv6-tiny-onnx\3.10.0\PP-OCRv6_rec_tiny.onnx",
    "Assets\BundledModels\Custom\stage4-hwdb2all-svtrlite\0.2.1\rec.onnx",
    "Assets\BundledModels\Custom\stage4-hwdb2all-svtrlite\0.2.1\rec.onnx.data",
    "Assets\BundledModels\Custom\stage5-iam-en-svtrlite\0.1.0\rec.onnx",
    "Assets\BundledModels\Custom\stage5-iam-en-svtrlite\0.1.0\rec.onnx.data"
)
foreach ($m in $models) {
    $p = Join-Path $AppDir $m
    if (Test-Path $p) {
        $fileLines += "{0}: OK sha256={1}" -f $m, (Get-FileHash $p -Algorithm SHA256).Hash.ToLower()
    } else {
        $fileLines += "{0}: MISSING" -f $m
    }
}
$fileLines | Set-Content (Join-Path $OutDir "files.txt") -Encoding UTF8

# ---------- 3) test images (generated if not provided) ----------
$imgDir = Join-Path $OutDir "test_images"
New-Item -ItemType Directory -Force -Path $imgDir | Out-Null
if ($Images.Count -eq 0) {
    $zh = Join-Path $imgDir "zh_sample.png"
    $bmp = New-Object System.Drawing.Bitmap 1100, 160
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::White)
    $font = New-Object System.Drawing.Font("Microsoft YaHei", 30)
    $g.DrawString("我今天学习中文手写识别 2026", $font, [System.Drawing.Brushes]::Black, 20, 40)
    $g.Dispose(); $bmp.Save($zh, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    $en = Join-Path $imgDir "en_sample.png"
    $bmp2 = New-Object System.Drawing.Bitmap 1100, 160
    $g2 = [System.Drawing.Graphics]::FromImage($bmp2)
    $g2.Clear([System.Drawing.Color]::White)
    $font2 = New-Object System.Drawing.Font("Arial", 30)
    $g2.DrawString("Hello handwriting recognition 2026", $font2, [System.Drawing.Brushes]::Black, 20, 40)
    $g2.Dispose(); $bmp2.Save($en, [System.Drawing.Imaging.ImageFormat]::Png); $bmp2.Dispose()
    $Images = @($zh, $en)
    Note "已生成测试图片: $zh, $en（也可用 -Images 指定自己的手写图）"
}

# ---------- 4) headless self-test ----------
$selfOut = Join-Path $OutDir "self_test.json"
$quoted = @()
$quoted += "--self-test"
$quoted += ('"' + $selfOut + '"')
foreach ($imgPath in $Images) { $quoted += ('"' + $imgPath + '"') }
if ($Pdf -and (Test-Path $Pdf)) { $quoted += "--pdf"; $quoted += ('"' + $Pdf + '"') }
$argString = $quoted -join " "
Note ("运行自检: " + $exe + " " + $argString)
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $exe
$psi.Arguments = $argString
$psi.UseShellExecute = $false
$proc = [System.Diagnostics.Process]::Start($psi)
$proc.WaitForExit()
"self_test_exit_code: " + $proc.ExitCode | Add-Content (Join-Path $OutDir "environment.txt") -Encoding UTF8
if (-not (Test-Path $selfOut)) {
    $fallback = Join-Path $AppDir "self_test_result.json"
    if (Test-Path $fallback) { Copy-Item $fallback $selfOut -Force; Remove-Item $fallback -Force -ErrorAction SilentlyContinue }
}
if (Test-Path $selfOut) { Note "自检完成: $selfOut" } else { Note "自检未产出结果文件" }

# ---------- 5) GUI smoke (optional) ----------
if (-not $NoGui) {
    $shotDir = Join-Path $OutDir "screenshots"
    New-Item -ItemType Directory -Force -Path $shotDir | Out-Null
    $gui = Start-Process -FilePath $exe -PassThru
    $windowSeen = $false
    for ($w = 0; $w -lt 20; $w++) {
        Start-Sleep -Milliseconds 500
        if ($gui.MainWindowHandle -ne 0) { $windowSeen = $true; break }
        $gui.Refresh()
    }
    "gui_window_detected: $windowSeen" | Add-Content (Join-Path $OutDir "environment.txt") -Encoding UTF8
    Start-Sleep -Seconds 3
    try {
        $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
        $g.Dispose()
        $bmp.Save((Join-Path $shotDir "01_startup.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
    } catch { Note "截图失败: $($_.Exception.Message)" }
    if ($Interactive) {
        Write-Host ""
        Write-Host "请按 STAGE7_DEVICE_GUIDE.md 的 W2 清单操作应用（导入图片/PDF、模型、总览、设置、导出）。"
        Read-Host "操作完成后回到这里按 Enter 收集数据" | Out-Null
    }
    try {
        $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
        $g.Dispose()
        $bmp.Save((Join-Path $shotDir "02_after.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
    } catch { }
}

# ---------- 6) app data & crash log ----------
$dataRoot = Join-Path $env:LOCALAPPDATA "OCRProData"
if (Test-Path $dataRoot) {
    Get-ChildItem $dataRoot -Recurse -File | Select-Object FullName, Length, LastWriteTime |
        Format-Table -AutoSize | Out-String | Set-Content (Join-Path $OutDir "appdata_files.txt") -Encoding UTF8
}
$crash = Join-Path $env:LOCALAPPDATA "OCRPro\logs\crash.log"
if (Test-Path $crash) { Copy-Item $crash (Join-Path $OutDir "crash.log") -Force }
$log | Set-Content (Join-Path $OutDir "script_log.txt") -Encoding UTF8

# ---------- 6b) stage-7 report ----------
$lines = New-Object System.Collections.ArrayList
[void]$lines.Add('# OCR Pro Windows 验收报告（自动采集）')
[void]$lines.Add('')
[void]$lines.Add('采集时间: ' + (Get-Date -Format o))
[void]$lines.Add('')
[void]$lines.Add('## 自动项结果')
[void]$lines.Add('')
if (Test-Path $selfOut) {
    $st = Get-Content $selfOut -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($prop in $st.dlls.PSObject.Properties) {
        $res = 'MISSING / FAIL'
        if ($prop.Value -eq $true) { $res = 'PASS' }
        [void]$lines.Add('- 依赖 ' + $prop.Name + ': ' + $res)
    }
    [void]$lines.Add('- native version: ' + [string]$st.native_version)
    [void]$lines.Add('- 通用模型可用: ' + [string]$st.models.general.found + ' (' + [string]$st.models.general.source + ')')
    foreach ($m in $st.models.handwriting.PSObject.Properties) {
        [void]$lines.Add('- 自研 ' + $m.Name + ' 模型: found=' + [string]$m.Value.found + ' rec_sha_ok=' + [string]$m.Value.rec_sha256_ok + ' data_sha_ok=' + [string]$m.Value.data_sha256_ok)
    }
    foreach ($img in $st.ocr) {
        foreach ($mode in $img.modes.PSObject.Properties) {
            $status = 'FAIL'
            if ($mode.Value.ok -eq $true) { $status = 'PASS' }
            $err = ''
            if ($mode.Value.error) { $err = [string]$mode.Value.error }
            [void]$lines.Add('- OCR ' + [string]$img.file + ' [' + $mode.Name + ']: ' + $status + ' ' + [string]$mode.Value.elapsed_ms + 'ms nodes=' + [string]$mode.Value.nodes + ' ' + $err)
        }
    }
    if ($st.pdf -and $st.pdf.tested -eq $true) {
        [void]$lines.Add('- PDF 文字层: ok=' + [string]$st.pdf.ok + ' has_text_layer=' + [string]$st.pdf.has_text_layer + ' len=' + [string]$st.pdf.text_length + ' ' + [string]$st.pdf.elapsed_ms + 'ms')
    }
} else {
    [void]$lines.Add('- 自检结果文件未生成（FAIL）')
}
[void]$lines.Add('')
[void]$lines.Add('## 需人工交互项（对应 STAGE7_DEVICE_GUIDE W2）')
[void]$lines.Add('')
foreach ($item in @(
    '欢迎页三个主操作、导入图片/PDF（文字层与扫描版）',
    '三栏布局与分隔条拖动、响应式窗口',
    '缩略图条跳页、页面总览对话框',
    '工具栏「模型」切换通用/中文手写/英文手写并重启保持',
    '编辑/确认/撤销重做/保存、黄色待复核',
    '导出 DOCX / 文字 PDF / 保真 PDF 并用 Word/Edge 打开',
    '浅色/深色主题切换、Ctrl+F 全文搜索',
    '崩溃日志与设置对话框')) {
    [void]$lines.Add('- [ ] ' + $item)
}
$lines | Set-Content (Join-Path $OutDir 'report.md') -Encoding UTF8

# ---------- 7) zip ----------
$zip = "$OutDir.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$OutDir\*" -DestinationPath $zip -Force
Write-Host ""
Write-Host "验收数据已生成: $zip"
Write-Host "把该 zip 发回即可（含环境、自检结果、测试图片、截图、崩溃日志）。"
