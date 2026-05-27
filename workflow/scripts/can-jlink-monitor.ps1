#requires -Version 5.0
<#
.SYNOPSIS
  CAN 联调：编译、烧录、运行中采 RTT、停机读 g_can_bus_monitor / CAN 寄存器，生成报告。

.EXAMPLE
  .\can-jlink-monitor.ps1
#>
[CmdletBinding()]
param(
    [string]$Preset = 'Debug',
    [string]$JLinkExe = 'D:\JLink\JLink.exe',
    [string]$JLinkRttLogger = 'D:\JLink\JLinkRTTLogger.exe',
    [string]$Device = 'STM32F407VE',
    [int]$Speed = 4000,
    [int]$RunSeconds = 18
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

$repoRoot = Get-WfRepoRoot
$elf = Join-Path $repoRoot "build\$Preset\gcLogisticCar.elf"
$logDir = Join-Path $repoRoot 'Logkeeper'
if (-not (Test-Path $logDir)) { New-Item -ItemType Directory -Path $logDir | Out-Null }

function Get-SymAddr {
    param([string]$Sym)
    $line = & arm-none-eabi-nm -g $elf 2>$null | Select-String -Pattern "\s$([regex]::Escape($Sym))$"
    if (-not $line) { return $null }
    return [Convert]::ToUInt32(($line.ToString().Trim() -split '\s+')[0], 16)
}

function Parse-T2Lines {
    param([string]$Text)
    $rows = @()
    foreach ($m in [regex]::Matches($Text, '\[T2\][^\r\n]+')) {
        $rows += $m.Value
    }
    return $rows
}

Write-WfHeader -Title 'CAN J-Link 监听' -Subtitle '烧录 + RTT + 寄存器/监控变量'

if (-not (Test-Path $elf)) {
    Write-WfInfo '编译 Debug...'
    Push-Location $repoRoot
    cmake --build "build\$Preset" 2>&1 | Out-Host
    Pop-Location
}
if (-not (Test-Path $elf)) {
    Write-WfFail "找不到 ELF: $elf"
    exit 1
}

$ts = Get-Date -Format 'yyyyMMdd-HHmmss'
$rttLog = Join-Path $logDir "rtt-can-monitor-$ts.log"
$report = Join-Path $logDir "can-monitor-$ts.txt"

# --- 烧录并运行 ---
if (-not (Test-Path $JLinkExe)) {
    Write-WfFail "找不到 J-Link: $JLinkExe"
    exit 2
}

$flashJlink = @(
    'ExitOnError 1'
    "Device $Device"
    'SelectInterface SWD'
    "Speed $Speed"
    'Connect'
    'R'
    "LoadFile `"$elf`""
    'R'
    'G'
    'Exit'
)
$tmpFlash = [System.IO.Path]::GetTempFileName() + '.jlink'
Set-Content -Path $tmpFlash -Value $flashJlink -Encoding ASCII
Write-WfInfo '烧录并启动目标...'
& $JLinkExe -NoGui 1 -CommandFile $tmpFlash 2>&1 | Out-Null
Remove-Item $tmpFlash -Force -ErrorAction SilentlyContinue

# --- RTT 采集（目标继续运行）---
if (-not (Test-Path $JLinkRttLogger)) {
    Write-WfFail "找不到 JLinkRTTLogger: $JLinkRttLogger"
    exit 3
}

Write-WfInfo "RTT 采集 ${RunSeconds}s → $rttLog"
$session = Start-WfRttCapture -Device $Device -Speed $Speed -Channel 0 `
    -ToolPath $JLinkRttLogger -StdoutLog $rttLog
if (-not $session.Started) {
    Write-WfFail $session.Detail
    exit 4
}
Start-Sleep -Seconds $RunSeconds
Stop-WfRttCapture -Process $session.Process
$merged = Merge-WfRttLogs -Paths @($rttLog) -LogDir $logDir -Timestamp $ts
$rttText = $merged.Text

# --- 停机读内存 ---
$monAddr = Get-SymAddr 'g_can_bus_monitor'
$trapAddr = Get-SymAddr 'g_error_trap_code'
$readJlink = @(
    'ExitOnError 1'
    "Device $Device"
    'SelectInterface SWD'
    "Speed $Speed"
    'Connect'
    'H'
)
if ($trapAddr) { $readJlink += "Mem32 0x$($trapAddr.ToString('X8')), 1" }
if ($monAddr) { $readJlink += "Mem32 0x$($monAddr.ToString('X8')), 8" }
$readJlink += @(
    'Mem32 0x40006400, 12'
    'Exit'
)
$tmpRead = [System.IO.Path]::GetTempFileName() + '.jlink'
Set-Content -Path $tmpRead -Value $readJlink -Encoding ASCII
$memOut = & $JLinkExe -NoGui 1 -CommandFile $tmpRead 2>&1 | Out-String
Remove-Item $tmpRead -Force -ErrorAction SilentlyContinue

# --- 解析 ---
$t2Lines = Parse-T2Lines $rttText
$hasProbe = $rttText -match 'CAN probe 500kbps'
$hasStarted = $rttText -match 'CAN bus started'
$hasStartFail = $rttText -match 'CAN StartBus FAILED'
$txLines = $t2Lines | Where-Object { $_ -match 'tx=' }
$lastTx = if ($txLines.Count -gt 0) { $txLines[-1] } else { '(无)' }

$mon = @{ }
if ($monAddr -and $memOut -match "$($monAddr.ToString('X8')) = ([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)") {
    $mon.tx_ok = [Convert]::ToUInt32($Matches[1], 16)
    $mon.tx_fail = [Convert]::ToUInt32($Matches[2], 16)
    $mon.rx_frames = [Convert]::ToUInt32($Matches[3], 16)
    $b0 = [Convert]::ToUInt32($Matches[4], 16)
    $mon.hal_state = $b0 -band 0xFF
    $mon.bus_started = ($b0 -shr 8) -band 0xFF
    $mon.inak = ($b0 -shr 16) -band 0xFF
    $mon.bus_off = ($b0 -shr 24) -band 0xFF
}
$monLine2 = [regex]::Match($memOut, "$($monAddr.ToString('X8')) = [0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)")
if ($monLine2.Success) {
    $mon.msr = [Convert]::ToUInt32($monLine2.Groups[1].Value, 16)
    $mon.esr = [Convert]::ToUInt32($monLine2.Groups[2].Value, 16)
    $mon.tsr = [Convert]::ToUInt32($monLine2.Groups[3].Value, 16)
}
if ($memOut -match '40006404 = ([0-9A-Fa-f]+)') { $mon.can_msr = [Convert]::ToUInt32($Matches[1], 16) }
if ($memOut -match '40006408 = ([0-9A-Fa-f]+)') { $mon.can_tsr = [Convert]::ToUInt32($Matches[1], 16) }

$trap = '?'
if ($trapAddr -and $memOut -match "$($trapAddr.ToString('X8')) = (\d+)") { $trap = $Matches[1] }
$trapHelp = '0=未进 Error_Handler; 1=时钟; 2=CAN_Init; 3=Filter; 4=CAN_Start(INAK)'

$verdict = 'FAIL'
$reasons = @()
if ($hasStarted -and $mon.tx_ok -ge 2) {
    $verdict = 'PASS'
    $reasons += 'CAN 已启动且 tx_ok>=2（MCU 侧在发帧）'
} elseif ($hasStarted -and $mon.tx_ok -ge 1) {
    $verdict = 'WARN'
    $reasons += 'CAN 已启动但发送次数偏少，请延长采集或查总线'
} elseif ($hasStartFail -or $mon.hal_state -eq 5 -or $mon.inak -eq 1) {
    $reasons += 'CAN 未离开 Init 或 HAL_STATE_ERROR（外置 1050/接线/STB）'
} elseif (-not $hasProbe) {
    $reasons += 'RTT 未看到 T2 启动行（任务未跑或 RTT 缓冲被覆盖）'
} else {
    $reasons += '未满足预期：需 [T2] CAN bus started 且 tx 递增'
}

$expectNote = @'
预期（无电机）:
  · RTT: [T2] CAN probe 500kbps → [T2] CAN bus started
  · RTT 周期行: tx 递增, fail 不暴走, st=2(LISTENING)
  · 总线（Cangaroo）: 约 1s 一帧 ExtID 0x00000100, 数据含 0x24
  · g_can_bus_monitor: inak=0, hal_state=2, tx_ok>=1
'@

$body = @"
GC Logistic Car — CAN J-Link 监听报告
Time: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
ELF:  $elf
RTT:  $rttLog
结果: $verdict

--- 判定 ---
$($reasons -join "`n")

--- g_error_trap_code ---
$trap  ($trapHelp)

--- g_can_bus_monitor @ $(if ($monAddr) { '0x{0:X8}' -f $monAddr } else { 'N/A' }) ---
$(if ($mon.Count -gt 0) {
@(
  "tx_ok       = $($mon.tx_ok)",
  "tx_fail     = $($mon.tx_fail)",
  "rx_frames   = $($mon.rx_frames)",
  "hal_state   = $($mon.hal_state)  (1=READY 2=LISTENING 5=ERROR)",
  "bus_started = $($mon.bus_started)",
  "inak        = $($mon.inak)  (0=已出 Init)",
  "bus_off     = $($mon.bus_off)",
  "MSR/ESR/TSR (snap) = 0x$('{0:X8}' -f $mon.msr) / 0x$('{0:X8}' -f $mon.esr) / 0x$('{0:X8}' -f $mon.tsr)",
  "CAN1->MSR/TSR     = 0x$('{0:X8}' -f $(if ($mon.can_msr) { $mon.can_msr } else { 0 })) / 0x$('{0:X8}' -f $(if ($mon.can_tsr) { $mon.can_tsr } else { 0 }))"
) -join "`n"
} else { '(符号未找到或未读取)' })

--- RTT 关键字 ---
CAN probe 500kbps : $hasProbe
CAN bus started   : $hasStarted
StartBus FAILED   : $hasStartFail
最后一行 T2 统计 : $lastTx

--- RTT [T2] 摘录 (最多 12 行) ---
$((($t2Lines | Select-Object -Last 12) -join "`n"))

--- J-Link Mem32 原始 ---
$memOut

$expectNote
"@

Set-Content -Path $report -Value $body -Encoding UTF8

Write-Host ''
Write-Host $body
Write-Host ''
if ($verdict -eq 'PASS') { Write-WfOk "监听结果: $verdict — $report" }
elseif ($verdict -eq 'WARN') { Write-WfWarn "监听结果: $verdict — $report" }
else { Write-WfFail "监听结果: $verdict — $report" }

exit $(if ($verdict -eq 'FAIL') { 1 } else { 0 })
