#requires -Version 5.0
<#
.SYNOPSIS
  IMU 标定失败时通过 J-Link 读取 g_bsp_imu_dbg 与故障线索。

.EXAMPLE
  .\imu-jlink-diagnose.ps1
  .\imu-jlink-diagnose.ps1 -ElfPath build\Debug\gcLogisticCar.elf
#>
[CmdletBinding()]
param(
    [string]$ElfPath = '',
    [string]$Device = 'STM32F407VE',
    [int]$Speed = 4000,
    [string]$Preset = 'Debug',
    [string]$JLinkExe = 'D:\JLink\JLink.exe'
)

$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

function Get-ElfSymbolAddress {
    param(
        [string]$Elf,
        [string]$Symbol
    )
    $nm = Get-Command arm-none-eabi-nm -ErrorAction SilentlyContinue
    if (-not $nm) {
        return $null
    }
    $line = & arm-none-eabi-nm -g $Elf 2>$null | Select-String -Pattern "\s$([regex]::Escape($Symbol))$"
    if (-not $line) { return $null }
    $tok = ($line.ToString().Trim() -split '\s+')[0]
    return [Convert]::ToUInt32($tok, 16)
}

function Read-JLinkMem32 {
    param(
        [string]$JLink,
        [string]$Device,
        [int]$Speed,
        [uint32]$Address,
        [int]$Count
    )
    $script = @(
        'ExitOnError 1'
        "Device $Device"
        'SelectInterface SWD'
        "Speed $Speed"
        'Connect'
        'H'
        "Mem32 0x$($Address.ToString('X8')), $Count"
        'Exit'
    )
    $tmp = [System.IO.Path]::GetTempFileName() + '.jlink'
    Set-Content -Path $tmp -Value $script -Encoding ASCII
    $out = & $JLink -NoGui 1 -CommandFile $tmp 2>&1 | Out-String
    Remove-Item $tmp -Force -ErrorAction SilentlyContinue
    return $out
}

$repoRoot = Get-WfRepoRoot
if ([string]::IsNullOrWhiteSpace($ElfPath)) {
    $ElfPath = Join-Path $repoRoot "build\$Preset\gcLogisticCar.elf"
}
if (-not (Test-Path -LiteralPath $ElfPath)) {
    Write-WfFail "找不到 ELF: $ElfPath"
    exit 1
}
if (-not (Test-Path -LiteralPath $JLinkExe)) {
    Write-WfFail "找不到 J-Link: $JLinkExe"
    exit 2
}

Write-WfHeader -Title 'IMU J-Link 诊断' -Subtitle $ElfPath

$symAddr = Get-ElfSymbolAddress -Elf $ElfPath -Symbol 'g_bsp_imu_dbg'
if (-not $symAddr) {
    Write-WfWarn '未找到符号 g_bsp_imu_dbg（请用 Debug -g 编译）'
    Write-WfInfo '将仅做连接与 halt 检查'
} else {
    Write-WfInfo "g_bsp_imu_dbg @ 0x$($symAddr.ToString('X8'))"
}

$out = Read-JLinkMem32 -JLink $JLinkExe -Device $Device -Speed $Speed -Address $symAddr -Count 12

Write-Host ''
Write-Host '--- J-Link 原始输出 ---' -ForegroundColor DarkGray
Write-Host $out

if ($symAddr) {
    $hex = [regex]::Matches($out, '\b[0-9A-F]{8}\b') | ForEach-Object { $_.Value }
    if ($hex.Count -ge 12) {
        function U32([int]$i) { return [uint32]::Parse($hex[$i], [System.Globalization.NumberStyles]::HexNumber) }
        function F32([int]$i) {
            $b = [BitConverter]::GetBytes([uint32]::Parse($hex[$i], [System.Globalization.NumberStyles]::HexNumber))
            return [BitConverter]::ToSingle($b, 0)
        }
        Write-Host ''
        Write-Host '--- 解析 g_bsp_imu_dbg（按 BSP_IMU_Dbg_t 顺序，小端）---' -ForegroundColor Yellow
        Write-Host ('  yaw_offset_deg   = {0:F4}' -f (F32 0))
        Write-Host ('  gyro_offset_dps  = {0:F4}' -f (F32 1))
        Write-Host ('  gyro_scale       = {0:F4}' -f (F32 2))
        Write-Host ('  yaw_deg          = {0:F4}' -f (F32 3))
        Write-Host ('  yaw_deg_cont     = {0:F4}' -f (F32 4))
        Write-Host ('  gyro_z_dps       = {0:F4}' -f (F32 5))
        Write-Host ('  last_yaw_raw     = {0}' -f ([int16]$(U32 6 -band 0xFFFF)))
        Write-Host ('  last_gz_raw      = {0}' -f ([int16]$(U32 7 -band 0xFFFF)))
        Write-Host ('  angle_frames     = {0}' -f (U32 8))
        Write-Host ('  gyro_frames      = {0}' -f (U32 9))
        Write-Host ('  checksum_errors  = {0}' -f (U32 10))
        $flags = U32 11
        Write-Host ('  boot_zero_done   = {0}' -f ($flags -band 0xFF))
        Write-Host ('  angle_ok/gyro_ok = {0}/{1}' -f (($flags -shr 8) -band 0xFF), (($flags -shr 16) -band 0xFF))

        if ((U32 9) -eq 0) {
            Write-WfWarn 'gyro_frames=0：未收到 0x52 — 在 Wit 上位机勾选角速度输出'
        }
        if ((F32 5) -eq 0.0 -and ([Math]::Abs((F32 4)) -gt 5.0)) {
            Write-WfWarn 'yaw 在变但 gyro_z_dps=0：典型为仅 0x53 无 0x52 或 Z 轴未接对'
        }
        if (($flags -band 0xFF) -eq 0) {
            Write-WfWarn 'boot_zero_done=0：Init 未完成 boot zero（上电是否在晃？）'
        }
    } else {
        Write-WfWarn 'Mem32 数据不足，目标可能未运行或已 HardFault'
    }
}

Write-Host ''
Write-Host '--- 建议 ---' -ForegroundColor Green
Write-Host '  1. RTT Terminal 4 查看 [T1] yaw/gz 与 raw(yaw,wy)'
Write-Host '  2. 确认模块同时输出 0x52+0x53 @ 100Hz'
Write-Host '  3. 重新运行: .\workflow\scripts\imu-gyro-calibrate.ps1'
Write-Host '  4. Ozone/VSCode 对 imu_on_gyro_frame / imu_on_angle_frame 下断点'

exit 0
