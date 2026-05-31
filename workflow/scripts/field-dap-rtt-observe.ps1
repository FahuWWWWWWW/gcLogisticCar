<#
.SYNOPSIS
  现场 DAP-RTT 长时间观测（无门禁，便于肉眼看逆解/里程计日志）。

.DESCRIPTION
  可选烧录后启动 OpenOCD RTT 采集；结束后在终端打印 [T4] IK / yaw / [T3] 行摘要。
  完整日志写入 Logkeeper。

.EXAMPLE
  # 仅采日志（目标已烧录 chassis-ik-field 固件）
  .\workflow\scripts\field-dap-rtt-observe.ps1 -Seconds 120

  # 烧录 + 采集
  .\workflow\scripts\field-dap-rtt-observe.ps1 -Flash -Seconds 120

  # 一键 validate（带门禁）
  .\workflow\scripts\validate.ps1 -Profile chassis-ik-field -Probe DAPLink
#>
[CmdletBinding()]
param(
    [int]$Seconds = 90,
    [int]$SettleSeconds = -1,
    [int]$ConnectDelaySec = 3,
    [int]$SpeedKHz = 1000,
    [switch]$Flash,
    [string]$Preset = 'Debug',
    [string]$ImagePath = 'build/Debug/gcLogisticCar.elf'
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$elfRel = $ImagePath -replace '\\', '/'
if ($Preset -ne 'Debug') {
    $elfRel = "build/$Preset/gcLogisticCar.elf"
}

Push-Location $repoRoot
try {
    $settle = $SettleSeconds
    if ($settle -lt 0) {
        $settle = if ($Flash) { 0 } else { 2 }
    }

    if ($Flash) {
        Write-Host '[observe] 烧录 CMSISDAP（复位后立即 RTT）...' -ForegroundColor Cyan
        & (Join-Path $PSScriptRoot 'openocd-flash.ps1') -Interface CMSISDAP `
            -ImagePath $elfRel -AdapterSpeedKHz $SpeedKHz
        if ($LASTEXITCODE -ne 0) { throw '烧录失败' }
    }

    $ts = Get-Date -Format 'yyyyMMdd-HHmmss'
    $outLog = "Logkeeper/field-observe-$ts.log"
    Write-Host "[observe] RTT ${Seconds}s connect=${ConnectDelaySec}s settle=${settle}s -> $outLog" -ForegroundColor Cyan

    & (Join-Path $PSScriptRoot 'openocd-dap-rtt-capture.ps1') `
        -ImagePath $elfRel -Seconds $Seconds -SettleSeconds $settle `
        -ConnectDelaySec $ConnectDelaySec -SpeedKHz $SpeedKHz -OutLog $outLog
    $capExit = $LASTEXITCODE

    if (-not (Test-Path $outLog)) {
        Write-Host '[observe] 未生成日志' -ForegroundColor Red
        exit 2
    }

    $text = Get-Content $outLog -Raw
    $text = $text -replace "`e\[[0-9;]*[A-Za-z]", ''
    $text = $text -replace '[^\x09\x0A\x0D\x20-\x7E]+(?=\[T)', ''

    Write-Host ''
    Write-Host '--- [T4] IK (最近 12 行) ---' -ForegroundColor Green
    $text -split "`n" | Select-String '\[T4\] IK ' | Select-Object -Last 12 | ForEach-Object { $_.Line }

    Write-Host ''
    Write-Host '--- [T4] yaw (最近 8 行) ---' -ForegroundColor Green
    $text -split "`n" | Select-String '\[T4\] yaw=' | Select-Object -Last 8 | ForEach-Object { $_.Line }

    Write-Host ''
    Write-Host '--- [T3] odom (最近 5 行) ---' -ForegroundColor Green
    $text -split "`n" | Select-String '\[T3\]' | Select-Object -Last 5 | ForEach-Object { $_.Line }

    Write-Host ''
    Write-Host "完整日志: $(Resolve-Path $outLog)" -ForegroundColor Cyan
    exit $capExit
}
finally {
    Pop-Location
}
