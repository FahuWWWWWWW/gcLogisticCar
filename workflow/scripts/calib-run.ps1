<#
.SYNOPSIS
  C4/C5 标定：编译、烧录、RTT 采集、分析。
.PARAMETER Stage
  C4 = eps_v 分档测速；C5 = 1 m 方形闭合（需场地贴线）
.EXAMPLE
  .\workflow\scripts\calib-run.ps1 -Stage C5
  .\workflow\scripts\calib-run.ps1 -Stage C4 -SkipFlash
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('C4', 'C5')]
    [string]$Stage,
    [int]$CaptureSeconds = 0,
    [switch]$SkipBuild,
    [switch]$SkipFlash
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$log = Join-Path $repo "Logkeeper/calib-$($Stage.ToLower()).log"

if ($CaptureSeconds -le 0) {
    $CaptureSeconds = if ($Stage -eq 'C5') { 90 } else { 90 }
}
$connectDelay = if ($Stage -eq 'C5') { 5 } else { 3 }

Push-Location $repo
try {
    if (-not $SkipBuild) {
        $buildArgs = @{ Preset = 'Debug' }
        if ($Stage -eq 'C5') { $buildArgs['CalibC5'] = $true }
        else { $buildArgs['CalibC4'] = $true }
        & (Join-Path $PSScriptRoot 'build.ps1') @buildArgs
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if (-not $SkipFlash) {
        if ($Stage -eq 'C5') {
            Write-Host "[$Stage] 起点角对齐第一条边，上电静止至开走..." -ForegroundColor Yellow
        }
        else {
            Write-Host "[$Stage] 烧录（上电自动分档测速）" -ForegroundColor Yellow
        }
        & (Join-Path $PSScriptRoot 'openocd-flash.ps1') -Interface CMSISDAP -AdapterSpeedKhz 1000
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    Write-Host "[$Stage] RTT ${CaptureSeconds}s -> $log" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'openocd-dap-rtt-capture.ps1') `
        -Seconds $CaptureSeconds -SettleSeconds 0 -ConnectDelaySec $connectDelay -OutLog $log
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    & (Join-Path $PSScriptRoot 'analyze-calib.ps1') -Stage $Stage -LogFile $log
}
finally {
    Pop-Location
}
