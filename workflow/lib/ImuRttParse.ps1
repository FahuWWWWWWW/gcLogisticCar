#requires -Version 5.0
<#
  解析 RTT 中 [T1] IMU 行（兼容 float 新格式与 yaw_cdeg 旧格式）
#>

function Get-ImuYawDeltaDeg {
    param(
        [double]$FromDeg,
        [double]$ToDeg
    )
    $d = $ToDeg - $FromDeg
    while ($d -gt 180.0) { $d -= 360.0 }
    while ($d -lt -180.0) { $d += 360.0 }
    return $d
}

function ConvertFrom-ImuT1Line {
    param([string]$Line)

    if ([string]::IsNullOrWhiteSpace($Line) -or ($Line -notmatch '\[T1\]')) {
        return $null
    }

    $o = [ordered]@{ Raw = $Line; Ticks = [DateTime]::UtcNow.Ticks }

    if ($Line -match '\[T1\] IMU ok') { $o.BootOk = $true }
    if ($Line -match 'IMU init FAILED') { $o.ImuFailed = $true }

    if ($Line -match 'yaw=(-?\d+(?:\.\d+)?)\s*deg\s+cont=(-?\d+(?:\.\d+)?)') {
        $o.YawDeg = [double]$Matches[1]
        $o.YawContDeg = [double]$Matches[2]
        $o.YawCdeg = [int][Math]::Round($o.YawDeg * 100.0)
    }
    elseif ($Line -match 'yaw_cdeg=(-?\d+)') {
        $o.YawCdeg = [int]$Matches[1]
        $o.YawDeg = $o.YawCdeg / 100.0
        $o.YawContDeg = $o.YawDeg
    }

    if ($Line -match 'gz=(-?\d+(?:\.\d+)?)\s*dps') {
        $o.GzDps = [double]$Matches[1]
        $o.GzMdps = [int][Math]::Round($o.GzDps * 1000.0)
    }
    elseif ($Line -match 'gz_mdps=(-?\d+)') {
        $o.GzMdps = [int]$Matches[1]
        $o.GzDps = $o.GzMdps / 1000.0
    }

    if ($Line -match 'raw\(yaw=(-?\d+),gz=(-?\d+)\)') {
        $o.YawRaw = [int]$Matches[1]
        $o.GzRaw = [int]$Matches[2]
    }
    else {
        if ($Line -match 'yaw_raw=(-?\d+)') { $o.YawRaw = [int]$Matches[1] }
        if ($Line -match 'gz_raw=(-?\d+)') { $o.GzRaw = [int]$Matches[1] }
    }

    if ($Line -match 'valid=(\d)') { $o.Valid = [int]$Matches[1] -eq 1 }
    if ($Line -match 'link=(\d)') { $o.Link = [int]$Matches[1] -eq 1 }
    if ($Line -match 'ang=(\d+)') { $o.Ang = [uint64]$Matches[1] }
    if ($Line -match 'gyro=(\d+)') { $o.Gyro = [uint64]$Matches[1] }

    if ($Line -match 'off_yaw=(-?\d+(?:\.\d+)?)\s+off_gz=(-?\d+(?:\.\d+)?)\s+scale=(-?\d+(?:\.\d+)?)') {
        $o.OffYaw = [double]$Matches[1]
        $o.OffGz = [double]$Matches[2]
        $o.Scale = [double]$Matches[3]
    }

    if ($null -ne $o.YawDeg -or $null -ne $o.GzDps -or $o.BootOk -or $o.ImuFailed) {
        return [pscustomobject]$o
    }
    return $null
}

function Read-ImuRttTextLines {
    param([string]$Text)
    $chunks = [regex]::Matches($Text, '\[T1\][^\r\n]*')
    if ($chunks.Count -gt 0) {
        return @($chunks | ForEach-Object { $_.Value })
    }
    return @($Text -split "`r?`n")
}

function Import-ImuRttLog {
    param([string]$LogFile)

    $text = Get-Content -LiteralPath $LogFile -Raw -Encoding UTF8
    $lines = Read-ImuRttTextLines -Text $text
    $parsed = foreach ($ln in $lines) { ConvertFrom-ImuT1Line -Line $ln }
    return @($parsed | Where-Object { $_ })
}

