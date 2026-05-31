# 底盘姿态控制验证脚本（简化版，不强制要求启动序列）
# 适用于实车测试场景

param(
    [string]$RttLog = ""
)

$ErrorActionPreference = "Stop"

Write-Host "=== 底盘姿态控制验证（简化版）===" -ForegroundColor Cyan

if (-not $RttLog -or -not (Test-Path $RttLog)) {
    Write-Host "[ERROR] RTT 日志文件不存在: $RttLog" -ForegroundColor Red
    exit 1
}

Write-Host "[INFO] 分析 RTT 日志: $RttLog" -ForegroundColor Green

$content = Get-Content $RttLog -Raw

# 1. 提取姿态控制数据
Write-Host "`n[检查 1/3] 提取姿态控制数据" -ForegroundColor Yellow
$yawLines = Select-String -Path $RttLog -Pattern "\[T4\] yaw=([-\d.]+) target=([-\d.]+) err=([-\d.]+) wz=([-\d.]+)"

if ($yawLines.Count -eq 0) {
    Write-Host "  ✗ 未找到姿态控制数据" -ForegroundColor Red
    exit 1
}

Write-Host "  ✓ 找到 $($yawLines.Count) 条姿态数据" -ForegroundColor Green

# 2. 解析数据
$yawData = @()
foreach ($line in $yawLines) {
    if ($line.Line -match "yaw=([-\d.]+) target=([-\d.]+) err=([-\d.]+) wz=([-\d.]+)") {
        $yawData += [PSCustomObject]@{
            Yaw = [double]$matches[1]
            Target = [double]$matches[2]
            Error = [double]$matches[3]
            Wz = [double]$matches[4]
        }
    }
}

if ($yawData.Count -lt 3) {
    Write-Host "  ✗ 数据点不足（需要至少 3 个）" -ForegroundColor Red
    exit 1
}

Write-Host "  ✓ 成功解析 $($yawData.Count) 个数据点" -ForegroundColor Green

# 3. 分析误差和PID输出
Write-Host "`n[检查 2/3] 数据分析" -ForegroundColor Yellow

$errors = $yawData | ForEach-Object { [Math]::Abs($_.Error) }
$wzs = $yawData | ForEach-Object { [Math]::Abs($_.Wz) }

$avgError = ($errors | Measure-Object -Average).Average
$maxError = ($errors | Measure-Object -Maximum).Maximum
$minError = ($errors | Measure-Object -Minimum).Minimum

$avgWz = ($wzs | Measure-Object -Average).Average
$maxWz = ($wzs | Measure-Object -Maximum).Maximum

Write-Host "  误差统计:" -ForegroundColor Cyan
Write-Host "    平均: $($avgError.ToString('F2'))°" -ForegroundColor White
Write-Host "    最大: $($maxError.ToString('F2'))°" -ForegroundColor White
Write-Host "    最小: $($minError.ToString('F2'))°" -ForegroundColor White

Write-Host "  PID 输出:" -ForegroundColor Cyan
Write-Host "    平均: $($avgWz.ToString('F1')) RPM" -ForegroundColor White
Write-Host "    最大: $($maxWz.ToString('F1')) RPM" -ForegroundColor White

# 显示数据表格
Write-Host "`n  数据详情:" -ForegroundColor Cyan
Write-Host "  序号 | 航向角(°) | 目标(°) | 误差(°) | 补偿(RPM)" -ForegroundColor Yellow
Write-Host "  -----|-----------|---------|---------|----------" -ForegroundColor Yellow
for ($i = 0; $i -lt $yawData.Count; $i++) {
    $d = $yawData[$i]
    $color = "White"
    if ([Math]::Abs($d.Error) -lt 1.0) {
        $color = "Green"
    } elseif ([Math]::Abs($d.Error) -lt 3.0) {
        $color = "Yellow"
    } else {
        $color = "Red"
    }
    $line = "  {0,4} | {1,9:F2} | {2,7:F2} | {3,7:F2} | {4,8:F1}" -f ($i + 1), $d.Yaw, $d.Target, $d.Error, $d.Wz
    Write-Host $line -ForegroundColor $color
}

# 4. 检查异常
Write-Host "`n[检查 3/3] 异常检测" -ForegroundColor Yellow

$forbiddenPatterns = @(
    "HardFault",
    "assert failed",
    "Bus-Off"
)

$hasError = $false
foreach ($pattern in $forbiddenPatterns) {
    if ($content -match [regex]::Escape($pattern)) {
        Write-Host "  ✗ 发现异常: $pattern" -ForegroundColor Red
        $hasError = $true
    }
}

if (-not $hasError) {
    Write-Host "  ✓ 未发现异常" -ForegroundColor Green
}

# 5. 生成报告
Write-Host "`n=== 验证结果 ===" -ForegroundColor Cyan

$passed = ($yawData.Count -ge 3) -and -not $hasError

if ($passed) {
    Write-Host "✓ PASS - 姿态控制功能正常" -ForegroundColor Green
    
    Write-Host "`n性能评估:" -ForegroundColor Yellow
    
    if ($avgError -lt 1.0) {
        Write-Host "  ✓ 平均误差优秀（< 1°）" -ForegroundColor Green
    } elseif ($avgError -lt 3.0) {
        Write-Host "  ✓ 平均误差良好（< 3°）" -ForegroundColor Green
    } else {
        Write-Host "  ⚠ 平均误差较大（≥ 3°）" -ForegroundColor Yellow
    }
    
    if ($maxWz -lt 100.0) {
        Write-Host "  ✓ PID 输出合理（< 100 RPM）" -ForegroundColor Green
    } elseif ($maxWz -lt 250.0) {
        Write-Host "  ✓ PID 输出正常（< 250 RPM）" -ForegroundColor Green
    } else {
        Write-Host "  ⚠ PID 输出较大（≥ 250 RPM）" -ForegroundColor Yellow
    }
    
    # 检查收敛性
    if ($yawData.Count -ge 5) {
        $last5Errors = $yawData[-5..-1] | ForEach-Object { [Math]::Abs($_.Error) }
        $last5Avg = ($last5Errors | Measure-Object -Average).Average
        
        if ($last5Avg -lt 2.0) {
            Write-Host "  ✓ 误差收敛良好（最后5点平均 < 2°）" -ForegroundColor Green
        } elseif ($last5Avg -lt 5.0) {
            Write-Host "  ✓ 误差收敛正常（最后5点平均 < 5°）" -ForegroundColor Green
        } else {
            Write-Host "  ⚠ 误差未充分收敛（最后5点平均 ≥ 5°）" -ForegroundColor Yellow
        }
    }
    
    exit 0
} else {
    Write-Host "✗ FAIL - 验证未通过" -ForegroundColor Red
    exit 1
}
