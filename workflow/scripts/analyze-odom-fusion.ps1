<#
.SYNOPSIS
    里程计互补滤波验证脚本
.DESCRIPTION
    分析 T3 RTT 输出，验证互补滤波算法的关键指标：
    1. 角度去环（unwrap）是否正常
    2. 打滑检测是否触发
    3. 位姿输出是否连续
    4. 静止漂移测试
.PARAMETER LogFile
    RTT 日志文件路径
.PARAMETER TestType
    测试类型：stationary（静止漂移）、rotation（旋转跟随）、slip（打滑检测）
.EXAMPLE
    .\analyze-odom-fusion.ps1 -LogFile "Logkeeper\rtt-odom-fusion-*.log" -TestType stationary
#>

param(
  [Parameter(Mandatory = $false)]
  [string]$LogFile,
    
  [Parameter(Mandatory = $false)]
  [ValidateSet("stationary", "rotation", "slip", "auto")]
  [string]$TestType = "auto"
)

$ErrorActionPreference = "Stop"

# 如果未指定日志文件，查找最新的
if (-not $LogFile) {
  $LogDir = Join-Path $PSScriptRoot "..\..\Logkeeper"
  $LatestLog = Get-ChildItem -Path $LogDir -Filter "rtt-odom-fusion-*.log" -ErrorAction SilentlyContinue |
  Sort-Object LastWriteTime -Descending |
  Select-Object -First 1
    
  if ($LatestLog) {
    $LogFile = $LatestLog.FullName
    Write-Host "[INFO] 使用最新日志: $($LatestLog.Name)" -ForegroundColor Cyan
  }
  else {
    Write-Host "[ERROR] 未找到日志文件，请先运行验证" -ForegroundColor Red
    exit 1
  }
}

if (-not (Test-Path $LogFile)) {
  Write-Host "[ERROR] 日志文件不存在: $LogFile" -ForegroundColor Red
  exit 1
}

Write-Host "`n========== 里程计互补滤波分析 ==========" -ForegroundColor Green
Write-Host "日志文件: $LogFile"
Write-Host "测试类型: $TestType"
Write-Host "========================================`n" -ForegroundColor Green

# 读取日志
$LogContent = Get-Content $LogFile -Raw

# 提取 T3 输出行
$T3Lines = $LogContent -split "`n" | Where-Object { $_ -match '\[T3\]' }

if ($T3Lines.Count -eq 0) {
  Write-Host "[ERROR] 未找到 T3 输出" -ForegroundColor Red
  exit 1
}

Write-Host "[INFO] 找到 $($T3Lines.Count) 行 T3 输出`n" -ForegroundColor Cyan

# 解析数据（支持新旧两种格式）
$OdomData = @()
foreach ($line in $T3Lines) {
  # 新格式：包含 vx/vy
  if ($line -match 'x=([-\d.]+)\s+y=([-\d.]+)\s+θ=([-\d.]+)°\s+\|\s+vx=([-\d.]+)\s+vy=([-\d.]+)\s+gz=([-\d.]+)\s+\|\s+slip=(\d+)\s+fault=(\d+)') {
    $OdomData += [PSCustomObject]@{
      X           = [double]$matches[1]
      Y           = [double]$matches[2]
      Theta       = [double]$matches[3]
      Vx          = [double]$matches[4]
      Vy          = [double]$matches[5]
      GyroZ       = [double]$matches[6]
      SlipCounter = [int]$matches[7]
      Fault       = [int]$matches[8]
    }
  }
  # 旧格式：不包含 vx/vy
  elseif ($line -match 'x=([-\d.]+)\s+y=([-\d.]+)\s+θ=([-\d.]+)°\s+gz=([-\d.]+)\s+slip=(\d+)\s+fault=(\d+)') {
    $OdomData += [PSCustomObject]@{
      X           = [double]$matches[1]
      Y           = [double]$matches[2]
      Theta       = [double]$matches[3]
      Vx          = 0.0
      Vy          = 0.0
      GyroZ       = [double]$matches[4]
      SlipCounter = [int]$matches[5]
      Fault       = [int]$matches[6]
    }
  }
}

if ($OdomData.Count -eq 0) {
  Write-Host "[ERROR] 未能解析里程计数据" -ForegroundColor Red
  exit 1
}

Write-Host "[INFO] 成功解析 $($OdomData.Count) 个数据点`n" -ForegroundColor Cyan

# 统计分析
$Stats = @{
  ThetaMin    = ($OdomData.Theta | Measure-Object -Minimum).Minimum
  ThetaMax    = ($OdomData.Theta | Measure-Object -Maximum).Maximum
  ThetaRange  = 0
  VxMax       = ($OdomData.Vx | ForEach-Object { [Math]::Abs($_) } | Measure-Object -Maximum).Maximum
  VyMax       = ($OdomData.Vy | ForEach-Object { [Math]::Abs($_) } | Measure-Object -Maximum).Maximum
  SlipEvents  = ($OdomData | Where-Object { $_.SlipCounter -gt 0 }).Count
  FaultEvents = ($OdomData | Where-Object { $_.Fault -eq 1 }).Count
  GyroZMax    = ($OdomData.GyroZ | ForEach-Object { [Math]::Abs($_) } | Measure-Object -Maximum).Maximum
}
# 静止段 θ 可能在 ±180° 附近显示为 364°，用首尾差（归一化）估计漂移
$thetaFirst = $OdomData[0].Theta
$thetaLast = $OdomData[-1].Theta
$thetaDelta = $thetaLast - $thetaFirst
while ($thetaDelta -gt 180.0) { $thetaDelta -= 360.0 }
while ($thetaDelta -lt -180.0) { $thetaDelta += 360.0 }
$Stats.ThetaDelta = [Math]::Abs($thetaDelta)
$Stats.ThetaRange = $Stats.ThetaMax - $Stats.ThetaMin
if ($Stats.ThetaRange -gt 180.0) {
  $Stats.ThetaRange = $Stats.ThetaDelta
}

