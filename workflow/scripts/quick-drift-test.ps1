# 快速静止漂移分析
param([string]$LogFile = "C:\Users\35285\AppData\Roaming\SEGGER\RTTLogger_Channel_Terminal.log")

Write-Host "`n========== 快速静止漂移分析 ==========" -ForegroundColor Green

# 读取最后 3000 行（约 5 分钟数据）
$AllLines = Get-Content $LogFile -Tail 3000 -ErrorAction SilentlyContinue
$T3Lines = $AllLines | Where-Object { $_ -match '\[T3\]' }

Write-Host "找到 $($T3Lines.Count) 行 T3 输出`n" -ForegroundColor Cyan

if ($T3Lines.Count -eq 0) {
    Write-Host "[ERROR] 未找到 T3 输出" -ForegroundColor Red
    exit 1
}

# 解析角度数据
$Angles = @()
foreach ($line in $T3Lines) {
    if ($line -match 'θ=([-\d.]+)°') {
        $Angles += [double]$matches[1]
    }
}

if ($Angles.Count -eq 0) {
    Write-Host "[ERROR] 未能解析角度数据" -ForegroundColor Red
    exit 1
}

# 统计
$ThetaMin = ($Angles | Measure-Object -Minimum).Minimum
$ThetaMax = ($Angles | Measure-Object -Maximum).Maximum
$ThetaRange = $ThetaMax - $ThetaMin
$Duration = $Angles.Count * 0.5  # 每 0.5 秒一个数据点

Write-Host "========== 静止漂移测试结果 ==========" -ForegroundColor Yellow
Write-Host "数据点数: $($Angles.Count)"
Write-Host "测试时长: 约 $([Math]::Round($Duration, 1)) 秒"
Write-Host "角度范围: $($ThetaMin.ToString('F3'))° ~ $($ThetaMax.ToString('F3'))°"
Write-Host "角度漂移: Δθ = $($ThetaRange.ToString('F3'))°"
Write-Host "======================================`n" -ForegroundColor Yellow

# 验收判断
if ($ThetaRange -le 0.5) {
    Write-Host "[PASS] 角度漂移 $($ThetaRange.ToString('F3'))° ≤ 0.5° ✓" -ForegroundColor Green
    Write-Host "符合 Plan 3.9 验收标准" -ForegroundColor Green
    exit 0
} else {
    Write-Host "[FAIL] 角度漂移 $($ThetaRange.ToString('F3'))° > 0.5° ✗" -ForegroundColor Red
    Write-Host "建议: 检查 IMU 校准或调整 α 参数" -ForegroundColor Yellow
    exit 1
}
