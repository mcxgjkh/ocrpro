param(
    [string]$Apk = "",
    [string]$Serial = "",
    [string]$OutDir = "",
    [switch]$NoUi
)
$ErrorActionPreference = "Continue"
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
if (-not $OutDir) { $OutDir = Join-Path ([Environment]::GetFolderPath("Desktop")) "OCRPro-Android-验收-$stamp" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "screenshots") | Out-Null
$steps = New-Object System.Collections.ArrayList
function Note([string]$m) { [void]$steps.Add($m); Write-Host $m }

if (-not (Get-Command adb -ErrorAction SilentlyContinue)) { Write-Host "未找到 adb，请把 platform-tools 加入 PATH"; exit 1 }
$devices = (adb devices) -split "`n" | Select-Object -Skip 1 | Where-Object { $_ -match "\tdevice" }
if (-not $devices) { Write-Host "未检测到已授权设备（请在手机上允许 USB 调试）"; exit 1 }
$adb = @("adb")
if ($Serial) { $adb += @("-s", $Serial) }
function A([string[]]$a) { & $adb @a 2>&1 }
$envFile = Join-Path $OutDir "environment.txt"

A @("shell","getprop","ro.product.model") | Out-File $envFile -Encoding UTF8
A @("shell","getprop","ro.build.version.release") | Out-File $envFile -Append -Encoding UTF8
A @("shell","getprop","ro.build.version.sdk") | Out-File $envFile -Append -Encoding UTF8
A @("shell","getprop","ro.product.cpu.abi") | Out-File $envFile -Append -Encoding UTF8
A @("shell","wm","size") | Out-File $envFile -Append -Encoding UTF8
A @("shell","wm","density") | Out-File $envFile -Append -Encoding UTF8
A @("shell","cat","/proc/meminfo") | Select-Object -First 1 | Out-File $envFile -Append -Encoding UTF8

if ($Apk -and (Test-Path $Apk)) {
    Note "安装 APK: $Apk"
    A @("install","-r",$Apk) | Out-File (Join-Path $OutDir "install.txt") -Encoding UTF8
}
A @("shell","dumpsys","package","com.ocrpro.app") | Select-String "versionName|versionCode" |
    Out-File (Join-Path $OutDir "package_version.txt") -Encoding UTF8

# ---------- cold start ----------
A @("shell","am","force-stop","com.ocrpro.app") | Out-Null
Start-Sleep -Milliseconds 800
$start = A @("shell","am","start","-W","-n","com.ocrpro.app/.MainActivity")
$start | Out-File (Join-Path $OutDir "cold_start.txt") -Encoding UTF8
Start-Sleep -Seconds 4

$sizeText = [string](A @("shell","wm","size") | Out-String)
$sw = 760; $sh = 1680
if ($sizeText -match "Override size: (\d+)x(\d+)") { $sw = [int]$Matches[1]; $sh = [int]$Matches[2] }
elseif ($sizeText -match "Physical size: (\d+)x(\d+)") { $sw = [int]$Matches[1]; $sh = [int]$Matches[2] }
Note "屏幕坐标系: ${sw}x${sh}"
function TapTab([string]$tab) {
    $x = [int]($sw * 0.5)
    if ($tab -eq "文档") { $x = [int]($sw * 0.17) }
    elseif ($tab -eq "设置") { $x = [int]($sw * 0.83) }
    $y = [int]($sh * 0.946)
    A @("shell","input","tap",$x,$y) | Out-Null
    Note ("点击底部导航「" + $tab + "」@ (" + $x + "," + $y + ")")
    Start-Sleep -Seconds 1
}
function ScrollFind([string]$text, [int]$maxSwipes = 4) {
    if (TapText $text) { return $true }
    for ($k = 0; $k -lt $maxSwipes; $k++) {
        A @("shell","input","swipe",[int]($sw * 0.5),[int]($sh * 0.75),[int]($sw * 0.5),[int]($sh * 0.25),300) | Out-Null
        Start-Sleep -Milliseconds 800
        if (TapText $text) { return $true }
    }
    return $false
}

