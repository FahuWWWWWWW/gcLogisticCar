#requires -Version 5.0
<#
.SYNOPSIS
  HWT101 角度回传交互验证：编译烧录 + RTT 实时监控 + 提示旋转约 90°。

.DESCRIPTION
  阶段：
    1) 等待 IMU 链路 valid=1
    2) 采集静止基准 yaw
    3) 终端提示绕 Z 轴旋转约 90°
    4) 检测 yaw 变化量是否达到阈值

.EXAMPLE
  .\imu-rotate-verify.ps1
  .\imu-rotate-verify.ps1 -SkipBuild -SkipFlash
  .\validate.ps1 -Profile imu-rotate -Probe JLink
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Preset = 'Debug',
    [ValidateSet('JLink', 'STLink', 'DAPLink')]
    [string]$Probe = 'JLink',
    [int]$SettleSeconds = 6,
    [int]$MinRotateCdeg = 7000,
    [int]$TargetRotateCdeg = 9000,
    [int]$LinkTimeoutSec = 45,
    [int]$RotateTimeoutSec = 60,
    [int]$BaselineSamples = 5,
    [switch]$SkipBuild,
    [switch]$SkipFlash
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

function Write-ImuBanner {
    param([string]$Text, [string]$Color = 'Yellow')
    Write-Host ''
    Write-Host ('─' * 56) -ForegroundColor DarkGray
    Write-Host "  $Text" -ForegroundColor $Color
    Write-Host ('─' * 56) -ForegroundColor DarkGray
    Write-Host ''
}

function Get-ImuYawDeltaCdeg {
    param([int]$From, [int]$To)
    $d = $To - $From
    while ($d -gt 18000) { $d -= 36000 }
    while ($d -lt -18000) { $d += 36000 }
    return [Math]::Abs($d)
}

function ConvertFrom-ImuRttLine {
    param([string]$Line)
    if ([string]::IsNullOrWhiteSpace($Line)) { return $null }

    $item = [ordered]@{ Raw = $Line }

    if ($Line -match '\[T1\] IMU ok USART2 115200') {
        $item.ImuOk = $true
    }
    if ($Line -match '\[T1\] IMU init FAILED') {
        $item.ImuFailed = $true
    }
    if ($Line -match 'yaw_cdeg=(-?\d+)') {
        $item.YawCdeg = [int]$Matches[1]
    }
    if ($Line -match 'valid=1') {
        $item.Valid = $true
    }
    if ($Line -match 'valid=0') {
        $item.Valid = $false
    }
    if ($Line -match 'rxB=(\d+)') {
        $item.RxBytes = [int]$Matches[1]
    }

    if ($item.ImuOk -or $null -ne $item.YawCdeg -or $item.ImuFailed) {
        return [pscustomobject]$item
    }
    return $null
}

