# 底盘姿态控制验证脚本
# 分析 RTT 日志，验证 PID 控制效果

param(
    [string]$RttLog = ""
)

$ErrorActionPreference = "Stop"

Write-Host "=== 底盘姿态控制验证 ===" -ForegroundColor Cyan

if (-not $RttLog -or -not (Test-Path $RttLog)) {
    Write-Host "[ERROR] RTT 日志文件不存在: $RttLog" -ForegroundColor Red
    exit 1
}

Write-Host "[INFO] 分析 RTT 日志: $RttLog" -ForegroundColor Green

$content = Get-Content $RttLog -Raw

# 1. 检查启动序列
Write-Host "`n[检查 1/5] 启动序列" -ForegroundColor Yellow
$requiredPatterns = @(
    "[T4] Chassis idle",
    "[T4] Waiting for IMU ready",
    "[T4] IMU ready",
    "[T4] Yaw control started"
)

$allFound = $true
foreach ($pattern in $requiredPatterns) {
    if ($content -match [regex]::Escape($pattern)) {
        Write-Host "  ✓ 找到: $pattern" -ForegroundColor Green
    } else {
        Write-Host "  ✗ 缺失: $pattern" -ForegroundColor Red
        $allFound = $false
    }
}

if (-not $allFound) {
    Write-Host "[FAIL] 启动序列不完整" -ForegroundColor Red
    exit 1
}

# 2. 提取姿态控制数据
Write-Host "`n[检查 2/5] 提取姿态控制数据" -ForegroundColor Yellow
$yawLines = Select-String -Path $RttLog -Pattern "\[T4\] yaw=([-\d.]+) target=([-\d.]+) err=([-\d.]+) wz=([-\d.]+)"

if ($yawLines.Count -eq 0) {
    Write-Host "  ✗ 未找到姿态控制数据" -ForegroundColor Red
    exit 1
}

Write-Host "  ✓ 找到 $($yawLines.Count) 条姿态数据" -ForegroundColor Green

# 3. 解析数据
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

# 4. 分析误差收敛
Write-Host "`n[检查 3/5] 误差收敛分析" -ForegroundColor Yellow

$firstError = [Math]::Abs($yawData[0].Error)
$lastError = [Math]::Abs($yawData[-1].Error)
$maxError = ($yawData | ForEach-Object { [Math]::Abs($_.Error) } | Measure-Object -Maximum).Maximum
$avgError = ($yawData | ForEach-Object { [Math]::Abs($_.Error) } | Measure-Object -Average).Average

Write-Host "  初始误差: $($firstError.ToString('F2'))°" -ForegroundColor Cyan
Write-Host "  最终误差: $($lastError.ToString('F2'))°" -ForegroundColor Cyan
Write-Host "  最大误差: $($maxError.ToString('F2'))°" -ForegroundColor Cyan
Write-Host "  平均误差: $($avgError.ToString('F2'))°" -ForegroundColor Cyan

# 判断收敛性
$converged = $false
if ($yawData.Count -ge 5) {
    $last5Errors = $yawData[-5..-1] | ForEach-Object { [Math]::Abs($_.Error) }
    $last5Avg = ($last5Errors | Measure-Object -Average).Average
    
    if ($last5Avg -lt 5.0) {
        Write-Host "  ✓ 误差已收敛（最后5个点平均 < 5°）" -ForegroundColor Green
        $converged = $true
    } else {
        Write-Host "  ⚠ 误差未充分收敛（最后5个点平均 = $($last5Avg.ToString('F2'))°）" -ForegroundColor Yellow
    }
}

# 5. 分析 PID 输出
Write-Host "`n[检查 4/5] PID 输出分析" -ForegroundColor Yellow

$maxWz = ($yawData | ForEach-Object { [Math]::Abs($_.Wz) } | Measure-Object -Maximum).Maximum
$avgWz = ($yawData | ForEach-Object { [Math]::Abs($_.Wz) } | Measure-Object -Average).Average

Write-Host "  最大角速度补偿: $($maxWz.ToString('F1')) RPM" -ForegroundColor Cyan
Write-Host "  平均角速度补偿: $($avgWz.ToString('F1')) RPM" -ForegroundColor Cyan

if ($maxWz -gt 300.0) {
    Write-Host "  ⚠ PID 输出达到限幅（300 RPM），可能需要调整参数" -ForegroundColor Yellow
} else {
    Write-Host "  ✓ PID 输出在合理范围内" -ForegroundColor Green
}

# 6. 检查异常
Write-Host "`n[检查 5/5] 异常检测" -ForegroundColor Yellow

$forbiddenPatterns = @(
    "HardFault",
    "assert failed",
    "Bus-Off",
    "ERROR"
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

# 7. 生成报告
Write-Host "`n=== 验证结果 ===" -ForegroundColor Cyan

$passed = $allFound -and ($yawData.Count -ge 3) -and -not $hasError

if ($passed) {
    Write-Host "✓ PASS - 姿态控制功能正常" -ForegroundColor Green
    Write-Host "`n建议:" -ForegroundColor Yellow
    
    if (-not $converged) {
        Write-Host "  - 误差未充分收敛，建议增加 Kp 或调整 Ki" -ForegroundColor Yellow
    }
    
    if ($maxWz -gt 250.0) {
        Write-Host "  - PID 输出较大，可能需要降低 Kp 或增加 Kd" -ForegroundColor Yellow
    }
    
    if ($avgError -gt 3.0) {
        Write-Host "  - 平均误差较大，建议检查 IMU 零点或增加 Ki" -ForegroundColor Yellow
    }
    
    exit 0
} else {
    Write-Host "✗ FAIL - 验证未通过" -ForegroundColor Red
    exit 1
}
