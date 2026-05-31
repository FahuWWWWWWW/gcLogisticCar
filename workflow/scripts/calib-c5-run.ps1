<#
.SYNOPSIS
  C5：1m 闭合 — 编译/烧录/RTT/分析。场地需已贴好 1m 方，车头对准第一条边。
#>
[CmdletBinding()]
param(
    [int]$CaptureSeconds = 120,
    [switch]$SkipBuild,
    [switch]$SkipFlash
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$log = Join-Path $repo 'Logkeeper/calib-c5.log'

Push-Location $repo
try {
    if (-not $SkipBuild) {
        & (Join-Path $PSScriptRoot 'build.ps1') -Preset Debug -CalibC5
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if (-not $SkipFlash) {
        Write-Host '[C5] 将车放在起点角，车头沿第一条边，上电后保持静止至开走...' -ForegroundColor Yellow
        & (Join-Path $PSScriptRoot 'openocd-flash.ps1') -Interface CMSISDAP -AdapterSpeedKhz 1000
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    Write-Host "[C5] RTT ${CaptureSeconds}s -> $log" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'openocd-dap-rtt-capture.ps1') `
        -Seconds $CaptureSeconds -SettleSeconds 0 -ConnectDelaySec 5 -OutLog $log
    & (Join-Path $PSScriptRoot 'analyze-calib-c5.ps1') -LogFile $log
}
finally {
    Pop-Location
}
