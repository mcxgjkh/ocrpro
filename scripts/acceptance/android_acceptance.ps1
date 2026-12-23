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
$devices = (adb devices) -split "`n" | Select-Object -Skip 1 | Where-Object { $_ -match "\tdevice$" }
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
    if (TapText "模型") { Start-Sleep -Seconds 2; Shot "02_models" }
    if (TapText "离线安装") { Start-Sleep -Seconds 8; Shot "03_models_installed" }
    elseif (TapText "设为当前识别模型") { Start-Sleep -Seconds 2; Shot "03_model_selected" }
    if (TapText "设置") { Start-Sleep -Seconds 2; Shot "04_settings" }
    if (TapText "文档") { Start-Sleep -Seconds 1; Shot "05_documents" }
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
$docs = A @("shell","run-as","com.ocrpro.app","ls","-l","files/OCRProData/Documents")
$docs | Out-File (Join-Path $OutDir "documents_list.txt") -Encoding UTF8

$steps | Set-Content (Join-Path $OutDir "script_log.txt") -Encoding UTF8
$zip = "$OutDir.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$OutDir\*" -DestinationPath $zip -Force
Write-Host ""
Write-Host "验收数据已生成: $zip"
Write-Host "内含：设备信息、冷启动耗时、截图、崩溃 logcat、内存/电量、文档与崩溃日志（release 包 run-as 无权限时会自动记录为跳过）。"