function Measure-ImuRotateCalib {
    param(
        [Parameter(Mandatory)]
        $BaselineSamples,
        [Parameter(Mandatory)]
        $RotateSamples,
        [double]$TargetDeltaDeg = 90.0,
        [double]$MinDeltaDeg = 65.0,
        [double]$MaxDeltaDeg = 115.0,
        [double]$SamplePeriodSec = 0.2
    )

    $result = [ordered]@{
        Pass = $false
        Diagnosis = @()
        BaselineGzMean = 0.0
        BaselineGzStd = 0.0
        DeltaYawDeg = 0.0
        IntegratedGzDeg = 0.0
        GyroScaleEst = 1.0
        GyroOffsetEstDps = 0.0
        YawOffsetEstDeg = 0.0
        GzPeakDps = 0.0
        GzActiveRatio = 0.0
    }

    $baseGz = @($BaselineSamples | Where-Object { $null -ne $_.GzDps } | ForEach-Object { $_.GzDps })
    if ($baseGz.Count -lt 2) {
        $result.Diagnosis += '基准阶段 gz 样本不足（至少 2 条含 gz 的 [T1] 行）'
        return [pscustomobject]$result
    }

    $result.BaselineGzMean = ($baseGz | Measure-Object -Average).Average
    if ($baseGz.Count -gt 1) {
        $var = ($baseGz | ForEach-Object { ($_ - $result.BaselineGzMean) * ($_ - $result.BaselineGzMean) } |
            Measure-Object -Sum).Sum / ($baseGz.Count - 1)
        $result.BaselineGzStd = [Math]::Sqrt([Math]::Max(0.0, $var))
    }

    $rot = @($RotateSamples | Where-Object { $null -ne $_.YawContDeg -or $null -ne $_.YawDeg })
    if ($rot.Count -lt 3) {
        $result.Diagnosis += '旋转阶段 yaw 样本不足'
        return [pscustomobject]$result
    }

    $y0 = if ($null -ne $rot[0].YawContDeg) { $rot[0].YawContDeg } else { $rot[0].YawDeg }
    $y1 = if ($null -ne $rot[-1].YawContDeg) { $rot[-1].YawContDeg } else { $rot[-1].YawDeg }
    $result.DeltaYawDeg = Get-ImuYawDeltaDeg -FromDeg $y0 -ToDeg $y1

  $absDelta = [Math]::Abs($result.DeltaYawDeg)
    if ($absDelta -lt $MinDeltaDeg) {
        $result.Diagnosis += ('转角不足: |{0:F1}|° < {1}°（请顺时针再转大一些）' -f $result.DeltaYawDeg, $MinDeltaDeg)
    }

    $gzSeries = @($RotateSamples | Where-Object { $null -ne $_.GzDps })
    if ($gzSeries.Count -lt 3) {
        $result.Diagnosis += '旋转阶段无 gz 数据：模块可能未输出 0x52 或 valid 长期为 0'
        return [pscustomobject]$result
    }

    $integral = 0.0
    for ($i = 1; $i -lt $gzSeries.Count; $i++) {
        $g0 = $gzSeries[$i - 1].GzDps
        $g1 = $gzSeries[$i].GzDps
        $integral += ($g0 + $g1) * 0.5 * $SamplePeriodSec
    }
    $result.IntegratedGzDeg = $integral
    $result.GzPeakDps = ($gzSeries | ForEach-Object { [Math]::Abs($_.GzDps) } | Measure-Object -Maximum).Maximum
    $active = @($gzSeries | Where-Object { [Math]::Abs($_.GzDps) -gt 2.0 }).Count
    $result.GzActiveRatio = $active / [Math]::Max(1, $gzSeries.Count)

    if ([Math]::Abs($integral) -lt 8.0) {
        $result.Diagnosis += '旋转时 gz 积分过小（|∫gz dt|<8°）：0x52 可能恒为 0 或轴向错误，需 J-Link/模块配置排查'
    }

    if ([Math]::Abs($integral) -gt 1.0) {
        $result.GyroScaleEst = $result.DeltaYawDeg / $integral
    }

    $result.GyroOffsetEstDps = $result.BaselineGzMean
    $result.YawOffsetEstDeg = 0.0

    $scaleOk = ([Math]::Abs($result.GyroScaleEst) -gt 0.25) -and ([Math]::Abs($result.GyroScaleEst) -lt 4.0)
    $agree = $false
    if ([Math]::Abs($integral) -gt 8.0) {
        $err = [Math]::Abs($result.DeltaYawDeg - $integral * $result.GyroScaleEst)
        $agree = ($err -lt 25.0)
    }

    if ($absDelta -ge $MinDeltaDeg -and $absDelta -le $MaxDeltaDeg -and
        ([Math]::Abs($integral) -ge 8.0) -and $scaleOk -and $agree) {
        $result.Pass = $true
        $result.Diagnosis += '标定通过：yaw 转角与 gz 积分一致，已生成 imu_calib_apply.h'
    }
    else {
        if (-not $agree -and ([Math]::Abs($integral) -ge 8.0)) {
            $result.Diagnosis += ('yaw 与 ∫gz 不一致: Δyaw={0:F1}° ∫gz={1:F1}° scale={2:F3}' -f $result.DeltaYawDeg, $result.IntegratedGzDeg, $result.GyroScaleEst)
        }
        if (-not $scaleOk) {
            $result.Diagnosis += ('尺度异常 scale={0:F3}（期望 0.5~2.0）' -f $result.GyroScaleEst)
        }
    }

    return [pscustomobject]$result
}

function Write-ImuCalibHeader {
    param(
        [string]$OutPath,
        [double]$YawOffsetDeg,
        [double]$GyroOffsetDps,
        [double]$GyroScale,
        [string]$Comment = ''
    )

    $lines = @(
        '/** Auto-generated by imu-gyro-calibrate.ps1 — do not edit by hand */'
        '#ifndef IMU_CALIB_APPLY_H'
        '#define IMU_CALIB_APPLY_H'
        ''
    )
    if ($Comment) { $lines += "/* $Comment */" }
    $lines += @(
        ('#define IMU_HOST_YAW_OFFSET_DEG    {0}f' -f ([string]::Format('{0:F6}', $YawOffsetDeg) -replace ',', '.'))
        ('#define IMU_HOST_GYRO_OFFSET_DPS   {0}f' -f ([string]::Format('{0:F6}', $GyroOffsetDps) -replace ',', '.'))
        ('#define IMU_HOST_GYRO_SCALE        {0}f' -f ([string]::Format('{0:F6}', $GyroScale) -replace ',', '.'))
        ''
        '#endif'
        ''
    )
    Set-Content -LiteralPath $OutPath -Value ($lines -join "`n") -Encoding UTF8
}
