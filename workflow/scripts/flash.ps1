[CmdletBinding()]
param(
    [string]$Device = 'STM32F407VE',
    [string]$Interface = 'SWD',
    [int]$Speed = 4000,
    [string]$ElfPath = 'build/Debug/gcLogisticCar.elf',
    [string]$JLinkExe = 'D:\JLink\JLink.exe'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if ([System.IO.Path]::IsPathRooted($ElfPath)) {
    $resolvedElf = (Resolve-Path -LiteralPath $ElfPath).Path
} else {
    $resolvedElf = Join-Path $repoRoot $ElfPath
}
$tempScript = Join-Path $env:TEMP 'gcLogisticCar_flash.jlink'

if (-not (Test-Path $JLinkExe)) {
    throw "J-Link executable not found: $JLinkExe"
}

if (-not (Test-Path $resolvedElf)) {
    throw "ELF file not found: $resolvedElf"
}

@(
    'ExitOnError 1'
    "Device $Device"
    "SelectInterface $Interface"
    "Speed $Speed"
    'Connect'
    'R'
    "LoadFile `"$resolvedElf`""
    'R'
    'G'
    'Exit'
) | Set-Content -Path $tempScript -Encoding ASCII

Push-Location $repoRoot
try {
    & $JLinkExe -AutoConnect 1 -NoGui 1 -Device $Device -If $Interface -Speed $Speed -CommandFile $tempScript
    exit $LASTEXITCODE
}
finally {
    Remove-Item $tempScript -Force -ErrorAction SilentlyContinue
    Pop-Location
}