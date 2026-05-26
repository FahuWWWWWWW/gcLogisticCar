#requires -Version 5.0
<#
.SYNOPSIS
  解析 RTT 中 [T1] IMU 行，统计角度/角速度更新情况并输出修改建议。

.EXAMPLE
  .\analyze-imu-rtt.ps1 -LogFile ..\..\Logkeeper\rtt-capture-20260101-120000.log
  .\analyze-imu-rtt.ps1 -CaptureSeconds 20
#>
[CmdletBinding()]
param(
    [string]$LogFile = '',
    [int]$CaptureSeconds = 0,
    [string]$Device = 'STM32F407VE',
    [int]$Speed = 4000,
    [string]$JLinkRttLogger = 'D:\JLink\JLinkRTTLogger.exe'
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

function Parse-ImuT1Line {
    param([string]$Line)
    if ($Line -notmatch '\[T1\].*yaw_cdeg=') { return $null }
    $o = [ordered]@{ Raw = $Line }
    if ($Line -match 'yaw_cdeg=(-?\d+)') { $o.YawCdeg = [int]$Matches[1] }
    if ($Line -match 'gz_mdps=(-?\d+)') { $o.GzMdps = [int]$Matches[1] }
    if ($Line -match 'yaw_raw=(-?\d+)') { $o.YawRaw = [int]$Matches[1] }
    if ($Line -match 'gz_raw=(-?\d+)') { $o.GzRaw = [int]$Matches[1] }
    if ($Line -match 'valid=(\d)') { $o.Valid = [int]$Matches[1] -eq 1 }
    if ($Line -match 'link=(\d)') { $o.Link = [int]$Matches[1] -eq 1 }
    if ($Line -match 'ang=(\d+)') { $o.Ang = [uint64]$Matches[1] }
    if ($Line -match 'gyro=(\d+)') { $o.Gyro = [uint64]$Matches[1] }
    if ($Line -match 'q=(\d+)') { $o.Q = [uint64]$Matches[1] }
    if ($Line -match 'rxB=(\d+)') { $o.RxB = [uint64]$Matches[1] }
    if ($Line -match 'qfail=(\d+)') { $o.Qfail = [uint64]$Matches[1] }
    if ($Line -match 'IMU ok') { $o.BootOk = $true }
    return [pscustomobject]$o
}

function Get-YawDeltaCdeg {
    param([int]$From, [int]$To)
    $d = $To - $From
    while ($d -gt 18000) { $d -= 36000 }
    while ($d -lt -18000) { $d += 36000 }
    return $d
}

$repoRoot = Get-WfRepoRoot
if ($CaptureSeconds -gt 0) {
    $capScript = Join-Path $PSScriptRoot 'rtt-capture.ps1'
    $json = & $capScript -TimeoutSeconds $CaptureSeconds -Device $Device -Speed $Speed `
        -JLinkRttLogger $JLinkRttLogger -Quiet | ConvertFrom-Json
    $LogFile = $json.LogFile
    Write-Host "已采集: $LogFile ($($json.LineCount) 行)" -ForegroundColor Cyan
}

if ([string]::IsNullOrWhiteSpace($LogFile) -or -not (Test-Path -LiteralPath $LogFile)) {
    $latest = Get-ChildItem -Path (Join-Path $repoRoot 'Logkeeper') -Filter 'rtt-capture-*.log' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($latest) {
        $LogFile = $latest.FullName
        Write-Host "使用最新日志: $LogFile" -ForegroundColor DarkCyan
    } else {
        throw "请指定 -LogFile 或 -CaptureSeconds，且 Logkeeper 下无 rtt-capture-*.log"
    }
}

$text = Get-Content -LiteralPath $LogFile -Raw -Encoding UTF8
# SEGGER 日志可能含 RTT 控制字符；从整段文本提取 [T1] 行
$chunks = [regex]::Matches($text, '\[T1\][^\r\n]*')
$lines = if ($chunks.Count -gt 0) {
    @($chunks | ForEach-Object { $_.Value })
} else {
    @($text -split "`r?`n")
}
$parsed = foreach ($ln in $lines) { Parse-ImuT1Line -Line $ln }
$samples = @($parsed | Where-Object { $_ -and $null -ne $_.YawCdeg })
$boot = @($parsed | Where-Object { $_ -and $_.BootOk } | Select-Object -First 1)

if ($samples.Count -lt 3) {
    Write-Host "样本不足 ($($samples.Count) 条含 yaw_cdeg 的 [T1] 行)。请延长采集或确认固件已运行。" -ForegroundColor Red
    exit 2
}

$yaws = @($samples | ForEach-Object { $_.YawCdeg })
$gzs = @($samples | ForEach-Object { $_.GzMdps })
$validN = @($samples | Where-Object { $_.Valid }).Count
$linkN = @($samples | Where-Object { $_.Link }).Count

$ang0 = $samples[0].Ang
$ang1 = $samples[-1].Ang
$gyro0 = $samples[0].Gyro
$gyro1 = $samples[-1].Gyro
$spanSec = [Math]::Max(0.001, ($samples.Count - 1) * 0.2)
$angRate = ($ang1 - $ang0) / $spanSec
$gyroRate = ($gyro1 - $gyro0) / $spanSec

$angDeltas = @()
$gyroDeltas = @()
for ($i = 1; $i -lt $samples.Count; $i++) {
    if ($null -ne $samples[$i].Ang -and $null -ne $samples[$i - 1].Ang) {
        $da = [int64]$samples[$i].Ang - [int64]$samples[$i - 1].Ang
        if ($da -ge 0 -and $da -lt 500) { $angDeltas += [double]$da }
    }
    if ($null -ne $samples[$i].Gyro -and $null -ne $samples[$i - 1].Gyro) {
        $dg = [int64]$samples[$i].Gyro - [int64]$samples[$i - 1].Gyro
        if ($dg -ge 0 -and $dg -lt 500) { $gyroDeltas += [double]$dg }
    }
}
$angRateAvg = if ($angDeltas.Count -gt 0) { (($angDeltas | Measure-Object -Average).Average) / 0.2 } else { 0.0 }
$gyroRateAvg = if ($gyroDeltas.Count -gt 0) { (($gyroDeltas | Measure-Object -Average).Average) / 0.2 } else { 0.0 }

$gzRaws = @($samples | Where-Object { $null -ne $_.GzRaw } | ForEach-Object { $_.GzRaw })
$yawRaws = @($samples | Where-Object { $null -ne $_.YawRaw } | ForEach-Object { $_.YawRaw })

$yawDeltas = @()
for ($i = 1; $i -lt $samples.Count; $i++) {
    $yawDeltas += [Math]::Abs((Get-YawDeltaCdeg -From $samples[$i - 1].YawCdeg -To $samples[$i].YawCdeg))
}
$maxStepCdeg = ($yawDeltas | Measure-Object -Maximum).Maximum
$meanStepCdeg = ($yawDeltas | Measure-Object -Average).Average

$gzMean = ($gzs | Measure-Object -Average).Average
$gzMin = ($gzs | Measure-Object -Minimum).Minimum
$gzMax = ($gzs | Measure-Object -Maximum).Maximum
$gzStd = 0.0
if ($gzs.Count -gt 1) {
    $gzStd = [Math]::Sqrt(($gzs | ForEach-Object { ($_ - $gzMean) * ($_ - $gzMean) } | Measure-Object -Sum).Sum / ($gzs.Count - 1))
}

$yawRangeCdeg = ($yaws | Measure-Object -Maximum).Maximum - ($yaws | Measure-Object -Minimum).Minimum
$uniqueYaw = @($yaws | Select-Object -Unique).Count

$q0 = $samples[0].Q
$q1 = $samples[-1].Q
$queueRate = ($q1 - $q0) / $spanSec

$ratioAngGyro = if ($gyro1 -gt $ang0) { [double]$ang1 / [double]$gyro1 } else { 0.0 }

Write-Host ''
Write-Host '======== IMU RTT 分析报告 ========' -ForegroundColor Yellow
Write-Host "日志: $LogFile"
Write-Host "样本: $($samples.Count) 行 (约 $([Math]::Round($spanSec, 1)) s, RTT 周期 ~200ms)"
if ($boot) { Write-Host "启动: $($boot.Raw)" }
Write-Host ''
Write-Host '--- 角度 yaw (cdeg) ---'
$yawMin = ($yaws | Measure-Object -Minimum).Minimum
$yawMax = ($yaws | Measure-Object -Maximum).Maximum
Write-Host ('  范围: {0} .. {1}  (跨度 {2:N1} cdeg = {3:N2} deg)' -f $yawMin, $yawMax, $yawRangeCdeg, ($yawRangeCdeg / 100.0))
Write-Host ('  相邻行最大阶跃: {0:N0} cdeg ({1:N2} deg)' -f $maxStepCdeg, ($maxStepCdeg / 100.0))
Write-Host ('  相邻行平均阶跃: {0:N1} cdeg' -f $meanStepCdeg)
Write-Host ("  唯一取值数: $uniqueYaw / $($samples.Count)")
Write-Host ''
Write-Host '--- 角速度 gz (mdps) ---'
Write-Host ('  min/mean/max/std: {0} / {1:N0} / {2} / {3:N0} mdps' -f $gzMin, $gzMean, $gzMax, $gzStd)
Write-Host ('  约合 dps: mean={0:N2} max|w|={1:N2}' -f ($gzMean / 1000.0), ([Math]::Max([Math]::Abs($gzMin), [Math]::Abs($gzMax)) / 1000.0))
Write-Host ''
Write-Host '--- 原始 int16 (末样本) ---'
if ($yawRaws.Count -gt 0) {
    Write-Host ('  yaw_raw: min={0} max={1} unique={2}' -f ($yawRaws | Measure-Object -Minimum).Minimum, ($yawRaws | Measure-Object -Maximum).Maximum, (@($yawRaws | Select-Object -Unique).Count))
}
if ($gzRaws.Count -gt 0) {
    Write-Host ('  gz_raw:  min={0} max={1} unique={2}' -f ($gzRaws | Measure-Object -Minimum).Minimum, ($gzRaws | Measure-Object -Maximum).Maximum, (@($gzRaws | Select-Object -Unique).Count))
}
Write-Host ''
Write-Host '--- 帧计数 (固件累计) ---'
Write-Host ('  ang: {0} -> {1}  (全段 {2:N1}/s, 相邻行均值 {3:N1}/s)' -f $ang0, $ang1, $angRate, $angRateAvg)
Write-Host ('  gyro: {0} -> {1}  (全段 {2:N1}/s, 相邻行均值 {3:N1}/s)' -f $gyro0, $gyro1, $gyroRate, $gyroRateAvg)
Write-Host ('  ang/gyro 计数比 (末): {0:N3}' -f $ratioAngGyro)
Write-Host ('  入队 q: {0} -> {1}  ({2:N1} /s)' -f $q0, $q1, $queueRate)
if ($samples[0].Qfail -or $samples[-1].Qfail) {
    Write-Host ('  入队失败 qfail: {0} -> {1}  (期间 +{2})' -f $samples[0].Qfail, $samples[-1].Qfail, ($samples[-1].Qfail - $samples[0].Qfail))
}
Write-Host ''
Write-Host '--- 状态位 ---'
Write-Host ('  valid=1: {0}/{1} ({2:P0})' -f $validN, $samples.Count, ($validN / $samples.Count))
Write-Host ('  link=1:  {0}/{1} ({2:P0})' -f $linkN, $samples.Count, ($linkN / $samples.Count))
Write-Host ''

$tips = [System.Collections.Generic.List[string]]::new()

if ($validN -lt $samples.Count * 0.9) {
    $tips.Add('valid 经常为 0：角度/角速度有一路超过 100ms 未更新。检查模块是否同时输出 0x52+0x53，或放宽 IMU_STALE_MS / 分开 valid 条件。')
}
if ($linkN -lt $samples.Count * 0.9) {
    $tips.Add('link 经常为 0：串口无 RX，查接线、115200、模块上电。')
}
if ($uniqueYaw -le 2 -and $maxStepCdeg -lt 50) {
    $tips.Add('yaw 几乎不变：采集时未转动则正常；若已转动仍不变，查 0x53 解析或轴向安装。')
}
$rateUse = [Math]::Max($angRateAvg, $gyroRateAvg)
if ($rateUse -lt 5) {
    $tips.Add('帧率 <5 Hz：模块可能仍为 10Hz 默认；确认 BSP_IMU_ApplyDefaultModuleConfig 已执行。')
}
elseif ($rateUse -lt 50) {
    $tips.Add('帧率约 10~50 Hz：低于 T3 目标；检查 HWT101_OUTPUT_RATE_100HZ 是否写入模块。')
}
elseif ($rateUse -ge 80 -and $rateUse -le 130) {
    $tips.Add('帧率约 100Hz：与配置一致，静止数据可用于噪声/零偏评估。')
}
elseif ($rateUse -gt 180) {
    $tips.Add('帧率 >180Hz：高于 100Hz 配置，检查模块是否重复发帧或计数重复。')
}
if ([Math]::Abs($ratioAngGyro - 1.0) -gt 0.15 -and $gyro1 -gt 0) {
    $tips.Add('ang 与 gyro 帧数失衡：可能只解析到一种 Wit 帧，检查模块输出列表。')
}
if ($gzStd -lt 50 -and ([Math]::Max([Math]::Abs($gzMin), [Math]::Abs($gzMax)) -lt 200)) {
    $tips.Add('gz 全程很平：静止时正常；若转动时仍平，查 0x52 帧 Z 轴字节或量程换算。')
}
if ($maxStepCdeg -gt 3000) {
    $tips.Add('yaw 单步跳变 >30°：可能 ±180° 回绕或串扰；T3 必须做 unwrap，必要时加帧间门限。')
}
$qfailDelta = 0
if ($samples[-1].Qfail -and $samples[0].Qfail) {
    $qfailDelta = $samples[-1].Qfail - $samples[0].Qfail
}
if ($qfailDelta -gt ($samples.Count * 2)) {
    $tips.Add("队列几乎总在失败 (qfail 期间 +$qfailDelta)：无消费者或深度仅 8。建议「丢旧留新」入队或 T3 直接读双缓冲。")
}
if (($gzs | Where-Object { $_ -ne 0 }).Count -eq 0) {
    if ($gzRaws.Count -gt 0 -and (($gzRaws | Where-Object { $_ -ne 0 }).Count -eq 0)) {
        $tips.Add('gz_mdps 与 gz_raw 均为 0：模块 0x52 中 Wz 恒为 0，查轴向/输出内容或换用 0x53 融合角速度。')
    } else {
        $tips.Add('gz_mdps 全程为 0 但 gz_raw 非 0：检查 int16_to_gyro_dps 量程或 RTT 取整。')
    }
}
if ($uniqueYaw -le 3 -and $meanStepCdeg -lt 30 -and $yawRangeCdeg -lt 500) {
    $tips.Add('静止采集：yaw 漂移 <5° 属正常；记录均值作零点参考。')
}
if ($queueRate -lt 5 -and $qfailDelta -gt 100) {
    $tips.Add('入队计数几乎不涨：队列已满；T3 未运行时不要高频入队。')
}
if ($tips.Count -eq 0) {
    $tips.Add('指标正常：建议跑 imu-rotate-verify 做转动验收，再接入 T3。')
}

Write-Host '--- 修改建议 ---' -ForegroundColor Green
$i = 1
foreach ($t in $tips) {
    Write-Host ('  {0}. {1}' -f $i, $t)
    $i++
}
Write-Host ''

@{
    LogFile       = $LogFile
    SampleCount   = $samples.Count
    SpanSec       = $spanSec
    AngRateHz     = [Math]::Round($angRate, 2)
    GyroRateHz    = [Math]::Round($gyroRate, 2)
    YawRangeDeg   = [Math]::Round($yawRangeCdeg / 100.0, 2)
    GzStdMdps     = [Math]::Round($gzStd, 1)
    ValidRatio    = [Math]::Round($validN / $samples.Count, 3)
    Recommendations = @($tips)
} | ConvertTo-Json -Depth 3
