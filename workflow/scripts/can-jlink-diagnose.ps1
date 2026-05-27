#requires -Version 5.0
<#
.SYNOPSIS
  CAN 联调 J-Link 诊断：烧录、运行 8s、读 trap/CAN 寄存器/hcan 状态。

.EXAMPLE
  .\can-jlink-diagnose.ps1
#>
[CmdletBinding()]
param(
    [string]$Preset = 'Debug',
    [string]$JLinkExe = 'D:\JLink\JLink.exe',
    [string]$Device = 'STM32F407VE',
    [int]$Speed = 4000,
    [int]$RunMs = 8000
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

$repoRoot = Get-WfRepoRoot
$elf = Join-Path $repoRoot "build\$Preset\gcLogisticCar.elf"
if (-not (Test-Path -LiteralPath $elf)) {
    Write-WfFail "找不到 ELF: $elf（先 cmake --build build/Debug）"
    exit 1
}
if (-not (Test-Path -LiteralPath $JLinkExe)) {
    Write-WfFail "找不到 J-Link: $JLinkExe"
    exit 2
}

function Get-SymAddr {
    param([string]$Sym)
    $line = & arm-none-eabi-nm -g $elf 2>$null | Select-String -Pattern "\s$([regex]::Escape($Sym))$"
    if (-not $line) { return $null }
    return [Convert]::ToUInt32(($line.ToString().Trim() -split '\s+')[0], 16)
}

Write-WfHeader -Title 'CAN J-Link 诊断' -Subtitle $elf

$trapAddr = Get-SymAddr 'g_error_trap_code'
$hcanAddr = Get-SymAddr 'hcan1'

$jlink = @(
    'ExitOnError 1'
    "Device $Device"
    'SelectInterface SWD'
    "Speed $Speed"
    'Connect'
    'R'
    "LoadFile `"$elf`""
    'R'
    'G'
    "Sleep $RunMs"
    'H'
    'WriteHostOnly = 0'
)
if ($trapAddr) { $jlink += "Mem32 0x$($trapAddr.ToString('X8')), 1" }
if ($hcanAddr) { $jlink += "Mem32 0x$($hcanAddr.ToString('X8')), 16" }
$jlink += @(
    'Mem32 0x40006400, 8'
    'Regs'
    'Exit'
)

$tmp = [System.IO.Path]::GetTempFileName() + '.jlink'
Set-Content -Path $tmp -Value $jlink -Encoding ASCII
$out = & $JLinkExe -NoGui 1 -CommandFile $tmp 2>&1 | Out-String
Remove-Item $tmp -Force -ErrorAction SilentlyContinue

Write-Host $out

$trap = if ($out -match '20006AB8 = (\d+)') { $Matches[1] } elseif ($trapAddr -and $out -match "$($trapAddr.ToString('X8')) = (\d+)") { $Matches[1] } else { '?' }
Write-WfInfo "g_error_trap_code = $trap (0=OK; 1=时钟; 2=CAN_Init; 3=Filter; 4=CAN_Start/INAK)"

if ($out -match '40006404 = ([0-9A-Fa-f]+)') {
    $msr = [Convert]::ToUInt32($Matches[1], 16)
    $inak = ($msr -band 1)
    Write-WfInfo ("CAN_MSR=0x{0:X8} INAK={1} (1=仍初始化模式, 0=正常总线)" -f $msr, $inak)
}
if ($out -match '40006418 = ([0-9A-Fa-f]+)') {
    $esr = [Convert]::ToUInt32($Matches[1], 16)
    $boff = ($esr -band 4) -ne 0
    Write-WfInfo ("CAN_ESR=0x{0:X8} BusOff={1}" -f $esr, $boff)
}

Write-WfInfo 'PC 应在 FreeRTOS 任务中；若在 Error_Handler 请查看 trap 与调用栈'
Write-WfInfo '接着运行: .\workflow\scripts\validate.ps1 -Profile can-smoke-tx -Probe JLink'