function Read-ImuRttTailLines {
    param(
        [string[]]$Paths,
        [ref]$ByteOffsets
    )
    $out = @()
    for ($i = 0; $i -lt $Paths.Count; $i++) {
        $path = $Paths[$i]
        if (-not $path -or -not (Test-Path -LiteralPath $path)) { continue }
        try {
            $fs = [System.IO.File]::Open($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            $start = [int64]$ByteOffsets.Value[$i]
            if ($start -gt $fs.Length) { $start = 0 }
            [void]$fs.Seek($start, [System.IO.SeekOrigin]::Begin)
            $reader = New-Object System.IO.StreamReader($fs)
            while ($null -ne ($line = $reader.ReadLine())) {
                $out += $line
            }
            $ByteOffsets.Value[$i] = $fs.Position
            $reader.Dispose()
            $fs.Dispose()
        } catch {
            # 文件可能被 RTT Logger 占用，下一轮再读
        }
    }
    return $out
}

function Format-YawDeg {
    param([int]$Cdeg)
    return ('{0:F2}' -f ($Cdeg / 100.0))
}

$repoRoot = Get-WfRepoRoot
Push-Location $repoRoot
$logDir = Join-Path $repoRoot 'Logkeeper'
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (-not (Test-Path -LiteralPath $logDir)) {
    New-Item -ItemType Directory -Path $logDir -Force | Out-Null
}

$p = Get-WfProfile -ProfileId 'imu-smoke' -Preset $Preset -Probe $Probe
$rttTool = if ($p.Raw.observability.rtt.tool) { $p.Raw.observability.rtt.tool } else { 'D:\JLink\JLinkRTTLogger.exe' }
$rttChannel = if ($null -ne $p.Raw.observability.rtt.channel) { [int]$p.Raw.observability.rtt.channel } else { 0 }

Write-WfHeader -Title 'IMU 角度回传 · 90° 旋转验证' -Subtitle '实时监控 RTT，终端提示何时旋转'

# --- 编译 / 烧录 ---
$elfRel = $p.ElfRelative
try {
if (-not $SkipBuild) {
    Write-WfPhase -Index 1 -Total 3 -Name '编译固件'
    $buildScript = Join-Path $PSScriptRoot 'build.ps1'
    $code = Invoke-WfNativeScript -ScriptPath $buildScript -ArgumentList @{ Preset = $Preset }
    if ($code -ne 0) {
        Write-WfFail "编译失败 exit=$code"
        exit 1
    }
    if (-not (Test-Path -LiteralPath $p.ElfFull)) {
        Write-WfFail "编译后找不到 ELF: $($p.ElfFull)"
        exit 1
    }
    Write-WfOk '编译完成'
} else {
    Write-WfInfo '跳过编译 (-SkipBuild)'
}

if (-not $SkipFlash) {
    Write-WfPhase -Index 2 -Total 3 -Name "烧录固件 ($Probe)"
    if ($Probe -eq 'JLink') {
        $flashScript = Join-Path $PSScriptRoot 'flash.ps1'
        $code = Invoke-WfNativeScript -ScriptPath $flashScript -ArgumentList @{
            ElfPath = $elfRel
            Device  = $p.Device
            Speed   = $p.JlinkSpeed
        }
    } else {
        Write-WfWarn "当前脚本仅封装 J-Link 烧录；请手动烧录或改用 -SkipFlash"
        $code = 0
    }
    if ($code -ne 0) {
        Write-WfFail "烧录失败 exit=$code"
        exit 2
    }
    Write-WfOk '烧录完成'
} else {
    Write-WfInfo '跳过烧录 (-SkipFlash)'
}


Write-WfPhase -Index 3 -Total 3 -Name 'RTT 监控 + 旋转交互'

$rttStdout = Join-Path $logDir "rtt-imu-rotate-$timestamp.log"
$seggerLog = Join-Path $env:APPDATA 'SEGGER\RTTLogger_Channel_Terminal.log'

if (-not (Test-Path -LiteralPath $rttTool)) {
    Write-WfFail "找不到 JLinkRTTLogger: $rttTool"
    exit 3
}

# 清空旧 SEGGER 日志，避免误判
if (Test-Path -LiteralPath $seggerLog) {
    Set-Content -LiteralPath $seggerLog -Value '' -Encoding UTF8
}

$rttSession = Start-WfRttCapture -Device $p.Device -Speed $p.JlinkSpeed -Channel $rttChannel `
    -ToolPath $rttTool -StdoutLog $rttStdout

if (-not $rttSession.Started) {
    Write-WfFail $rttSession.Detail
    exit 3
}

Write-WfInfo "RTT 已启动；等待 ${SettleSeconds}s 完成 IMU 初始化..."
Write-ImuBanner '阶段 1/3：等待陀螺仪数据链路（请勿转动）' 'Cyan'

$watchPaths = @($rttStdout, $seggerLog)
$offsets = @(0L, 0L)

$phase = 'link'
$baselineYaw = $null
$baselineList = [System.Collections.Generic.List[int]]::new()
$promptSent = $false
$maxDelta = 0
$lastYaw = $null
$lastRx = 0
$linkStart = Get-Date
$rotateStart = $null
$lastLinkHintSec = -1
$lastRotatePrint = [DateTime]::MinValue
$reportLines = [System.Collections.Generic.List[string]]::new()

function Add-Report([string]$s) {
    $script:reportLines.Add("$(Get-Date -Format 'HH:mm:ss') $s")
}

try {
    while ($true) {
        $lines = Read-ImuRttTailLines -Paths $watchPaths -ByteOffsets ([ref]$offsets)
        foreach ($line in $lines) {
            $ev = ConvertFrom-ImuRttLine -Line $line
            if (-not $ev) { continue }

            if ($ev.ImuFailed) {
                Write-WfFail '固件报告 [T1] IMU init FAILED'
                Add-Report 'FAIL: IMU init FAILED'
                exit 4
            }

            if ($ev.RxBytes -gt $lastRx) { $script:lastRx = $ev.RxBytes }

            if ($null -ne $ev.YawCdeg -and $ev.Valid) {
                $script:lastYaw = $ev.YawCdeg
            }

            switch ($phase) {
                'link' {
                    if ($ev.ImuOk -or ($null -ne $ev.YawCdeg -and $ev.Valid)) {
                        $phase = 'baseline'
                        Add-Report 'LINK ok'
                        Write-WfOk "链路就绪 rxB=$lastRx"
                        Write-ImuBanner '阶段 2/3：采集静止基准（约 2 秒，请保持陀螺仪不动）' 'Cyan'
                        $script:rotateStart = $null
                    }
                }
                'baseline' {
                    if ($null -ne $ev.YawCdeg -and $ev.Valid) {
                        $baselineList.Add($ev.YawCdeg)
                        $deg = Format-YawDeg $ev.YawCdeg
                        Write-Host ("  · 基准采样 {0}/{1}  yaw={2}°" -f $baselineList.Count, $BaselineSamples, $deg) -ForegroundColor Gray
                        if ($baselineList.Count -ge $BaselineSamples) {
                            $sorted = $baselineList | Sort-Object
                            $mid = [int]$sorted[[int](($sorted.Count - 1) / 2)]
                            $script:baselineYaw = $mid
                            $phase = 'rotate'
                            $script:rotateStart = Get-Date
                            Add-Report "BASELINE yaw_cdeg=$mid"
                            Write-WfOk "基准航向 = $(Format-YawDeg $mid)°"
                            Write-ImuBanner @'
阶段 3/3：请现在将陀螺仪绕竖直轴（Z 轴）旋转约 90°
        · 顺时针或逆时针均可
        · 建议 3~5 秒内转到位后稍停
'@ 'Yellow'
                            try { [Console]::Beep(880, 200); [Console]::Beep(1100, 280) } catch { }
                            $script:promptSent = $true
                        }
                    }
                }
                'rotate' {
                    if ($null -ne $ev.YawCdeg -and $ev.Valid) {
                        $delta = Get-ImuYawDeltaCdeg -From $baselineYaw -To $ev.YawCdeg
                        if ($delta -gt $maxDelta) { $script:maxDelta = $delta }
                        $nowPrint = Get-Date
                        if ((($nowPrint - $lastRotatePrint).TotalMilliseconds -ge 800) -or ($delta -ge $MinRotateCdeg)) {
                            $script:lastRotatePrint = $nowPrint
                            $deg = Format-YawDeg $ev.YawCdeg
                            $ddeg = '{0:F1}' -f ($delta / 100.0)
                            Write-Host ("  · yaw={0}°  相对基准已转 {1}° / 目标 ≥{2}°" -f $deg, $ddeg, ($MinRotateCdeg / 100.0)) -ForegroundColor DarkCyan
                        }
                        if ($delta -ge $MinRotateCdeg) {
                            $phase = 'done'
                            Add-Report "ROTATE ok delta_cdeg=$delta"
                        }
                    }
                }
            }
        }

        if ($phase -eq 'link') {
            $elapsed = ((Get-Date) - $linkStart).TotalSeconds
            if ($elapsed -ge $LinkTimeoutSec) {
                Write-WfFail "超时：${LinkTimeoutSec}s 内未收到 valid=1 的 yaw（rxB=$lastRx）"
                Add-Report 'FAIL: link timeout'
                exit 5
            }
            $hintSec = [int]$elapsed
            if ($hintSec -ge 1 -and $hintSec -ne $lastLinkHintSec -and ($hintSec % 3 -eq 0)) {
                $script:lastLinkHintSec = $hintSec
                Write-Host ("  … 等待中 {0,2}s  rxB={1}  (USART2 115200)" -f $hintSec, $lastRx) -ForegroundColor DarkGray
            }
        }

        if ($phase -eq 'rotate' -and $rotateStart) {
            $elapsed = ((Get-Date) - $rotateStart).TotalSeconds
            if ($elapsed -ge $RotateTimeoutSec) {
                Write-WfFail "超时：${RotateTimeoutSec}s 内转角不足（最大 $(($maxDelta/100.0))°，需要 ≥ $(($MinRotateCdeg/100.0))°）"
                Add-Report "FAIL: rotate timeout max_delta=$maxDelta"
                exit 6
            }
        }

        if ($phase -eq 'done') { break }

        Start-Sleep -Milliseconds 250
    }
}
finally {
    Stop-WfRttCapture -Process $rttSession.Process
}

$targetStr = '{0:F0}' -f ($TargetRotateCdeg / 100.0)
$maxStr = '{0:F1}' -f ($maxDelta / 100.0)
$baseStr = Format-YawDeg $baselineYaw

Write-Host ''
Write-WfOk "角度回传验证通过：基准 ${baseStr}° → 最大变化 ${maxStr}°（阈值 ≥ $(($MinRotateCdeg/100.0))°，参考目标 ${targetStr}°）"

$reportTxt = Join-Path $logDir "verify-imu-rotate-$timestamp.txt"
@(
    'GC Logistic Car — IMU Rotate Verification',
    "Time: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')",
    'Result: PASS',
    "Baseline_yaw_deg: $baseStr",
    "Max_delta_deg: $maxStr",
    "Min_required_deg: $(($MinRotateCdeg/100.0))",
    "Target_deg: $targetStr",
    "RTT_log: $rttStdout",
    '',
    'Timeline:'
) + $reportLines | Set-Content -Path $reportTxt -Encoding UTF8

Write-Host "报告: $reportTxt" -ForegroundColor Cyan
    exit 0

} finally {
    Pop-Location
}
