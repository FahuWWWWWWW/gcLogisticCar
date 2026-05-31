<#
.SYNOPSIS
  C4：编译标定固件 → 烧录 → RTT 采集 → 分析 eps_v。
.EXAMPLE
  .\workflow\scripts\calib-c4-run.ps1
  .\workflow\scripts\calib-c4-run.ps1 -SkipFlash   # 已烧录
#>
[CmdletBinding()]
param(
    [int]$CaptureSeconds = 90,
    [switch]$SkipBuild,
    [switch]$SkipFlash
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$log = Join-Path $repo 'Logkeeper/calib-c4.log'

Push-Location $repo
try {
    if (-not $SkipBuild) {
        & (Join-Path $PSScriptRoot 'build.ps1') -Preset Debug -CalibC4
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if (-not $SkipFlash) {
        Write-Host '[C4] 烧录（场地留空，上电将自动分档测速）' -ForegroundColor Yellow
        & (Join-Path $PSScriptRoot 'openocd-flash.ps1') -Interface CMSISDAP -AdapterSpeedKhz 1000
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    Write-Host "[C4] RTT ${CaptureSeconds}s -> $log" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'openocd-dap-rtt-capture.ps1') `
        -Seconds $CaptureSeconds -SettleSeconds 0 -ConnectDelaySec 3 -OutLog $log
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    & (Join-Path $PSScriptRoot 'analyze-calib-c4.ps1') -LogFile $log
}
finally {
    Pop-Location
}
