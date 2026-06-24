[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Preset = 'Debug',
    [switch]$Clean,
    [switch]$EmmApiTest,
    [switch]$FourMotorProbe,
    [switch]$MotorDriveTest,
    [switch]$FourMotorMmclTest,
    [switch]$ChassisYawControl,
    [switch]$ChassisSquarePath,
    [switch]$CalibC4,
    [switch]$CalibC5,
    [switch]$CanSmokeSpin,
    [switch]$IkTest,
    [switch]$PathFollowTest,
    [ValidateSet('JLink', 'CMSISDAP', 'STLink')]
    [string]$Interface = 'CMSISDAP',
    [int]$CaptureSeconds = 120,
    [string]$LogName = '',
    [string]$OutDir = 'Logkeeper'
)

$ErrorActionPreference = 'Continue'
Set-StrictMode -Version Latest

$cmakeExe    = 'F:\ST\stm32cubeclt\CMake\bin\cmake.exe'
$openocdExe  = 'C:\msys64\mingw64\bin\openocd.exe'
$ocdScripts  = 'C:\msys64\mingw64\share\openocd\scripts'
$armGccPath  = 'F:\ST\stm32cubeclt\GNU-tools-for-STM32\bin'

$env:Path = "$armGccPath;$env:Path"

$repoRoot   = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$buildDir   = Join-Path $repoRoot 'build'
$presetDir  = Join-Path $buildDir $Preset
$elfFile    = Join-Path $presetDir 'gcLogisticCar.elf'

Push-Location $repoRoot
try {
    # ===== Step 1: Configure =====
    if ($Clean -and (Test-Path $presetDir)) {
        Remove-Item -Recurse -Force $presetDir
    }

    $options = @{
        'GC_EMM_API_TEST'          = $false
        'GC_FOUR_MOTOR_PROBE'      = $false
        'GC_MOTOR_DRIVE_TEST'      = $false
        'GC_FOUR_MOTOR_MMCL_TEST'  = $false
        'GC_CHASSIS_YAW_CONTROL'   = $false
        'GC_CHASSIS_SQUARE_PATH'   = $false
        'GC_CHASSIS_CALIB_C4'      = $false
        'GC_CHASSIS_CALIB_C5'      = $false
        'GC_CAN_SMOKE_SPIN'        = $false
        'GC_CHASSIS_IK_TEST'       = $false
        'GC_PATH_FOLLOW_TEST'      = $false
        'GC_FOUR_WHEEL'            = $false
    }

    if ($EmmApiTest)           { $options['GC_EMM_API_TEST']         = $true }
    elseif ($FourMotorProbe)   { $options['GC_FOUR_MOTOR_PROBE']     = $true }
    elseif ($MotorDriveTest)   { $options['GC_MOTOR_DRIVE_TEST']     = $true }
    elseif ($FourMotorMmclTest){ $options['GC_FOUR_MOTOR_MMCL_TEST'] = $true }
    elseif ($ChassisYawControl){ $options['GC_CHASSIS_YAW_CONTROL']  = $true }
    elseif ($ChassisSquarePath){ $options['GC_CHASSIS_SQUARE_PATH']  = $true }
    elseif ($CalibC4)          { $options['GC_CHASSIS_CALIB_C4']     = $true }
    elseif ($CalibC5)          { $options['GC_CHASSIS_CALIB_C5']     = $true }
    elseif ($CanSmokeSpin)     { $options['GC_CAN_SMOKE_SPIN']       = $true }
    elseif ($IkTest)           { $options['GC_CHASSIS_IK_TEST']      = $true }
    elseif ($PathFollowTest)   { $options['GC_PATH_FOLLOW_TEST']     = $true }
    else                       { $options['GC_FOUR_WHEEL']           = $true }

    Write-Host "=== [1/3] CMake configure ($Preset) ==="
    $cmakeArgs = @('--preset', $Preset)
    foreach ($opt in $options.Keys) {
        $val = if ($options[$opt]) { 'ON' } else { 'OFF' }
        $cmakeArgs += "-D${opt}=${val}"
    }
    & $cmakeExe @cmakeArgs 2>&1 | ForEach-Object { Write-Host "$_" }
    if ($LASTEXITCODE -ne 0) { Write-Host "CMake configure failed"; exit 1 }

    # ===== Step 2: Build =====
    Write-Host "`n=== [2/3] CMake build ==="
    & $cmakeExe --build $presetDir 2>&1 | ForEach-Object { Write-Host "$_" }
    if ($LASTEXITCODE -ne 0) { Write-Host "CMake build failed"; exit 1 }
    if (-not (Test-Path $elfFile)) { Write-Error "ELF not found: $elfFile"; exit 1 }

    # ===== Step 3: Flash =====
    $interfaceCfg = switch ($Interface) {
        'JLink'    { 'interface/jlink.cfg' }
        'CMSISDAP' { 'interface/cmsis-dap.cfg' }
        'STLink'   { 'interface/stlink.cfg' }
    }
    Write-Host "`n=== [3/3] OpenOCD flash ($Interface) ==="
    $imagePath = $elfFile -replace '\\', '/'
    & $openocdExe -s $ocdScripts -f $interfaceCfg -f 'target/stm32f4x.cfg' `
        -c 'adapter speed 4000' -c "program `"$imagePath`" verify reset exit" *>&1 |
        ForEach-Object {
            if ($_ -is [System.Management.Automation.ErrorRecord]) { Write-Host $_.Exception.Message }
            else { Write-Host $_ }
        }
    if ($LASTEXITCODE -ne 0) { Write-Host "Flash failed"; exit 1 }

    Write-Host "`n=== Build + Flash done, starting RTT capture ($CaptureSeconds s) ==="

    # ===== Step 4: RTT capture =====
    $captureScript = Join-Path $PSScriptRoot 'openocd-dap-rtt-capture.ps1'

    if (-not $LogName) {
        $activeOpt = $options.Keys | Where-Object { $options[$_] } | Select-Object -First 1
        $tag = if ($activeOpt) { $activeOpt.ToLower() -replace '^gc_', '' } else { 'default' }
        $timestamp = Get-Date -Format 'MMdd-HHmmss'
        $LogName = "${tag}-${timestamp}.log"
    }

    $captureArgs = @{
        Seconds      = $CaptureSeconds
        SpeedKHz     = 1000
        ImagePath    = "build/$Preset/gcLogisticCar.elf"
        NmExe        = 'arm-none-eabi-nm'
        OutLog       = "$OutDir/$LogName"
        ConnectDelaySec = 6
    }

    & $captureScript @captureArgs
    $captureOk = $LASTEXITCODE -eq 0

    if ($captureOk) {
        $logPath = Join-Path $repoRoot (Join-Path $OutDir $LogName)
        Write-Host "`n=== Done: build + flash + RTT capture ===" -ForegroundColor Green
        Write-Host "  Log: $logPath" -ForegroundColor Cyan
    }
    else {
        Write-Host "`n=== Build + flash OK, but RTT capture may be incomplete ===" -ForegroundColor Yellow
    }

    exit 0
}
finally {
    Pop-Location
}
