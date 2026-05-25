[CmdletBinding()]
param(
  [ValidateSet('JLink', 'OpenOCD-JLink', 'OpenOCD-CMSISDAP', 'OpenOCD-STLink')]
  [string]$Method = 'JLink'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$scriptsRoot = $PSScriptRoot

switch ($Method) {
  'JLink' {
    & (Join-Path $scriptsRoot 'flash.ps1')
    exit $LASTEXITCODE
  }
  'OpenOCD-JLink' {
    & (Join-Path $scriptsRoot 'openocd-flash.ps1') -Interface JLink
    exit $LASTEXITCODE
  }
  'OpenOCD-CMSISDAP' {
    & (Join-Path $scriptsRoot 'openocd-flash.ps1') -Interface CMSISDAP
    exit $LASTEXITCODE
  }
  'OpenOCD-STLink' {
    & (Join-Path $scriptsRoot 'openocd-flash.ps1') -Interface STLink
    exit $LASTEXITCODE
  }
  default {
    throw "Unsupported flash method: $Method"
  }
}