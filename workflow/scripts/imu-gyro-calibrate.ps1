#requires -Version 5.0
<#
.SYNOPSIS
  IMU 陀螺仪自动化标定：静止基准 + 顺时针 90° + 分析 + 生成 BSP/imu_calib_apply.h

.DESCRIPTION
  1. 编译烧录（可选）
  2. RTT 实时监控
  3. 静止约 3s 采基准
  4. 终端提示：请顺时针旋转约 90°
  5. 分析 Δyaw 与 ∫gz，写出标定头文件
  6. 失败时调用 imu-jlink-diagnose.ps1

.EXAMPLE
  .\imu-gyro-calibrate.ps1
  .\imu-gyro-calibrate.ps1 -SkipBuild -SkipFlash -ApplyOnly
  .\validate.ps1 -Profile imu-gyro-calibrate
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Preset = 'Debug',
    [ValidateSet('JLink', 'STLink', 'DAPLink')]
    [string]$Probe = 'JLink',
    [int]$SettleSeconds = 6,
    [int]$BaselineSeconds = 3,
    [double]$MinRotateDeg = 65.0,
    [double]$TargetRotateDeg = 90.0,
    [int]$LinkTimeoutSec = 45,
    [int]$RotateTimeoutSec = 75,
    [switch]$SkipBuild,
    [switch]$SkipFlash,
    [switch]$SkipJLinkDiag,
    [switch]$ApplyOnly,
    [string]$LogFile = ''
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')
. (Join-Path $PSScriptRoot '..\lib\ImuRttParse.ps1')

function Write-ImuBanner {
    param([string]$Text, [string]$Color = 'Yellow')
    Write-Host ''
    Write-Host ('─' * 58) -ForegroundColor DarkGray
    Write-Host "  $Text" -ForegroundColor $Color
    Write-Host ('─' * 58) -ForegroundColor DarkGray
    Write-Host ''
}