function Shot([string]$name) {
    $remote = "/sdcard/ocrpro_shot.png"
    A @("shell","screencap","-p",$remote) | Out-Null
    $local = Join-Path $OutDir ("screenshots\" + $name + ".png")
    A @("pull",$remote,$local) | Out-Null
    A @("shell","rm",$remote) | Out-Null
}
function UiXml {
    $remote = "/sdcard/ocrpro_ui.xml"; $local = Join-Path $OutDir "ui_dump.xml"
    A @("shell","uiautomator","dump",$remote) | Out-Null
    A @("pull",$remote,$local) | Out-Null
    if (Test-Path $local) { return [xml](Get-Content $local -Raw -Encoding UTF8) }
    return $null
}
function TapText([string]$text) {
    try {
        $xml = UiXml
        if (-not $xml) { Note "UI dump 失败，跳过点击 $text"; return $false }
        $nodes = $xml.SelectNodes("//node")
        foreach ($n in $nodes) {
            $t = [string]$n.text; $d = [string]$n.'content-desc'
            if ($t -like "*$text*" -or $d -like "*$text*") {
                if ($n.bounds -match "\[(\d+),(\d+)\]\[(\d+),(\d+)\]") {
                    $x = ([int]$Matches[1] + [int]$Matches[3]) / 2
                    $y = ([int]$Matches[2] + [int]$Matches[4]) / 2
                    A @("shell","input","tap",[int]$x,[int]$y) | Out-Null
                    Note "点击「$text」@ ($([int]$x),$([int]$y))"
                    return $true
                }
            }
        }
        Note "未找到文本「$text」"
    } catch { Note "点击 $text 异常: $($_.Exception.Message)" }
    return $false
}

Shot "01_home"
if (-not $NoUi) {
    TapTab "模型"
    Shot "02_models"
    # bring the self-trained handwriting section into view
    for ($k = 0; $k -lt 3; $k++) {
        A @("shell","input","swipe",[int]($sw * 0.5),[int]($sh * 0.75),[int]($sw * 0.5),[int]($sh * 0.25),300) | Out-Null
        Start-Sleep -Milliseconds 700
    }
    Shot "03_models_handwriting"
    if (TapText "离线安装") { Start-Sleep -Seconds 10; Shot "03_models_installed" }
    # select zh handwriting (first visible select button), then verify + select en
    for ($round = 1; $round -le 2; $round++) {
        if (TapText "设为当前识别模型") {
            Start-Sleep -Seconds 2
            Shot ("04_model_selected_$round")
            Start-Sleep -Milliseconds 500
            if (TapText "设为当前识别模型") {
                Start-Sleep -Seconds 2
                Shot ("04_model_selected_b")
            }
        }
        A @("shell","input","swipe",[int]($sw * 0.5),[int]($sh * 0.7),[int]($sw * 0.5),[int]($sh * 0.35),300) | Out-Null
        Start-Sleep -Milliseconds 700
    }
    Shot "04_models_bottom"
    TapTab "设置"
    Shot "05_settings"
    if (ScrollFind "诊断日志" 4) { Start-Sleep -Seconds 1; Shot "05_settings_diagnostics"; A @("shell","input","keyevent","4") | Out-Null }
    TapTab "文档"
    Shot "06_documents"
}

# ---------- data collection ----------
A @("logcat","-d","-b","crash") | Out-File (Join-Path $OutDir "logcat_crash.txt") -Encoding UTF8
A @("shell","dumpsys","meminfo","com.ocrpro.app") | Out-File (Join-Path $OutDir "meminfo_after.txt") -Encoding UTF8
A @("shell","dumpsys","battery") | Out-File (Join-Path $OutDir "battery.txt") -Encoding UTF8
# Debug-build only (run-as): permissions may be denied for release builds — recorded as skipped.
$diag = A @("shell","run-as","com.ocrpro.app","ls","-l","files/OCRProData/diagnostics")
$diag | Out-File (Join-Path $OutDir "diagnostics_permission.txt") -Encoding UTF8
$crashTxt = A @("shell","run-as","com.ocrpro.app","cat","files/OCRProData/diagnostics/crash.log")
$crashTxt | Out-File (Join-Path $OutDir "crash.log") -Encoding UTF8
$docs = A @("shell","run-as","com.ocrpro.app","ls","-l","files/documents")
$docs | Out-File (Join-Path $OutDir "documents_list.txt") -Encoding UTF8
$imgs = A @("shell","run-as","com.ocrpro.app","ls","-l","files/images")
$imgs | Out-File (Join-Path $OutDir "images_list.txt") -Encoding UTF8
$filesTree = A @("shell","run-as","com.ocrpro.app","find","files","-maxdepth","3")
$filesTree | Out-File (Join-Path $OutDir "app_files_tree.txt") -Encoding UTF8

$steps | Set-Content (Join-Path $OutDir "script_log.txt") -Encoding UTF8

# ---------- report.md ----------
$lines = New-Object System.Collections.ArrayList
[void]$lines.Add('# OCR Pro Android 验收报告（自动采集）')
[void]$lines.Add('')
$model = [string](A @("shell","getprop","ro.product.model") | Select-Object -First 1)
$rel = [string](A @("shell","getprop","ro.build.version.release") | Select-Object -First 1)
$abi = [string](A @("shell","getprop","ro.product.cpu.abi") | Select-Object -First 1)
[void]$lines.Add('- 设备: ' + $model.Trim() + ' / Android ' + $rel.Trim() + ' / ' + $abi.Trim())
$verLine = [string](A @("shell","dumpsys","package","com.ocrpro.app") | Select-String "versionName" | Select-Object -First 1)
[void]$lines.Add('- 版本: ' + $verLine.Trim())
$totalLine = [string]($start | Select-String "TotalTime" | Select-Object -First 1)
[void]$lines.Add('- 冷启动: ' + $totalLine.Trim())
$shotCount = 0
$shotDir = Join-Path $OutDir 'screenshots'
if (Test-Path $shotDir) { $shotCount = @(Get-ChildItem $shotDir -File).Count }
[void]$lines.Add('- 截图数量: ' + $shotCount)
$crashCount = 0
if (Test-Path (Join-Path $OutDir 'logcat_crash.txt')) {
    $crashLines = @(Get-Content (Join-Path $OutDir 'logcat_crash.txt') | Where-Object { $_ -match 'com.ocrpro.app' })
    $crashCount = $crashLines.Count
}
[void]$lines.Add('- crash logcat 中 com.ocrpro.app 条目: ' + $crashCount)
if (Test-Path (Join-Path $OutDir 'meminfo_after.txt')) {
    $mem = @(Get-Content (Join-Path $OutDir 'meminfo_after.txt') | Select-String 'TOTAL PSS|TOTAL RSS' | Select-Object -First 2)
    foreach ($m in $mem) { [void]$lines.Add('- 内存: ' + ([string]$m).Trim()) }
}
if (Test-Path (Join-Path $OutDir 'battery.txt')) {
    $bat = @(Get-Content (Join-Path $OutDir 'battery.txt') | Select-String 'level|temperature' | Select-Object -First 2)
    foreach ($b in $bat) { [void]$lines.Add('- 电量/温度: ' + ([string]$b).Trim()) }
}
[void]$lines.Add('')
[void]$lines.Add('## 脚本步骤')
[void]$lines.Add('')
foreach ($stepLine in $steps) { [void]$lines.Add('- ' + $stepLine) }
[void]$lines.Add('')
[void]$lines.Add('## 需人工确认项（对应 STAGE7_DEVICE_GUIDE A2-A11）')
[void]$lines.Add('')
foreach ($item in @(
    '模型页两个自研模型均已安装并可设为当前（看 03_*.png）',
    '导入中文/英文手写图并用通用/中文手写/英文手写分别识别对比',
    '多页 20/50/100 页 LazyRow 滑动与页面总览',
    '返回链与 30 秒自动保存',
    '三种导出到 Downloads 并可打开/分享',
    '后台识别与杀进程恢复',
    '1/2/8/20 页耗时、电量温度记录')) {
    [void]$lines.Add('- [ ] ' + $item)
}
$lines | Set-Content (Join-Path $OutDir 'report.md') -Encoding UTF8
$zip = "$OutDir.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$OutDir\*" -DestinationPath $zip -Force
Write-Host ""
Write-Host "验收数据已生成: $zip"
Write-Host "内含：设备信息、冷启动耗时、截图、崩溃 logcat、内存/电量、文档与崩溃日志（release 包 run-as 无权限时会自动记录为跳过）。"
