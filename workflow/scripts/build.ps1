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
    [switch]$PathFollowTest
)

# CMake/ninja 常把进度写到 stderr；Stop 会误判为失败
$ErrorActionPreference = 'Continue'
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$buildDir = Join-Path $repoRoot 'build'
$presetDir = Join-Path $buildDir $Preset

function Get-BuildExitCode {
    $code = $LASTEXITCODE
    if ($null -eq $code) { return 0 }
    if ($code -is [array]) { return [int]$code[-1] }
    return [int]$code
}

Push-Location $repoRoot
try {
    if ($Clean -and (Test-Path $presetDir)) {
        Remove-Item -Recurse -Force $presetDir
    }

    if ($EmmApiTest) {
        & cmake --preset $Preset -DGC_EMM_API_TEST=ON -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF
    }
    elseif ($FourMotorProbe) {
        & cmake --preset $Preset -DGC_FOUR_MOTOR_PROBE=ON -DGC_EMM_API_TEST=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF
    }
    elseif ($MotorDriveTest) {
        & cmake --preset $Preset -DGC_MOTOR_DRIVE_TEST=ON -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF
    }
    elseif ($FourMotorMmclTest) {
        & cmake --preset $Preset -DGC_FOUR_MOTOR_MMCL_TEST=ON -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_CHASSIS_YAW_CONTROL=OFF
    }
    elseif ($CalibC5) {
        & cmake --preset $Preset -DGC_CHASSIS_CALIB_C5=ON -DGC_CHASSIS_CALIB_C4=OFF -DGC_CHASSIS_SQUARE_PATH=OFF -DGC_CHASSIS_YAW_CONTROL=OFF -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CAN_SMOKE_SPIN=OFF -DGC_PATH_FOLLOW_TEST=OFF -DGC_CHASSIS_IK_TEST=OFF
    }
    elseif ($CalibC4) {
        & cmake --preset $Preset -DGC_CHASSIS_CALIB_C4=ON -DGC_CHASSIS_CALIB_C5=OFF -DGC_CHASSIS_SQUARE_PATH=OFF -DGC_CHASSIS_YAW_CONTROL=OFF -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CAN_SMOKE_SPIN=OFF -DGC_PATH_FOLLOW_TEST=OFF -DGC_CHASSIS_IK_TEST=OFF
    }
    elseif ($ChassisSquarePath) {
        & cmake --preset $Preset -DGC_CHASSIS_SQUARE_PATH=ON -DGC_CHASSIS_CALIB_C4=OFF -DGC_CHASSIS_YAW_CONTROL=OFF -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CAN_SMOKE_SPIN=OFF
    }
    elseif ($ChassisYawControl) {
        & cmake --preset $Preset -DGC_CHASSIS_YAW_CONTROL=ON -DGC_CHASSIS_SQUARE_PATH=OFF -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CAN_SMOKE_SPIN=OFF
    }
    elseif ($CanSmokeSpin) {
        & cmake --preset $Preset -DGC_CAN_SMOKE_SPIN=ON -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF
    }
    elseif ($PathFollowTest) {
        & cmake --preset $Preset -DGC_PATH_FOLLOW_TEST=ON -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=OFF -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF -DGC_CHASSIS_SQUARE_PATH=OFF -DGC_CHASSIS_CALIB_C4=OFF -DGC_CHASSIS_CALIB_C5=OFF -DGC_CAN_SMOKE_SPIN=OFF -DGC_CHASSIS_IK_TEST=OFF
    }
    else {
        & cmake --preset $Preset -DGC_EMM_API_TEST=OFF -DGC_FOUR_MOTOR_PROBE=OFF -DGC_MOTOR_DRIVE_TEST=OFF -DGC_FOUR_WHEEL=ON -DGC_FOUR_MOTOR_MMCL_TEST=OFF -DGC_CHASSIS_YAW_CONTROL=OFF -DGC_CHASSIS_SQUARE_PATH=OFF -DGC_CHASSIS_CALIB_C4=OFF -DGC_CHASSIS_CALIB_C5=OFF -DGC_CAN_SMOKE_SPIN=OFF
    }
    if ((Get-BuildExitCode) -ne 0) {
        exit 1
    }

    & cmake --build $presetDir
    if ((Get-BuildExitCode) -ne 0) {
        exit 1
    }

    $elf = Join-Path $presetDir 'gcLogisticCar.elf'
    if (-not (Test-Path -LiteralPath $elf)) {
        Write-Error "ELF not found after build: $elf"
        exit 1
    }

    exit 0
}
finally {
    Pop-Location
}