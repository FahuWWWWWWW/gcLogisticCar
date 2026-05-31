# 姿态控制实时监控脚本
# 用于观察手动旋转陀螺仪时底盘的响应

param(
  [int]$Duration = 30
)

$ErrorActionPreference = "Stop"

Write-Host "=== 姿态控制实时监控 ===" -ForegroundColor Cyan
Write-Host "持续时间: $Duration 秒" -ForegroundColor Yellow
Write-Host "请手动旋转车体，观察PID响应`n" -ForegroundColor Yellow

# 检查 JLinkRTTLogger
$jlinkRtt = "D:\JLink\JLinkRTTLogger.exe"
if (-not (Test-Path $jlinkRtt)) {
  Write-Host "[ERROR] 未找到 JLinkRTTLogger: $jlinkRtt" -ForegroundColor Red
  exit 1
}

# 输出文件
$timestamp = Get-Date -Format "yyyyMMdd-HHmmss"
$Output = "Logkeeper/monitor-yaw-control-$timestamp.log"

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

Write-Host "`n[实时监控] 姿态控制数据" -ForegroundColor Cyan
Write-Host "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" -ForegroundColor Gray
Write-Host "时间 | 航向角(°) | 目标(°) | 误差(°) | PID补偿(RPM) | 电机速度" -ForegroundColor Yellow
Write-Host "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" -ForegroundColor Gray

$startTime = Get-Date
$lastSize = 0
$lastYaw = 0.0
$lastWz = 0.0

for ($i = 0; $i -lt $Duration; $i++) {
  Start-Sleep -Seconds 1
    
  if (Test-Path $Output) {
    $currentSize = (Get-Item $Output).Length
    if ($currentSize -gt $lastSize) {
      $newContent = Get-Content $Output -Tail 100 -Raw
            
      # 查找最新的姿态数据
      $yawMatch = $null
      if ($newContent -match "\[T4\] yaw=([-\d.]+) target=([-\d.]+) err=([-\d.]+) wz=([-\d.]+)") {
        $yaw = [double]$matches[1]
        $target = [double]$matches[2]
        $error = [double]$matches[3]
        $wz = [double]$matches[4]
        $yawMatch = $true
      }
            
      # 查找电机速度
      $motorSpeed = "N/A"
      if ($newContent -match "\[T4\] SetVel:.*FL=([-\d.]+) FR=([-\d.]+) RL=([-\d.]+) RR=([-\d.]+)") {
        $fl = [double]$matches[1]
        $fr = [double]$matches[2]
        $rl = [double]$matches[3]
        $rr = [double]$matches[4]
        $motorSpeed = "FL=$($fl.ToString('F0')) FR=$($fr.ToString('F0')) RL=$($rl.ToString('F0')) RR=$($rr.ToString('F0'))"
      }
            
      if ($yawMatch) {
        # 根据误差大小选择颜色
        $color = "White"
        $indicator = " "
        if ([Math]::Abs($error) -lt 1.0) {
          $color = "Green"
          $indicator = "✓"
        }
        elseif ([Math]::Abs($error) -lt 3.0) {
          $color = "Yellow"
          $indicator = "○"
        }
        elseif ([Math]::Abs($error) -lt 10.0) {
          $color = "Magenta"
          $indicator = "△"
        }
        else {
          $color = "Red"
          $indicator = "✗"
        }
                
        # 检测旋转方向
        $rotation = ""
        if ($yaw - $lastYaw > 1.0) {
          $rotation = "↻"  # 逆时针
        }
        elseif ($yaw - $lastYaw < -1.0) {
          $rotation = "↺"  # 顺时针
        }
                
        $line = "{0,4}s {1} | {2,9:F2} {3} | {4,7:F2} | {5,7:F2} | {6,12:F1} | {7}" -f `
        ($i + 1), $indicator, $yaw, $rotation, $target, $error, $wz, $motorSpeed
        Write-Host $line -ForegroundColor $color
                
        $lastYaw = $yaw
        $lastWz = $wz
      }
            
      $lastSize = $currentSize
    }
  }
}

# 停止 RTT
Write-Host "`n[INFO] 停止 RTT 采集..." -ForegroundColor Green
Stop-Process -Id $rttProcess.Id -Force -ErrorAction SilentlyContinue

Start-Sleep -Seconds 1

Write-Host "`n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" -ForegroundColor Gray
Write-Host "日志已保存: $Output" -ForegroundColor Green
Write-Host "分析日志: .\workflow\scripts\chassis-yaw-control-verify-simple.ps1 -RttLog $Output" -ForegroundColor Cyan
