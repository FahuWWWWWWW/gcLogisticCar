<#
.SYNOPSIS
  无线 CMSIS-DAP：OpenOCD RTT-over-SWD 采集（M1）。目标须已运行且 RTT 已初始化。

.NOTES
  - 勿 reset halt：会停住 CPU；仅 init + rtt setup/start + rtt server（目标继续跑）
  - rtt server 会阻塞，不可在其后再跟 resume
  - 从 ELF 解析 _SEGGER_RTT；TCP 19021 读 channel 0

.EXAMPLE
  .\workflow\scripts\openocd-dap-rtt-capture.ps1 -Seconds 45 -SpeedKHz 1000
#>
[CmdletBinding()]
param(
    [int]$Seconds = 30,
    [int]$SpeedKHz = 1000,
    [int]$RttPort = 19021,
    [int]$ConnectDelaySec = 6,
    [string]$ImagePath = 'build/Debug/gcLogisticCar.elf',
    [string]$TargetCfg = 'stm32f4x.cfg',
    [string]$OpenOcdExe = 'openocd',
    [string]$NmExe = 'arm-none-eabi-nm',
    [string]$OutDir = 'Logkeeper'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$elf = Join-Path $repoRoot ($ImagePath -replace '\\', '/')

function Resolve-ToolExe([string]$Name, [string]$Fallback) {
    if ([System.IO.Path]::IsPathRooted($Fallback) -and (Test-Path $Fallback)) { return $Fallback }
    $cmd = Get-Command $Fallback -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "$Name not found: $Fallback"
}

$OpenOcdResolved = Resolve-ToolExe 'OpenOCD' $OpenOcdExe
$NmResolved = Resolve-ToolExe 'arm-none-eabi-nm' $NmExe
if (-not (Test-Path $elf)) { throw "ELF not found: $elf" }

$nmLine = (& $NmResolved $elf 2>&1 | Select-String '_SEGGER_RTT').Line
if (-not $nmLine) { throw "_SEGGER_RTT not in ELF" }
$addrHex = ($nmLine.Trim() -split '\s+')[0]
$rttAddr = if ($addrHex -match '^0x') { $addrHex } else { "0x$addrHex" }

$logDir = Join-Path $repoRoot $OutDir
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$ts = Get-Date -Format 'yyyyMMdd-HHmmss'
$outLog = Join-Path $logDir "openocd-rtt-dap-$ts.log"
$ocdLog = "$outLog.openocd"

Get-Process -Name openocd -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

Write-Host "[dap-rtt] _SEGGER_RTT=$rttAddr speed=${SpeedKHz}kHz port=$RttPort capture=${Seconds}s"

Push-Location $repoRoot
try {
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'

    $rttSetupCmd = "rtt setup $rttAddr 0x20000 {SEGGER RTT}"
    $ocdJob = Start-Job -ScriptBlock {
        param($Exe, $Repo, $Target, $Speed, $SetupCmd, $Port)
        Set-Location $Repo
        & $Exe -f interface/cmsis-dap.cfg -f "target/$Target" `
            -c "adapter speed $Speed" -c init `
            -c $SetupCmd -c 'rtt start' `
            -c "rtt server start $Port 0" 2>&1
    } -ArgumentList $OpenOcdResolved, $repoRoot, $TargetCfg, $SpeedKHz, $rttSetupCmd, $RttPort

    Start-Sleep -Seconds $ConnectDelaySec

    $text = ''
    try {
        $tn = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $RttPort)
        $stream = $tn.GetStream()
        $buf = New-Object byte[] 32768
        $sw = [Diagnostics.Stopwatch]::StartNew()
        while ($sw.Elapsed.TotalSeconds -lt $Seconds) {
            if ($stream.DataAvailable) {
                $n = $stream.Read($buf, 0, $buf.Length)
                if ($n -gt 0) { $text += [Text.Encoding]::UTF8.GetString($buf, 0, $n) }
            } else {
                Start-Sleep -Milliseconds 50
            }
        }
        $tn.Close()
    } catch {
        Write-Host "[dap-rtt] TCP :$RttPort 失败: $_" -ForegroundColor Yellow
    }

    Stop-Job $ocdJob -ErrorAction SilentlyContinue
    $ocdOut = Receive-Job $ocdJob | Out-String
    Remove-Job $ocdJob -Force -ErrorAction SilentlyContinue
    $ErrorActionPreference = $prevEap

    $text | Set-Content -Path $outLog -Encoding UTF8
    $ocdOut | Set-Content -Path $ocdLog -Encoding UTF8

    $hasT2 = $text -match '\[T2\]'
    $cbOk = $ocdOut -match 'Control block found'
    Write-Host "[dap-rtt] bytes=$($text.Length) cb_found=$cbOk hasT2=$hasT2"
    Write-Host "[dap-rtt] log=$outLog"

    if ($hasT2 -and $cbOk) { exit 0 }
    if (-not $cbOk) {
        Write-Host '[dap-rtt] 提示：RTT 控制块全 0 多为未烧录当前 ELF 或目标未运行' -ForegroundColor Yellow
    }
    exit 2
}
finally {
    Pop-Location
}
