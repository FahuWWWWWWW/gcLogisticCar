<#
.SYNOPSIS
  无线 CMSIS-DAP：SWD attach 稳定性冒烟（建议 adapter speed 1000 kHz）。

.DESCRIPTION
  在 DAP↔PC 为 2.4G 桥接、MCU 侧 SWD 有线的架构下，先验证 OpenOCD 能否反复
  init / halt / resume，再尝试 openocd-dap-rtt-capture.ps1。

.EXAMPLE
  .\workflow\scripts\openocd-dap-attach-test.ps1 -Attempts 10 -SpeedKHz 1000
#>
[CmdletBinding()]
param(
    [int]$Attempts = 5,
    [int]$SpeedKHz = 1000,
    [string]$TargetCfg = 'stm32f4x.cfg',
    [string]$OpenOcdExe = 'openocd',
    [switch]$VerboseLog
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

if (-not [System.IO.Path]::IsPathRooted($OpenOcdExe)) {
    $cmd = Get-Command $OpenOcdExe -ErrorAction SilentlyContinue
    if ($cmd) { $OpenOcdExe = $cmd.Source }
}
if (-not (Test-Path $OpenOcdExe)) {
    throw "OpenOCD not found: $OpenOcdExe"
}

Write-Host "[dap-attach] OpenOCD: $OpenOcdExe"
$prevEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$verLines = & $OpenOcdExe --version 2>&1 | ForEach-Object { "$_" }
$ErrorActionPreference = $prevEap
foreach ($vl in $verLines) { Write-Host "  $vl" }

$scriptBlock = {
    param($Exe, $Speed, $Target, $Repo, $VerboseLog)
    $cmds = @(
        "adapter speed $Speed",
        'init',
        'reset halt',
        'mdw 0xE000ED00',
        'resume',
        'shutdown'
    )
    $args = @('-f', 'interface/cmsis-dap.cfg', '-f', "target/$Target")
    foreach ($c in $cmds) { $args += @('-c', $c) }
    Push-Location $Repo
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        if ($VerboseLog) {
            & $Exe @args 2>&1 | ForEach-Object { "$_" }
        } else {
            $null = & $Exe @args 2>&1
        }
        return $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $prev
        Pop-Location
    }
}

$ok = 0
$fail = 0
$errors = [System.Collections.Generic.List[string]]::new()

Write-Host "[dap-attach] CMSIS-DAP, speed=${SpeedKHz}kHz, attempts=$Attempts"
Write-Host '[dap-attach] 跟车测试时请保持 MCU 上电、SWD 线固定，仅移动 PC 端接收器距离。'

1..$Attempts | ForEach-Object {
    $i = $_
    Write-Host -NoNewline "  try $i/$Attempts ... "
    $code = & $scriptBlock -Exe $OpenOcdExe -Speed $SpeedKHz -Target $TargetCfg -Repo $repoRoot -VerboseLog:$VerboseLog
    if ($code -eq 0) {
        $ok++
        Write-Host 'OK' -ForegroundColor Green
    } else {
        $fail++
        $msg = "exit=$code"
        $errors.Add($msg) | Out-Null
        Write-Host "FAIL ($msg)" -ForegroundColor Red
    }
    Start-Sleep -Milliseconds 300
}

Write-Host ''
Write-Host "[dap-attach] SUMMARY ok=$ok fail=$fail"
if ($fail -gt 0) {
    Write-Host '[dap-attach] 建议：降速到 500kHz、缩短无线距离、排除 USB  hub、关闭并行串口占用 SWD 的工具。' -ForegroundColor Yellow
    exit 1
}

Write-Host '[dap-attach] attach 稳定，可进行 RTT：.\workflow\scripts\openocd-dap-rtt-capture.ps1' -ForegroundColor Green
exit 0
