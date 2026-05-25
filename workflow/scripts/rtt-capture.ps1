#requires -Version 5.0
<#
.SYNOPSIS
  单独采集 RTT 日志到 Logkeeper（不跑完整验证流水线）。

.PARAMETER Profile
  可选：从档案读取 device / jlink_speed / rtt.tool，省略后使用默认值。

.EXAMPLE
  .\rtt-capture.ps1
  .\rtt-capture.ps1 -TimeoutSeconds 12
  .\rtt-capture.ps1 -Profile boot-smoke -Quiet
#>
[CmdletBinding()]
param(
    [string]$Profile = '',
    [string]$Device = 'STM32F407VE',
    [int]$Speed = 4000,
    [int]$RttChannel = 0,
    [int]$TimeoutSeconds = 15,
    [string]$JLinkRttLogger = 'D:\JLink\JLinkRTTLogger.exe',
    [string]$LogDir = '',
    [switch]$Quiet
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

$repoRoot = Get-WfRepoRoot
if ([string]::IsNullOrWhiteSpace($LogDir)) {
    $LogDir = Join-Path $repoRoot 'Logkeeper'
}
if (-not (Test-Path -LiteralPath $LogDir)) {
    New-Item -ItemType Directory -Path $LogDir -Force | Out-Null
}

# 若指定 Profile，从档案覆盖 RTT 相关参数
if ($Profile) {
    $p = Get-WfProfile -ProfileId $Profile -Preset 'Debug' -Probe 'JLink'
    $rtt = $p.Raw.observability.rtt
    if ($rtt) {
        $Device = $p.Device
        $Speed = $p.JlinkSpeed
        if ($rtt.tool) { $JLinkRttLogger = $rtt.tool }
        if ($null -ne $rtt.channel) { $RttChannel = [int]$rtt.channel }
        if ($rtt.capture_seconds -and $TimeoutSeconds -eq 15) {
            $TimeoutSeconds = [int]$rtt.capture_seconds
        }
    }
    if (-not $Quiet) {
        Write-WfHeader -Title "RTT 采集" -Subtitle "$($p.Title) ($Profile)"
    }
} elseif (-not $Quiet) {
    Write-WfHeader -Title 'RTT 采集' -Subtitle "设备 $Device，${TimeoutSeconds}s"
}

$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$logFile = Join-Path $LogDir "rtt-capture-$timestamp.log"

if (-not (Test-Path -LiteralPath $JLinkRttLogger)) {
    Write-WfFail "找不到 JLinkRTTLogger: $JLinkRttLogger"
    exit 1
}

Write-WfInfo "输出: $logFile"
$session = Start-WfRttCapture -Device $Device -Speed $Speed -Channel $RttChannel `
    -ToolPath $JLinkRttLogger -StdoutLog $logFile

if (-not $session.Started) {
    Write-WfFail $session.Detail
    exit 1
}

for ($i = $TimeoutSeconds; $i -gt 0; $i--) {
    if (-not $Quiet) {
        Write-Host ("  · 采集中 {0,2}s  " -f $i) -NoNewline -ForegroundColor DarkCyan
    }
    Start-Sleep -Seconds 1
}
if (-not $Quiet) { Write-Host '' }

Stop-WfRttCapture -Process $session.Process
$merged = Merge-WfRttLogs -Paths @($logFile) -LogDir $LogDir -Timestamp $timestamp

Write-WfOk "RTT 采集完成"
if ($merged.SeggerCopy) { Write-WfInfo "SEGGER 副本: $($merged.SeggerCopy)" }

@{
    LogFile       = $logFile
    SeggerLogFile = $merged.SeggerCopy
    Timestamp     = $timestamp
    LineCount     = @(($merged.Text -split "`n") | Where-Object { $_.Length -gt 0 }).Count
} | ConvertTo-Json -Compress
