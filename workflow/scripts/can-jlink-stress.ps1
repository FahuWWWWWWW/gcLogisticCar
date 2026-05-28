#requires -Version 5.0
<#
.SYNOPSIS
  新 1050 模块压力测试：长时间 RTT + 寄存器，判定是否满足后续 Emm/Cangaroo 联调。

.EXAMPLE
  .\can-jlink-stress.ps1
  .\can-jlink-stress.ps1 -RunSeconds 90 -MinTxOk 120
#>
[CmdletBinding()]
param(
    [string]$Preset = 'Debug',
    [int]$RunSeconds = 90,
    [int]$MinTxOk = 120,
    [int]$MaxTxFail = 15,
    [int]$MaxBoffLines = 0
)

$ErrorActionPreference = 'Continue'
$scriptDir = $PSScriptRoot
& (Join-Path $scriptDir 'can-jlink-monitor.ps1') -Preset $Preset -RunSeconds $RunSeconds
$monitorExit = $LASTEXITCODE

$repoRoot = (Resolve-Path (Join-Path $scriptDir '..\..')).Path
$logDir = Join-Path $repoRoot 'Logkeeper'
$latestRtt = Get-ChildItem -Path $logDir -Filter 'rtt-can-monitor-*.log' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
$latestReport = Get-ChildItem -Path $logDir -Filter 'can-monitor-*.txt' | Sort-Object LastWriteTime -Descending | Select-Object -First 1

if (-not $latestRtt) {
    Write-Host '[stress] 未找到 RTT 日志' -ForegroundColor Red
    exit 1
}

$rttText = Get-Content -LiteralPath $latestRtt.FullName -Raw -ErrorAction SilentlyContinue
if (-not $rttText) { $rttText = '' }
$seggerCopy = Get-ChildItem -Path $logDir -Filter 'rtt-segger-*222*.log' -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $seggerCopy) {
    $seggerCopy = Get-ChildItem -Path $logDir -Filter 'rtt-segger-*.log' |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
if ($seggerCopy) {
    $rttText += (Get-Content -LiteralPath $seggerCopy.FullName -Raw -ErrorAction SilentlyContinue)
}
if ($latestReport -and (Test-Path $latestReport.FullName)) {
    $rttText += (Get-Content -LiteralPath $latestReport.FullName -Raw -ErrorAction SilentlyContinue)
}

$stats = @()
foreach ($m in [regex]::Matches($rttText, '\[T2\] tx=(\d+) fail=(\d+) rx=(\d+) st=(\d+) boff=(\d+) ESR=0x([0-9A-Fa-f]+)')) {
    $stats += [pscustomobject]@{
        Tx     = [int]$m.Groups[1].Value
        Fail   = [int]$m.Groups[2].Value
        Rx     = [int]$m.Groups[3].Value
        St     = [int]$m.Groups[4].Value
        Boff   = [int]$m.Groups[5].Value
        Esr    = $m.Groups[6].Value
    }
}

$ts = Get-Date -Format 'yyyyMMdd-HHmmss'
$stressReport = Join-Path $logDir "can-stress-$ts.txt"

$reasons = @()
$stressVerdict = 'PASS'

if ($stats.Count -lt 8) {
    $stressVerdict = 'FAIL'
    $reasons += "RTT 统计行过少 ($($stats.Count)<8)"
}

$last = if ($stats.Count -gt 0) { $stats[-1] } else { $null }
$first = if ($stats.Count -gt 0) { $stats[0] } else { $null }

if ($monitorExit -ne 0 -and -not $last) {
    $stressVerdict = 'FAIL'
    $reasons += 'can-jlink-monitor 未通过且无可解析 RTT 统计行'
} elseif ($monitorExit -ne 0) {
    $reasons += 'can-jlink-monitor 关键字未命中（可能被 RTT 冲掉），以下按统计行判定'
}

if ($last) {
    if ($last.Tx -lt $MinTxOk) {
        $stressVerdict = 'FAIL'
        $reasons += "tx_ok 终值 $($last.Tx) < 门槛 $MinTxOk"
    }
    if ($last.Fail -gt $MaxTxFail) {
        $stressVerdict = 'FAIL'
        $reasons += "tx_fail 终值 $($last.Fail) > 门槛 $MaxTxFail"
    }
    if ($last.Inak -eq 1 -or $last.St -eq 5) {
        $stressVerdict = 'FAIL'
        $reasons += "终态 st=$($last.St) (期望 2 LISTENING)"
    }
    if ($last.Boff -ne 0) {
        $stressVerdict = 'FAIL'
        $reasons += "终态 boff=$($last.Boff) (期望 0)"
    }
    $boffLines = ($stats | Where-Object { $_.Boff -ne 0 }).Count
    if ($boffLines -gt $MaxBoffLines) {
        $stressVerdict = 'FAIL'
        $reasons += "RTT 中 boff=1 行数 $boffLines > $MaxBoffLines"
    }
    if ($first -and ($last.Tx -le $first.Tx)) {
        $stressVerdict = 'FAIL'
        $reasons += "tx 未持续增长 (首=$($first.Tx) 末=$($last.Tx))"
    }
} else {
    $stressVerdict = 'FAIL'
    $reasons += '无 [T2] tx= 统计行'
}

if ($stressVerdict -eq 'PASS') {
    $reasons += "压力通过: ${RunSeconds}s 内 tx $($first.Tx)→$($last.Tx), fail=$($last.Fail), boff终态=$($last.Boff)"
    $reasons += '满足后续: T2 轮速探测 / can-smoke / USB-CAN 目视 (无电机 rx 可为 0)'
}

$body = @"
GC Logistic Car — CAN 压力测试报告
Time: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
时长: ${RunSeconds}s
Monitor 报告: $($latestReport.FullName)
RTT 日志: $($latestRtt.FullName)
结果: $stressVerdict

--- 门槛 ---
MinTxOk=$MinTxOk  MaxTxFail=$MaxTxFail  MaxBoffLines=$MaxBoffLines

--- 判定 ---
$($reasons -join "`n")

--- RTT 统计采样 ---
首行: $(if ($first) { "tx=$($first.Tx) fail=$($first.Fail) st=$($first.St) boff=$($first.Boff) ESR=0x$($first.Esr)" } else { '无' })
末行: $(if ($last) { "tx=$($last.Tx) fail=$($last.Fail) st=$($last.St) boff=$($last.Boff) ESR=0x$($last.Esr)" } else { '无' })
统计行数: $($stats.Count)

--- 末 8 行 RTT 统计 ---
$(($stats | Select-Object -Last 8 | ForEach-Object { "tx=$($_.Tx) fail=$($_.Fail) st=$($_.St) boff=$($_.Boff) ESR=0x$($_.Esr)" }) -join "`n")

--- 后续流程建议 ---
PASS → 接 USB-CAN 目视 ExtID 0x00000100；接 Emm 0x01 跑 can-smoke (rx>=1)
FAIL → 查接线/STB/终端/模块
"@

Set-Content -Path $stressReport -Value $body -Encoding UTF8
Write-Host ''
Write-Host $body
Write-Host ''

if ($stressVerdict -eq 'PASS') {
    Write-Host "[stress] PASS — $stressReport" -ForegroundColor Green
    exit 0
}
Write-Host "[stress] FAIL — $stressReport" -ForegroundColor Red
exit 1
