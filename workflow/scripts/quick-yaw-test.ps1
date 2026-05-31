# 快速姿态控制测试（实车调试用）
# 简化版验证，只检查关键指标

param(
  [int]$Duration = 10,
  [string]$Output = ""
)

$ErrorActionPreference = "Stop"

Write-Host "=== 快速姿态控制测试 ===" -ForegroundColor Cyan
Write-Host "持续时间: $Duration 秒" -ForegroundColor Yellow
Write-Host "按 Ctrl+C 可提前终止`n" -ForegroundColor Yellow

# 确定输出文件
if (-not $Output) {
  $timestamp = Get-Date -Format "yyyyMMdd-HHmmss"
  $Output = "Logkeeper/quick-yaw-test-$timestamp.log"
}

# 检查 JLinkRTTLogger
$jlinkRtt = "D:\JLink\JLinkRTTLogger.exe"
if (-not (Test-Path $jlinkRtt)) {
  Write-Host "[ERROR] 未找到 JLinkRTTLogger: $jlinkRtt" -ForegroundColor Red
  exit 1
}

# 启动 RTT 采集
Write-Host "[INFO] 启动 RTT 采集..." -ForegroundColor Green
$rttArgs = @(
  "-Device", "STM32F407VE",
  "-If", "SWD",
  "-Speed", "4000",
  "-RTTChannel", "0",
  $Output
)

$rttProcess = Start-Process -FilePath $jlinkRtt -ArgumentList $rttArgs -PassThru -WindowStyle Minimized

Start-Sleep -Seconds 2

# 实时监控
Write-Host "`n[监控] 实时数据（每秒刷新）" -ForegroundColor Cyan
Write-Host "时间(s) | 航向角(°) | 目标(°) | 误差(°) | 补偿(RPM)" -ForegroundColor Yellow
Write-Host "--------|-----------|---------|---------|----------" -ForegroundColor Yellow

$startTime = Get-Date
$lastSize = 0
$dataPoints = @()

for ($i = 0; $i -lt $Duration; $i++) {
  Start-Sleep -Seconds 1
    
  if (Test-Path $Output) {
    $currentSize = (Get-Item $Output).Length
    if ($currentSize -gt $lastSize) {
      $newContent = Get-Content $Output -Tail 50 -Raw
            
      # 查找最新的姿态数据
      if ($newContent -match "\[T4\] yaw=([-\d.]+) target=([-\d.]+) err=([-\d.]+) wz=([-\d.]+)") {
        $yaw = [double]$matches[1]
        $target = [double]$matches[2]
        $error = [double]$matches[3]
        $wz = [double]$matches[4]
                
        $dataPoints += [PSCustomObject]@{
          Time   = $i + 1
          Yaw    = $yaw
          Target = $target
          Error  = $error
          Wz     = $wz
        }
                
        # 根据误差大小选择颜色
        $color = "White"
        if ([Math]::Abs($error) -lt 2.0) {
          $color = "Green"
        }
        elseif ([Math]::Abs($error) -lt 5.0) {
          $color = "Yellow"
        }
        else {
          $color = "Red"
        }
                
        $line = "{0,7} | {1,9:F2} | {2,7:F2} | {3,7:F2} | {4,8:F1}" -f ($i + 1), $yaw, $target, $error, $wz
        Write-Host $line -ForegroundColor $color
      }
            
      $lastSize = $currentSize
    }
  }
}

# 停止 RTT
Write-Host "`n[INFO] 停止 RTT 采集..." -ForegroundColor Green
Stop-Process -Id $rttProcess.Id -Force -ErrorAction SilentlyContinue

Start-Sleep -Seconds 1

# 快速分析
Write-Host "`n=== 快速分析 ===" -ForegroundColor Cyan

if ($dataPoints.Count -eq 0) {
  Write-Host "[ERROR] 未采集到数据，请检查：" -ForegroundColor Red
  Write-Host "  1. J-Link 是否连接" -ForegroundColor Yellow
  Write-Host "  2. 固件是否正常运行" -ForegroundColor Yellow
  Write-Host "  3. RTT 是否配置正确" -ForegroundColor Yellow
  exit 1
}

Write-Host "采集到 $($dataPoints.Count) 个数据点`n" -ForegroundColor Green

# 计算统计量
$errors = $dataPoints | ForEach-Object { [Math]::Abs($_.Error) }
$wzs = $dataPoints | ForEach-Object { [Math]::Abs($_.Wz) }

$avgError = ($errors | Measure-Object -Average).Average
$maxError = ($errors | Measure-Object -Maximum).Maximum
$minError = ($errors | Measure-Object -Minimum).Minimum

$avgWz = ($wzs | Measure-Object -Average).Average
$maxWz = ($wzs | Measure-Object -Maximum).Maximum

Write-Host "误差统计:" -ForegroundColor Yellow
Write-Host "  平均: $($avgError.ToString('F2'))°" -ForegroundColor Cyan
Write-Host "  最大: $($maxError.ToString('F2'))°" -ForegroundColor Cyan
Write-Host "  最小: $($minError.ToString('F2'))°" -ForegroundColor Cyan

Write-Host "`nPID 输出:" -ForegroundColor Yellow
Write-Host "  平均: $($avgWz.ToString('F1')) RPM" -ForegroundColor Cyan
Write-Host "  最大: $($maxWz.ToString('F1')) RPM" -ForegroundColor Cyan

# 判断
Write-Host "`n=== 评估 ===" -ForegroundColor Cyan

$issues = @()

if ($avgError -gt 5.0) {
  $issues += "平均误差过大（> 5°），建议增加 Kp 或 Ki"
}

if ($maxError -gt 10.0) {
  $issues += "最大误差过大（> 10°），检查 IMU 零点或机械结构"
}

if ($maxWz -gt 250.0) {
  $issues += "PID 输出过大（> 250 RPM），建议降低 Kp"
}

if ($dataPoints.Count -ge 5) {
  $last5Errors = $dataPoints[-5..-1] | ForEach-Object { [Math]::Abs($_.Error) }
  $last5Avg = ($last5Errors | Measure-Object -Average).Average
    
  if ($last5Avg -gt 5.0) {
    $issues += "误差未收敛（最后5点平均 > 5°），增加 Kp 或 Ki"
  }
}

if ($issues.Count -eq 0) {
  Write-Host "✓ 姿态控制正常" -ForegroundColor Green
}
else {
  Write-Host "⚠ 发现以下问题:" -ForegroundColor Yellow
  foreach ($issue in $issues) {
    Write-Host "  - $issue" -ForegroundColor Yellow
  }
}

Write-Host "`n日志已保存: $Output" -ForegroundColor Green
Write-Host "完整分析: .\workflow\scripts\chassis-yaw-control-verify.ps1 -RttLog $Output" -ForegroundColor Cyan
