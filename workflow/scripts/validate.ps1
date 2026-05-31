#requires -Version 5.0
<#
.SYNOPSIS
  外设/功能自动化验证入口（Profile 驱动，可复用于多种联调场景）。

.DESCRIPTION
  流水线：编译 → 烧录 → 就绪等待 → [主机测试] → [RTT 日志终检]
  具体测什么由 workflow/profiles/<Profile>.json 定义。

.PARAMETER Profile
  验证档案 ID，对应 profiles 目录下同名 json（默认 pi-usb-protocol）。

.PARAMETER Probe
  JLink（J-Link RTT）| DAPLink（OpenOCD 烧录+RTT，档案 backend=openocd-rtt）| STLink（烧录）。

.PARAMETER ComPort
  传给主机测试脚本的额外参数（如 USB 协议测试的 COM 口）。

.EXAMPLE
  .\validate.ps1
  .\validate.ps1 -ListProfiles
  .\validate.ps1 -Profile boot-smoke -SkipBuild
  .\validate.ps1 -Profile pi-usb-protocol -Probe STLink -ComPort COM15
#>
[CmdletBinding()]
param(
    [string]$Profile = 'pi-usb-protocol',
    [ValidateSet('Debug', 'Release')]
    [string]$Preset = 'Debug',
    [ValidateSet('JLink', 'STLink', 'DAPLink')]
    [string]$Probe = 'JLink',
    [int]$RttSeconds = 0,
    [int]$SettleSeconds = -1,
    [string]$ComPort = '',
    [switch]$SkipBuild,
    [switch]$SkipFlash,
    [switch]$SkipRtt,
    [switch]$SkipHostTest,
    [switch]$ListProfiles
)

$ErrorActionPreference = 'Continue'

# 加载通用引擎（所有可复用逻辑在 lib/Workflow.ps1）
. (Join-Path $PSScriptRoot '..\lib\Workflow.ps1')

$hostExtra = @()
if ($ComPort) { $hostExtra = @($ComPort) }

Invoke-WorkflowVerification `
    -Profile $Profile `
    -Preset $Preset `
    -Probe $Probe `
    -RttSeconds $RttSeconds `
    -SettleSeconds $SettleSeconds `
    -HostExtraArgs $hostExtra `
    -SkipBuild:$SkipBuild `
    -SkipFlash:$SkipFlash `
    -SkipRtt:$SkipRtt `
    -SkipHostTest:$SkipHostTest `
    -ListProfiles:$ListProfiles
