<#
.SYNOPSIS
  从 C4 RTT 日志解析 [T3] 的 max(|vx|)、max(|vy|)，推荐 eps_v_mps。
.EXAMPLE
  .\workflow\scripts\analyze-calib-c4.ps1 -LogFile Logkeeper/calib-c4.log
#>
[CmdletBinding()]
param(
    [string]$LogFile = 'Logkeeper/calib-c4.log',
    [double]$EpsScale = 0.3
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not [System.IO.Path]::IsPathRooted($LogFile)) {
    $LogFile = Join-Path $repoRoot ($LogFile -replace '\\', '/')
}
if (-not (Test-Path $LogFile)) { throw "Log not found: $LogFile" }

$text = Get-Content $LogFile -Raw
$text = $text -replace "`e\[[0-9;]*[A-Za-z]", ''

$vxMax = 0.0
$vyMax = 0.0
$n = 0

foreach ($line in ($text -split "`n")) {
    if ($line -notmatch '\[T3\]') { continue }
    if ($line -match 'vx=([-\d.]+).*vy=([-\d.]+)') {
        $vx = [Math]::Abs([double]$matches[1])
        $vy = [Math]::Abs([double]$matches[2])
        if ($vx -gt $vxMax) { $vxMax = $vx }
        if ($vy -gt $vyMax) { $vyMax = $vy }
        $n++
    }
}

if ($n -eq 0) { throw 'No [T3] vx/vy lines in log' }

$vMax = [Math]::Max($vxMax, $vyMax)
$eps = $EpsScale * $vMax

Write-Host ''
Write-Host '========== C4 eps_v 分析 ==========' -ForegroundColor Green
Write-Host "T3 样本行: $n"
Write-Host ("max |vx| = {0:F4} m/s" -f $vxMax)
Write-Host ("max |vy| = {0:F4} m/s" -f $vyMax)
Write-Host ("v_max  = {0:F4} m/s" -f $vMax)
Write-Host ("推荐 eps_v_mps = {0} * v_max = {1:F4} m/s" -f $EpsScale, $eps) -ForegroundColor Cyan
Write-Host '写入 chassis_odom.c: odom->eps_v_mps = ' -NoNewline
Write-Host ("{0:F3}f;" -f $eps) -ForegroundColor Yellow
Write-Host '==================================' -ForegroundColor Green
