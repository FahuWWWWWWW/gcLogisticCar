[CmdletBinding()]
param(
    [ValidateSet('JLink', 'CMSISDAP', 'STLink')]
    [string]$Interface = 'JLink',
    [ValidateSet('Elf', 'Bin')]
    [string]$ImageFormat = 'Elf',
    [string]$ImagePath = 'build/Debug/gcLogisticCar.elf',
    [string]$BinAddress = '0x08000000',
    [string]$TargetCfg = 'stm32f4x.cfg',
    [int]$AdapterSpeedKHz = 2000,
    [string]$OpenOcdExe = 'openocd'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$resolvedImage = (Join-Path $repoRoot $ImagePath) -replace '\\', '/'

if (-not [System.IO.Path]::IsPathRooted($OpenOcdExe)) {
    $exeCandidate = Get-Command $OpenOcdExe -ErrorAction SilentlyContinue
    if ($null -ne $exeCandidate) {
        $OpenOcdExe = $exeCandidate.Source
    }
}

if (-not (Test-Path $OpenOcdExe)) {
    throw "OpenOCD executable not found: $OpenOcdExe"
}

if (-not (Test-Path $resolvedImage)) {
    throw "Image file not found: $resolvedImage"
}

$interfaceCfg = switch ($Interface) {
    'JLink' { 'interface/jlink.cfg' }
    'CMSISDAP' { 'interface/cmsis-dap.cfg' }
    'STLink' { 'interface/stlink.cfg' }
}

$openOcdArgs = @(
    '-f', $interfaceCfg,
    '-f', "target/$TargetCfg",
    '-c', "adapter speed $AdapterSpeedKHz"
)

if ($ImageFormat -eq 'Elf') {
    $openOcdArgs += @('-c', "program `"$resolvedImage`" verify reset exit")
}
else {
    $openOcdArgs += @('-c', "program `"$resolvedImage`" $BinAddress verify reset exit")
}

Push-Location $repoRoot
$prevEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
try {
    & $OpenOcdExe @openOcdArgs 2>&1 | ForEach-Object { Write-Host $_ }
    $code = $LASTEXITCODE
    if ($null -eq $code) { $code = 0 }
    exit [int]$code
}
finally {
    $ErrorActionPreference = $prevEap
    Pop-Location
}