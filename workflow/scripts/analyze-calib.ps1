<#
.SYNOPSIS
  解析 C4/C5 RTT 日志。
.PARAMETER Stage
  C4 = eps_v；C5 = 闭合与每边里程计长度
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('C4', 'C5')]
    [string]$Stage,
    [string]$LogFile = '',
    [double]$EpsScale = 0.3,
    [switch]$ExportJson
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not $LogFile) {
    $LogFile = "Logkeeper/calib-$($Stage.ToLower()).log"
}
if (-not [System.IO.Path]::IsPathRooted($LogFile)) {
    $LogFile = Join-Path $repoRoot ($LogFile -replace '\\', '/')
}
if (-not (Test-Path $LogFile)) { throw "Log not found: $LogFile" }

$text = (Get-Content $LogFile -Raw) -replace "`e\[[0-9;]*[A-Za-z]", ''

if ($Stage -eq 'C4') {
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
    Write-Host ("推荐 eps_v_mps = {0:F4} m/s" -f $eps) -ForegroundColor Cyan
    Write-Host '==================================' -ForegroundColor Green
    return
}

function Get-MatchVal([string]$Pattern) {
    $m = [regex]::Match($text, $Pattern)
    if ($m.Success) { return $m.Groups[1].Value.Trim() }
    return $null
}

Write-Host ''
Write-Host '========== C5 闭合分析 ==========' -ForegroundColor Green

$m = [regex]::Match($text, 'calib C5 start edge=(\d+)mm rpm=(\d+) leg_ms=(\d+)')
if ($m.Success) {
    $edge_m = [int]$m.Groups[1].Value / 1000.0
    Write-Host ("计划: 边长 {0:F2} m, RPM {1}, 每边 {2} ms (~{3:N1} s)" -f $edge_m, $m.Groups[2].Value, $m.Groups[3].Value, ([int]$m.Groups[3].Value / 1000.0))
}

foreach ($pat in @(
    @{ L = 'START'; R = 'calib C5 pose START x=([\d.-]+) y=([\d.-]+) yaw=([\d.-]+)' },
    @{ L = 'END  '; R = 'calib C5 pose END   x=([\d.-]+) y=([\d.-]+) yaw=([\d.-]+)' }
)) {
    $pm = [regex]::Match($text, $pat.R)
    if ($pm.Success) {
        Write-Host ("pose {0}: x={1}mm y={2}mm yaw={3}deg" -f $pat.L, $pm.Groups[1].Value, $pm.Groups[2].Value, $pm.Groups[3].Value)
    }
}

function Convert-LenToMeters([string]$val) {
    if ($val -eq 'NA') { return $null }
    if ($val -match '^(\d+)$') { return [int]$val / 1000.0 }
    return [double]$val
}

$legs = [regex]::Matches($text, 'calib C5 (leg\d [+-][xy]) odom_len=([\d.NA]+)')
if ($legs.Count -gt 0) {
    Write-Host ''
    Write-Host '--- 里程计每边长度 (m) ---' -ForegroundColor Cyan
    $sum = 0.0
    $n = 0
    foreach ($leg in $legs) {
        $len = Convert-LenToMeters $leg.Groups[2].Value
        if ($null -ne $len) {
            $sum += $len
            $n++
            $col = if (($len -ge 0.90) -and ($len -le 1.10)) { 'Green' } else { 'Yellow' }
            Write-Host ("  {0,-10} {1:F3} m" -f $leg.Groups[1].Value, $len) -ForegroundColor $col
        }
    }
    if ($n -gt 0) { Write-Host ("  四边均值 {0:F3} m" -f ($sum / $n)) }
}

if ($text -match 'calib C5 closure e_xy=(\d+)mm .* e_yaw=(-?\d+)deg') {
    $exy_m = [int]$matches[1] / 1000.0
    $eyaw_deg = [int]$matches[2]
    Write-Host ''
    Write-Host ("e_xy = {0:F3} m  <=5 cm: {1}" -f $exy_m, $(if ($exy_m -le 0.05) { 'PASS' } else { 'FAIL' })) -ForegroundColor $(if ($exy_m -le 0.05) { 'Green' } else { 'Red' })
    Write-Host ("e_yaw = {0:F2} deg  <=2 deg: {1}" -f $eyaw_deg, $(if ([Math]::Abs($eyaw_deg) -le 2) { 'PASS' } else { 'FAIL' })) -ForegroundColor $(if ([Math]::Abs($eyaw_deg) -le 2) { 'Green' } else { 'Red' })
}

$trackScale = Get-MatchVal '\[T3\] Odometry .* track_scale=([\d.]+)'
if ($trackScale) { Write-Host ("ODOM_TRACK_SCALE = {0}" -f $trackScale) }

if ($ExportJson) {
    $jsonPath = [System.IO.Path]::ChangeExtension($LogFile, '.analysis.json')
    @{ stage = 'C5'; log_file = $LogFile } | ConvertTo-Json | Set-Content -Path $jsonPath -Encoding UTF8
    Write-Host "JSON -> $jsonPath" -ForegroundColor DarkGray
}

Write-Host '==================================' -ForegroundColor Green