function Read-ImuRttTailLines {
    param(
        [string[]]$Paths,
        [ref]$ByteOffsets
    )
    $out = @()
    for ($i = 0; $i -lt $Paths.Count; $i++) {
        $path = $Paths[$i]
        if (-not $path -or -not (Test-Path -LiteralPath $path)) { continue }
        try {
            $fs = [System.IO.File]::Open($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            $start = [int64]$ByteOffsets.Value[$i]
            if ($start -gt $fs.Length) { $start = 0 }
            [void]$fs.Seek($start, [System.IO.SeekOrigin]::Begin)
            $reader = New-Object System.IO.StreamReader($fs)
            while ($null -ne ($line = $reader.ReadLine())) { $out += $line }
            $ByteOffsets.Value[$i] = $fs.Position
            $reader.Dispose()
            $fs.Dispose()
        } catch { }
    }
    return $out
}

$repoRoot = Get-WfRepoRoot
Push-Location $repoRoot
try {
$logDir = Join-Path $repoRoot 'Logkeeper'
$calibDir = Join-Path $repoRoot 'workflow\calib'
$headerPath = Join-Path $repoRoot 'BSP\imu_calib_apply.h'
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'

if (-not (Test-Path -LiteralPath $logDir)) { New-Item -ItemType Directory -Path $logDir -Force | Out-Null }
if (-not (Test-Path -LiteralPath $calibDir)) { New-Item -ItemType Directory -Path $calibDir -Force | Out-Null }

if ($ApplyOnly) {
    if ([string]::IsNullOrWhiteSpace($LogFile) -or -not (Test-Path -LiteralPath $LogFile)) {
        Write-WfFail 'ApplyOnly 需要 -LogFile 指向已有 RTT 日志'
        exit 2
    }
    $all = Import-ImuRttLog -LogFile $LogFile
    $mid = [int]($all.Count / 2)
    $base = $all[0..([Math]::Max(0, $mid - 1))]
    $rot = $all[$mid..($all.Count - 1)]
    $meas = Measure-ImuRotateCalib -BaselineSamples $base -RotateSamples $rot -MinDeltaDeg $MinRotateDeg -TargetDeltaDeg $TargetRotateDeg
    Write-Host ($meas | Format-List | Out-String)
    if ($meas.Pass) {
        $hostScale = $meas.GyroScaleEst
        if ([Math]::Abs($hostScale) -lt 0.01) { $hostScale = 1.0 }
        Write-ImuCalibHeader -OutPath $headerPath -YawOffsetDeg $meas.YawOffsetEstDeg `
            -GyroOffsetDps $meas.GyroOffsetEstDps -GyroScale $hostScale -Comment "from $LogFile"
        Write-WfOk "已写入 $headerPath"
        exit 0
    }
    exit 1
}

$p = Get-WfProfile -ProfileId 'imu-smoke' -Preset $Preset -Probe $Probe
$rttTool = if ($p.Raw.observability.rtt.tool) { $p.Raw.observability.rtt.tool } else { 'D:\JLink\JLinkRTTLogger.exe' }
$rttChannel = if ($null -ne $p.Raw.observability.rtt.channel) { [int]$p.Raw.observability.rtt.channel } else { 0 }

Write-WfHeader -Title 'IMU 陀螺仪自动化标定' -Subtitle '静止基准 → 顺时针 90° → 生成 imu_calib_apply.h'

if (-not $SkipBuild) {
    Write-WfPhase -Index 1 -Total 4 -Name '编译'
    $code = Invoke-WfNativeScript -ScriptPath (Join-Path $PSScriptRoot 'build.ps1') -ArgumentList @{ Preset = $Preset }
    if ($code -ne 0) { exit 1 }
    Write-WfOk '编译完成'
}

if (-not $SkipFlash) {
    Write-WfPhase -Index 2 -Total 4 -Name "烧录 ($Probe)"
    if ($Probe -ne 'JLink') {
        Write-WfWarn '仅 J-Link 自动烧录；其他探针请 -SkipFlash'
    } else {
        $code = Invoke-WfNativeScript -ScriptPath (Join-Path $PSScriptRoot 'flash.ps1') -ArgumentList @{
            ElfPath = $p.ElfRelative; Device = $p.Device; Speed = $p.JlinkSpeed
        }
        if ($code -ne 0) { exit 2 }
        Write-WfOk '烧录完成'
    }
}

Write-WfPhase -Index 3 -Total 4 -Name '交互采集'

if (-not (Test-Path -LiteralPath $rttTool)) {
    Write-WfFail "找不到 JLinkRTTLogger: $rttTool"
    exit 3
}

$rttStdout = Join-Path $logDir "rtt-gyro-calib-$timestamp.log"
$seggerLog = Join-Path $env:APPDATA 'SEGGER\RTTLogger_Channel_Terminal.log'
if (Test-Path -LiteralPath $seggerLog) { Set-Content -LiteralPath $seggerLog -Value '' -Encoding UTF8 }

$rttSession = Start-WfRttCapture -Device $p.Device -Speed $p.JlinkSpeed -Channel $rttChannel `
    -ToolPath $rttTool -StdoutLog $rttStdout
if (-not $rttSession.Started) {
    Write-WfFail $rttSession.Detail
    exit 3
}

Write-WfInfo "等待 ${SettleSeconds}s（上电请保持静止，完成 boot zero）..."
Start-Sleep -Seconds $SettleSeconds

$watchPaths = @($rttStdout, $seggerLog)
$offsets = @(0L, 0L)
$phase = 'link'
$baselineList = [System.Collections.Generic.List[object]]::new()
$rotateList = [System.Collections.Generic.List[object]]::new()
$baselineStart = $null
$rotateStart = $null
$linkStart = Get-Date
$maxAbsDelta = 0.0
$refYawCont = $null

Write-ImuBanner '阶段 1/3：等待 IMU 链路（勿转动）' 'Cyan'

try {
    while ($true) {
        foreach ($line in (Read-ImuRttTailLines -Paths $watchPaths -ByteOffsets ([ref]$offsets))) {
            $ev = ConvertFrom-ImuT1Line -Line $line
            if (-not $ev) { continue }
            if ($ev.ImuFailed) {
                Write-WfFail '[T1] IMU init FAILED — 上电 3s 内须静止完成 boot zero'
                exit 4
            }

            switch ($phase) {
                'link' {
                    if ($ev.BootOk -or ($null -ne $ev.YawDeg) -or ($null -ne $ev.YawContDeg) -or ($null -ne $ev.OffGz)) {
                        $phase = 'baseline'
                        $baselineStart = Get-Date
                        Write-WfOk '链路就绪'
                        Write-ImuBanner '阶段 2/3：静止基准（约 3 秒，勿转动）' 'Cyan'
                    }
                }
                'baseline' {
                    if ($null -ne $ev.GzDps -or $null -ne $ev.YawDeg) {
                        $baselineList.Add($ev)
                        if ($null -eq $refYawCont -and $null -ne $ev.YawContDeg) { $refYawCont = $ev.YawContDeg }
                        Write-Host ("  · gz={0:F3} dps  yaw={1:F2}°" -f $ev.GzDps, $ev.YawDeg) -ForegroundColor DarkGray
                    }
                    if ($baselineStart -and (((Get-Date) - $baselineStart).TotalSeconds -ge $BaselineSeconds)) {
                        $phase = 'rotate'
                        $rotateStart = Get-Date
                        Write-ImuBanner @'
阶段 3/3：请现在将车体/陀螺仪绕竖直轴 **顺时针** 旋转约 90°
        · 建议 4~8 秒内匀速转到位，然后可稍停
        · 转完后保持静止 1~2 秒
'@ 'Yellow'
                        try { [Console]::Beep(880, 180); [Console]::Beep(1100, 280) } catch { }
                    }
                }
                'rotate' {
                    if ($null -ne $ev.YawContDeg -or $null -ne $ev.YawDeg) {
                        $rotateList.Add($ev)
                        $y = if ($null -ne $ev.YawContDeg) { $ev.YawContDeg } else { $ev.YawDeg }
                        if ($null -eq $refYawCont) { $refYawCont = $y }
                        $d = Get-ImuYawDeltaDeg -FromDeg $refYawCont -ToDeg $y
                        $ad = [Math]::Abs($d)
                        if ($ad -gt $maxAbsDelta) { $maxAbsDelta = $ad }
                        Write-Host ("  · yaw={0:F2}°  累计转 {1:F1}°  gz={2:F3} dps" -f $y, $d, $ev.GzDps) -ForegroundColor DarkCyan
                        if ($ad -ge $MinRotateDeg) { $phase = 'done' }
                    }
                }
            }
        }

        if ($phase -eq 'link') {
            if (((Get-Date) - $linkStart).TotalSeconds -ge $LinkTimeoutSec) {
                Write-WfFail "链路超时 ${LinkTimeoutSec}s"
                exit 5
            }
        }
        if ($phase -eq 'rotate' -and $rotateStart) {
            if (((Get-Date) - $rotateStart).TotalSeconds -ge $RotateTimeoutSec) {
                Write-WfFail "旋转超时：最大转角 ${maxAbsDelta}° < ${MinRotateDeg}°"
                exit 6
            }
        }
        if ($phase -eq 'done') { break }
        Start-Sleep -Milliseconds 200
    }
}
finally {
    Stop-WfRttCapture -Process $rttSession.Process
}

Write-WfPhase -Index 4 -Total 4 -Name '分析与写标定'

$meas = Measure-ImuRotateCalib -BaselineSamples $baselineList -RotateSamples $rotateList `
    -MinDeltaDeg $MinRotateDeg -TargetDeltaDeg $TargetRotateDeg

$jsonPath = Join-Path $calibDir "imu_calib_$timestamp.json"
$reportPath = Join-Path $logDir "verify-gyro-calib-$timestamp.txt"

Write-Host ''
Write-Host '======== 标定分析 ========' -ForegroundColor Yellow
Write-Host ('  基准 gz mean={0:F3} std={1:F3} dps' -f $meas.BaselineGzMean, $meas.BaselineGzStd)
Write-Host ('  Δyaw(cont)   = {0:F2}°  (目标顺时针约 -{1}° 或 +{1}° 视安装)' -f $meas.DeltaYawDeg, $TargetRotateDeg)
Write-Host ('  ∫gz dt       = {0:F2}°' -f $meas.IntegratedGzDeg)
Write-Host ('  scale est    = {0:F4}' -f $meas.GyroScaleEst)
Write-Host ('  offset est   = {0:F4} dps' -f $meas.GyroOffsetEstDps)
Write-Host ('  |gz| peak    = {0:F2} dps  active ratio={1:P0}' -f $meas.GzPeakDps, $meas.GzActiveRatio)
foreach ($d in $meas.Diagnosis) {
    $c = if ($meas.Pass) { 'Green' } else { 'Yellow' }
    Write-Host "  · $d" -ForegroundColor $c
}

$hostScale = $meas.GyroScaleEst
if ([Math]::Abs($hostScale) -lt 0.01 -or [Math]::Abs($hostScale) -gt 10.0) { $hostScale = 1.0 }

if ($meas.Pass) {
    Write-ImuCalibHeader -OutPath $headerPath -YawOffsetDeg $meas.YawOffsetEstDeg `
        -GyroOffsetDps $meas.GyroOffsetEstDps -GyroScale $hostScale `
        -Comment "calib $timestamp delta_yaw=$([Math]::Round($meas.DeltaYawDeg,2))"
    Write-WfOk "已生成 $headerPath — 请重新编译烧录使标定生效"
    Write-WfInfo '命令: cmake --build --preset Debug 然后 flash.ps1'
}

$payload = @{
    time = (Get-Date -Format 'o')
    pass = $meas.Pass
    rtt_log = $rttStdout
    header = $headerPath
    measurement = $meas
}
$payload | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $jsonPath -Encoding UTF8

@(
    'GC Logistic Car — Gyro Calibrate Report'
    "Time: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
    "Result: $(if ($meas.Pass) { 'PASS' } else { 'FAIL' })"
    "RTT: $rttStdout"
    "JSON: $jsonPath"
    ''
    "DeltaYaw_deg: $($meas.DeltaYawDeg)"
    "IntegratedGz_deg: $($meas.IntegratedGzDeg)"
    "GyroScale: $hostScale"
    "GyroOffset_dps: $($meas.GyroOffsetEstDps)"
    ''
    'Diagnosis:'
) + $meas.Diagnosis | Set-Content -LiteralPath $reportPath -Encoding UTF8

Write-Host "报告: $reportPath" -ForegroundColor Cyan
Write-Host "JSON: $jsonPath" -ForegroundColor Cyan

if (-not $meas.Pass) {
    if (-not $SkipJLinkDiag) {
        Write-WfWarn '标定未通过，启动 J-Link 诊断...'
        $diagScript = Join-Path $PSScriptRoot 'imu-jlink-diagnose.ps1'
        if (Test-Path -LiteralPath $diagScript) {
            & $diagScript -Preset $Preset -ElfPath $p.ElfFull -Device $p.Device -Speed $p.JlinkSpeed
        }
    }
    exit 7
}

exit 0
} finally {
    Pop-Location
}
