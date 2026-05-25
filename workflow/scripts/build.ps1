[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Preset = 'Debug',
    [switch]$Clean
)

# CMake/ninja 常把进度写到 stderr；Stop 会误判为失败
$ErrorActionPreference = 'Continue'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$buildDir = Join-Path $repoRoot 'build'
$presetDir = Join-Path $buildDir $Preset

Push-Location $repoRoot
try {
    if ($Clean -and (Test-Path $presetDir)) {
        Remove-Item -Recurse -Force $presetDir
    }

    & cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }

    & cmake --build $presetDir
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}