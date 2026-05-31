<#
.SYNOPSIS
  解析 C5 RTT：闭合误差、每边里程计长度、T3 末段位姿，并输出可回填的尺量指标表。
#>
[CmdletBinding()]
param(
    [string]$LogFile = 'Logkeeper/calib-c5.log',
    [switch]$ExportJson
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (-not [System.IO.Path]::IsPathRooted($LogFile)) {
    $LogFile = Join-Path $repoRoot ($LogFile -replace '\\', '/')
}
if (-not (Test-Path $LogFile)) {
    Write-Error "Log not found: $LogFile"
}

$text = (Get-Content $LogFile -Raw) -replace "`e\[[0-9;]*[A-Za-z]", ''

function Get-MatchVal([string]$Pattern) {
    $m = [regex]::Match($text, $Pattern)
    if ($m.Success) { return $m.Groups[1].Value.Trim() }
    return $null
}

Write-Host ''
Write-Host '========== C5 闭合分析 ==========' -ForegroundColor Green

$legMs = Get-MatchVal 'calib C5 start edge=([\d.]+)m rpm=([\d.]+) leg_ms=(\d+)'
if ($legMs) {
    $m = [regex]::Match($text, 'calib C5 start edge=([\d.]+)m rpm=([\d.]+) leg_ms=(\d+)')
    Write-Host ("计划: 边长 {0} m, RPM {1}, 每边 {2} ms (~{3:N1} s)" -f $m.Groups[1].Value, $m.Groups[2].Value, $m.Groups[3].Value, ([int]$m.Groups[3].Value / 1000.0))
}

foreach ($pat in @(
    @{ L = 'START'; R = 'calib C5 pose START x=([\d.-]+) y=([\d.-]+) yaw=([\d.-]+)' },
    @{ L = 'END  '; R = 'calib C5 pose END   x=([\d.-]+) y=([\d.-]+) yaw=([\d.-]+)' }
)) {
    $m = [regex]::Match($text, $pat.R)
    if ($m.Success) {
        Write-Host ("pose {0}: x={1} y={2} yaw={3}" -f $pat.L, $m.Groups[1].Value, $m.Groups[2].Value, $m.Groups[3].Value)
    }
}

$legs = [regex]::Matches($text, 'calib C5 (leg\d [+-][xy]) odom_len=([\d.NA]+)m?')
if ($legs.Count -gt 0) {
    Write-Host ''
    Write-Host '--- 里程计每边长度 (m) ---' -ForegroundColor Cyan
    $sum = 0.0
    $n = 0
    foreach ($leg in $legs) {
        $name = $leg.Groups[1].Value
        $lenS = $leg.Groups[2].Value
        if ($lenS -ne 'NA') {
            $len = [double]$lenS
            $sum += $len
            $n++
            $ok = ($len -ge 0.95) -and ($len -le 1.05)
            $col = if ($ok) { 'Green' } else { 'Yellow' }
            Write-Host ("  {0,-10} {1:F3} m  (目标 1.00, 95-105 cm)" -f $name, $len) -ForegroundColor $col
        }
        else {
            Write-Host ("  {0,-10} NA" -f $name) -ForegroundColor DarkYellow
        }
    }
    if ($n -gt 0) {
        Write-Host ("  四边均值 {0:F3} m" -f ($sum / $n))
    }
}

$exy = $null
$eyaw = $null
$closurePass = $null
if ($text -match 'calib C5 closure e_xy=([\d.]+)m \(5cm=(\w+)\) e_yaw=([-\d.]+) deg \(2deg=(\w+)\)') {
    $exy = [double]$matches[1]
    $eyaw = [double]$matches[3]
    $closurePass = ($matches[2] -eq 'PASS') -and ($matches[4] -eq 'PASS')
    Write-Host ''
    Write-Host ("e_xy = {0:F3} m ({1} cm)  <=5 cm: {2}" -f $exy, [math]::Round($exy * 100, 1), $matches[2]) `
        -ForegroundColor $(if ($exy -le 0.05) { 'Green' } else { 'Red' })
    Write-Host ("e_yaw = {0:F2} deg  <=2 deg: {1}" -f $eyaw, $matches[4]) `
        -ForegroundColor $(if ([math]::Abs($eyaw) -le 2) { 'Green' } else { 'Red' })
}
elseif ($text -match 'closure e_xy=([\d.]+)m.*e_yaw=([-\d.]+)') {
    $exy = [double]$matches[1]
    $eyaw = [double]$matches[2]
}

$trackScale = Get-MatchVal '\[T3\] Odometry .* track_scale=([\d.]+)'
if ($trackScale) {
    Write-Host ("ODOM_TRACK_SCALE = {0}" -f $trackScale)
}

Write-Host ''
Write-Host '========== 请现场尺量后回填 ==========' -ForegroundColor Yellow
Write-Host @'
复制下面模板发回（单位 cm，保留整数即可）：

C5_run_2:
  tape_leg1_fwd_cm:
  tape_leg2_left_cm:
  tape_leg3_back_cm:
  tape_leg4_right_cm:
  tape_closure_dx_cm:    # 终点相对起点标记，沿第一条边方向
  tape_closure_dy_cm:    # 沿第二条边方向
  notes:                 # 打滑/撞边/未对准等
'@

if ($ExportJson) {
    $out = @{
        log_file = $LogFile
        e_xy_m = $exy
        e_yaw_deg = $eyaw
        odom_closure_pass = $closurePass
        leg_odom_m = @()
    }
    foreach ($leg in $legs) {
        if ($leg.Groups[2].Value -ne 'NA') {
            $out.leg_odom_m += @{ leg = $leg.Groups[1].Value; len_m = [double]$leg.Groups[2].Value }
        }
    }
    $jsonPath = [System.IO.Path]::ChangeExtension($LogFile, '.analysis.json')
    $out | ConvertTo-Json -Depth 4 | Set-Content -Path $jsonPath -Encoding UTF8
    Write-Host "JSON -> $jsonPath" -ForegroundColor DarkGray
}

Write-Host '==================================' -ForegroundColor Green