Write-Host "========== 统计结果 ==========" -ForegroundColor Yellow
Write-Host "数据点数量: $($OdomData.Count)"
Write-Host "角度范围: $($Stats.ThetaMin.ToString('F2'))° ~ $($Stats.ThetaMax.ToString('F2'))° (跨度 = $($Stats.ThetaRange.ToString('F2'))°, 首尾Δ = $($Stats.ThetaDelta.ToString('F3'))°)"
Write-Host "最大角速度: $($Stats.GyroZMax.ToString('F2'))°/s"
Write-Host "最大速度: vx=$($Stats.VxMax.ToString('F3'))m/s, vy=$($Stats.VyMax.ToString('F3'))m/s"
Write-Host "打滑事件: $($Stats.SlipEvents) 次"
Write-Host "故障标志: $($Stats.FaultEvents) 次"
Write-Host "==============================`n" -ForegroundColor Yellow

# 自动判断测试类型
if ($TestType -eq "auto") {
  if ($Stats.ThetaRange -lt 5.0 -and $Stats.GyroZMax -lt 10.0) {
    $TestType = "stationary"
    Write-Host "[INFO] 自动识别为静止漂移测试" -ForegroundColor Cyan
  }
  elseif ($Stats.ThetaRange -gt 90.0) {
    $TestType = "rotation"
    Write-Host "[INFO] 自动识别为旋转跟随测试" -ForegroundColor Cyan
  }
  elseif ($Stats.SlipEvents -gt 0) {
    $TestType = "slip"
    Write-Host "[INFO] 自动识别为打滑检测测试" -ForegroundColor Cyan
  }
  else {
    $TestType = "stationary"
    Write-Host "[INFO] 默认为静止漂移测试" -ForegroundColor Cyan
  }
}

# 根据测试类型进行验证
$TestPassed = $false

switch ($TestType) {
  "stationary" {
    Write-Host "`n========== 静止漂移测试 ==========" -ForegroundColor Green
    Write-Host "验收标准: 角度漂移 ≤ 0.5°（Plan 3.9 要求）"
        
    $drift = $Stats.ThetaDelta
    if ($drift -le 0.5) {
      Write-Host "[PASS] 角度漂移 $($drift.ToString('F3'))° ≤ 0.5°" -ForegroundColor Green
      $TestPassed = $true
    }
    else {
      Write-Host "[FAIL] 角度漂移 $($drift.ToString('F3'))° > 0.5°" -ForegroundColor Red
    }
  }
    
  "rotation" {
    Write-Host "`n========== 旋转跟随测试 ==========" -ForegroundColor Green
    Write-Host "验收标准: 角度变化 > 90°，无故障标志"
        
    $Pass1 = $Stats.ThetaRange -gt 90.0
    $Pass2 = $Stats.FaultEvents -eq 0
        
    if ($Pass1) {
      Write-Host "[PASS] 角度变化 $($Stats.ThetaRange.ToString('F2'))° > 90°" -ForegroundColor Green
    }
    else {
      Write-Host "[FAIL] 角度变化 $($Stats.ThetaRange.ToString('F2'))° ≤ 90°" -ForegroundColor Red
    }
        
    if ($Pass2) {
      Write-Host "[PASS] 无故障标志" -ForegroundColor Green
    }
    else {
      Write-Host "[FAIL] 检测到 $($Stats.FaultEvents) 次故障" -ForegroundColor Red
    }
        
    $TestPassed = $Pass1 -and $Pass2
  }
    
  "slip" {
    Write-Host "`n========== 打滑检测测试 ==========" -ForegroundColor Green
    Write-Host "验收标准: slip_counter > 0，表示检测到打滑"
        
    if ($Stats.SlipEvents -gt 0) {
      Write-Host "[PASS] 检测到 $($Stats.SlipEvents) 次打滑事件" -ForegroundColor Green
      $TestPassed = $true
    }
    else {
      Write-Host "[FAIL] 未检测到打滑事件" -ForegroundColor Red
    }
  }
}

Write-Host "==================================`n" -ForegroundColor Green

# 输出最后几行数据
Write-Host "========== 最后 5 个数据点 ==========" -ForegroundColor Cyan
$OdomData | Select-Object -Last 5 | Format-Table -AutoSize
Write-Host "====================================`n" -ForegroundColor Cyan

# 返回结果
if ($TestPassed) {
  Write-Host "[SUCCESS] 互补滤波验证通过" -ForegroundColor Green
  exit 0
}
else {
  Write-Host "[FAILED] 互补滤波验证失败" -ForegroundColor Red
  exit 1
}
