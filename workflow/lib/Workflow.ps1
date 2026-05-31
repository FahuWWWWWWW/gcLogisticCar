#requires -Version 5.0
<#
.SYNOPSIS
  GC 物流车 — 通用外设验证引擎（被 validate.ps1 / rtt-capture.ps1 点源加载）

.NOTES
  - 业务逻辑写在 workflow/profiles/*.json，本文件只负责编排与报告
  - 新增外设：复制 profile.template.json，改 host_test / rtt.patterns 即可
#>

# =============================================================================
# 控制台输出（统一风格，便于一眼看出当前阶段）
# =============================================================================

function Write-WfHeader {
    param([string]$Title, [string]$Subtitle = '')
    Write-Host ''
    Write-Host ('=' * 60) -ForegroundColor DarkGray
    Write-Host "  GC Workflow" -ForegroundColor White
    Write-Host "  $Title" -ForegroundColor Cyan
    if ($Subtitle) { Write-Host "  $Subtitle" -ForegroundColor DarkCyan }
    Write-Host ('=' * 60) -ForegroundColor DarkGray
}

function Write-WfPhase {
    param(
        [int]$Index,
        [int]$Total,
        [string]$Name
    )
    Write-Host ''
    Write-Host "[$Index/$Total] $Name" -ForegroundColor Magenta
}

function Write-WfOk([string]$Message)   { Write-Host "  [OK] $Message" -ForegroundColor Green }
function Write-WfWarn([string]$Message) { Write-Host "  [!] $Message" -ForegroundColor Yellow }
function Write-WfFail([string]$Message) { Write-Host "  [X] $Message" -ForegroundColor Red }
function Write-WfInfo([string]$Message) { Write-Host "  · $Message" -ForegroundColor Gray }

# 库目录（点源加载时固定，避免 $PSScriptRoot 指向调用方脚本）
$script:WorkflowLibRoot = Split-Path -Parent $MyInvocation.MyCommand.Path

# =============================================================================
# 路径与 Profile 加载
# =============================================================================

function Get-WfRepoRoot {
    return (Resolve-Path (Join-Path $script:WorkflowLibRoot '..\..')).Path
}

function Get-WfProfilesDir {
    return Join-Path (Get-WfRepoRoot) 'workflow\profiles'
}

function Resolve-WfProfilePath {
    param([string]$ProfileId)
    $dir = Get-WfProfilesDir
    $byId = Join-Path $dir "$ProfileId.json"
    if (Test-Path -LiteralPath $byId) { return (Resolve-Path -LiteralPath $byId).Path }
    if (Test-Path -LiteralPath $ProfileId) { return (Resolve-Path -LiteralPath $ProfileId).Path }
    throw "找不到验证档案: '$ProfileId'（请在 workflow/profiles/ 下创建同名 .json）"
}

function Expand-WfTemplate {
    param([string]$Text, [hashtable]$Vars)
    $out = $Text
    foreach ($k in $Vars.Keys) {
        $out = $out.Replace('{' + $k + '}', [string]$Vars[$k])
    }
    return $out
}

function Get-WfProfile {
    param(
        [string]$ProfileId,
        [string]$Preset,
        [string]$Probe
    )
    $path = Resolve-WfProfilePath -ProfileId $ProfileId
    $raw = Get-Content -LiteralPath $path -Raw -Encoding UTF8
    $profile = $raw | ConvertFrom-Json
    $vars = @{ preset = $Preset; probe = $Probe }
    $elfTpl = if ($profile.target.elf) { $profile.target.elf } else { 'build/{preset}/gcLogisticCar.elf' }
    $resolved = @{
        Path       = $path
        Id         = $profile.id
        Title      = $profile.title
        Description = $profile.description
        Raw        = $profile
        ElfRelative = Expand-WfTemplate -Text $elfTpl -Vars $vars
        ElfFull    = Join-Path (Get-WfRepoRoot) (Expand-WfTemplate -Text $elfTpl -Vars $vars)
        Device     = if ($profile.target.device) { $profile.target.device } else { 'STM32F407VE' }
        JlinkSpeed = if ($profile.target.jlink_speed) { [int]$profile.target.jlink_speed } else { 4000 }
    }
    return $resolved
}

function Get-WfProfileList {
    $dir = Get-WfProfilesDir
    Get-ChildItem -Path $dir -Filter '*.json' |
        Where-Object { $_.Name -notmatch '^_' -and $_.Name -ne 'profile.template.json' } |
        ForEach-Object {
            $p = Get-Content $_.FullName -Raw | ConvertFrom-Json
            [pscustomobject]@{
                Id          = $p.id
                Title       = $p.title
                File        = $_.Name
                Description = $p.description
            }
        }
}

# =============================================================================
# 子进程执行（避免 PowerShell 管道污染 $LASTEXITCODE）
# =============================================================================

function Get-WfNativeExitCode {
    $code = $LASTEXITCODE
    if ($null -eq $code) { return 0 }
    if ($code -is [array]) { return [int]$code[-1] }
    return [int]$code
}

function Invoke-WfNativeScript {
    param(
        [string]$ScriptPath,
        [object]$ArgumentList = @{}
    )
    if ($ArgumentList -is [hashtable]) {
        & $ScriptPath @ArgumentList 2>&1 | ForEach-Object { Write-Host $_ }
    } elseif ($ArgumentList -is [array] -and $ArgumentList.Count -gt 0) {
        & $ScriptPath @ArgumentList 2>&1 | ForEach-Object { Write-Host $_ }
    } else {
        & $ScriptPath 2>&1 | ForEach-Object { Write-Host $_ }
    }
    return (Get-WfNativeExitCode)
}

function Invoke-WfCommand {
    param(
        [string]$Label,
        [scriptblock]$Block,
        [switch]$Quiet
    )
    if (-not $Quiet -and $Label) { Write-WfInfo $Label }
    & $Block
    return (Get-WfNativeExitCode)
}

function Invoke-WfHostTest {
    param(
        $HostTestConfig,
        [string]$LogPath,
        [string[]]$ExtraArgs
    )
    $repo = Get-WfRepoRoot
    $scriptPath = Join-Path $repo $HostTestConfig.script
    if (-not (Test-Path -LiteralPath $scriptPath)) {
        throw "主机测试脚本不存在: $scriptPath"
    }

    $runner = $HostTestConfig.runner
    $args = @()
    switch ($runner) {
        'python' { $args = @($scriptPath) }
        'powershell' { $args = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $scriptPath) }
        default { $args = @($scriptPath) }
    }
    if ($HostTestConfig.extra_args) { $args += @($HostTestConfig.extra_args) }
    if ($ExtraArgs) { $args += $ExtraArgs }

    Write-WfInfo "运行: $runner $($args -join ' ')"

    $output = switch ($runner) {
        'python' { & python @args 2>&1 }
        'powershell' { & powershell.exe @args 2>&1 }
        default { & $runner @args 2>&1 }
    }
    $output | Set-Content -Path $LogPath -Encoding UTF8
    $output | Write-Host

    $code = $LASTEXITCODE
    if ($code -is [array]) { $code = [int]$code[-1] }
    $okCodes = @(0)
    if ($HostTestConfig.success_exit_codes) { $okCodes = @($HostTestConfig.success_exit_codes) }
    return @{
        ExitCode = [int]$code
        Pass     = $okCodes -contains [int]$code
    }
}

# =============================================================================
# RTT 采集与日志模式匹配
# =============================================================================

function Clear-WfRttTerminalNoise {
    param([string]$Text)
    if ([string]::IsNullOrEmpty($Text)) { return $Text }
    $t = $Text -replace "`e\[[0-9;]*[A-Za-z]", ''
    $t = $t -replace '[^\x09\x0A\x0D\x20-\x7E]+(?=\[T)', ''
    return $t
}

function Test-WfLogPatterns {
    param([string]$Text, $PatternBlock, [switch]$StripRttTerminal)
    if (-not $PatternBlock) { return @{ pass = $true; detail = 'no patterns'; checks = @() } }
    if ($StripRttTerminal) { $Text = Clear-WfRttTerminalNoise -Text $Text }

    $checks = [System.Collections.ArrayList]@()
    $pass = $true

    # 使用 [regex]::IsMatch 扫描全文；PowerShell -match 对多行字符串默认只查首行
    foreach ($pat in @($PatternBlock.required)) {
        $esc = [regex]::Escape([string]$pat)
        $hit = [regex]::IsMatch($Text, $esc)
        [void]$checks.Add([ordered]@{ pattern = $pat; type = 'required'; pass = $hit })
        if (-not $hit) { $pass = $false }
    }
    foreach ($pat in @($PatternBlock.required_any)) {
        $esc = [regex]::Escape([string]$pat)
        $hit = [regex]::IsMatch($Text, $esc)
        [void]$checks.Add([ordered]@{ pattern = $pat; type = 'required_any'; pass = $hit })
        if (-not $hit) { $pass = $false }
    }
    foreach ($pat in @($PatternBlock.forbidden)) {
        $esc = [regex]::Escape([string]$pat)
        $hit = [regex]::IsMatch($Text, $esc)
        [void]$checks.Add([ordered]@{ pattern = $pat; type = 'forbidden'; pass = (-not $hit) })
        if ($hit) { $pass = $false }
    }

    $minLines = if ($PatternBlock.min_lines) { [int]$PatternBlock.min_lines } else { 1 }
    $lineCount = @(($Text -split "`n") | Where-Object { $_.Length -gt 0 }).Count
    $linesOk = $lineCount -ge $minLines
    [void]$checks.Add([ordered]@{ pattern = "min_lines>=$minLines"; type = 'meta'; pass = $linesOk })
    if (-not $linesOk) { $pass = $false }

    $failed = @($checks | Where-Object { -not $_.pass }).Count
    return @{ pass = $pass; detail = "lines=$lineCount failed=$failed"; checks = $checks }
}

function Start-WfRttCapture {
    param(
        [string]$Device,
        [int]$Speed,
        [int]$Channel,
        [string]$ToolPath,
        [string]$StdoutLog
    )
    if (-not (Test-Path -LiteralPath $ToolPath)) {
        return @{ Started = $false; Detail = "RTT 工具不存在: $ToolPath"; Process = $null }
    }
    $proc = Start-Process -FilePath $ToolPath `
        -ArgumentList @('-Device', $Device, '-if', 'SWD', '-Speed', "$Speed", '-RTTChannel', "$Channel") `
        -NoNewWindow -PassThru `
        -RedirectStandardOutput $StdoutLog `
        -RedirectStandardError "${StdoutLog}.err"
    return @{ Started = $true; Detail = 'capturing'; Process = $proc; StdoutLog = $StdoutLog }
}

function Stop-WfRttCapture {
    param($Process)
    if ($Process) {
        Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 400
    }
}

function Merge-WfRttLogs {
    param([string[]]$Paths, [string]$LogDir, [string]$Timestamp)
    $chunks = @()
    foreach ($p in $Paths) {
        if ($p -and (Test-Path -LiteralPath $p)) {
            $chunks += Get-Content -LiteralPath $p -Raw -ErrorAction SilentlyContinue
        }
    }
    $seggerDefault = Join-Path $env:APPDATA 'SEGGER\RTTLogger_Channel_Terminal.log'
    $seggerCopy = Join-Path $LogDir "rtt-segger-default-$Timestamp.log"
    if (Test-Path -LiteralPath $seggerDefault) {
        Copy-Item -LiteralPath $seggerDefault -Destination $seggerCopy -Force
        if (Test-Path -LiteralPath $seggerCopy) { $chunks += Get-Content -LiteralPath $seggerCopy -Raw -ErrorAction SilentlyContinue }
    }
    return @{
        Text       = ($chunks -join "`n")
        SeggerCopy = $(if (Test-Path -LiteralPath $seggerCopy) { $seggerCopy } else { $null })
    }
}

function Get-WfRttBackend {
    param($RttCfg)
    if ($RttCfg.backend) { return ([string]$RttCfg.backend).ToLower().Trim() }
    return 'jlink'
}

function Invoke-WfOpenOcdRttCapture {
    param(
        [string]$ElfRelative,
        [int]$CaptureSeconds,
        [int]$SettleSeconds = 0,
        [int]$SpeedKHz = 1000,
        [int]$RttPort = 19021,
        [int]$ConnectDelaySec = 8,
        [string]$OutLog
    )
    $scriptsRoot = Join-Path (Get-WfRepoRoot) 'workflow\scripts'
    $captureScript = Join-Path $scriptsRoot 'openocd-dap-rtt-capture.ps1'
    if (-not (Test-Path -LiteralPath $captureScript)) {
        return @{ Started = $false; Pass = $false; Detail = "缺少脚本: $captureScript"; Text = ''; LogPath = $OutLog }
    }

    $args = @{
        ImagePath       = $ElfRelative
        Seconds         = $CaptureSeconds
        SettleSeconds   = $SettleSeconds
        SpeedKHz        = $SpeedKHz
        RttPort         = $RttPort
        ConnectDelaySec = $ConnectDelaySec
        OutLog          = $OutLog
        Quiet           = $true
    }
    $exit = Invoke-WfNativeScript -ScriptPath $captureScript -ArgumentList $args
    $text = ''
    if (Test-Path -LiteralPath $OutLog) {
        $text = Get-Content -LiteralPath $OutLog -Raw -ErrorAction SilentlyContinue
    }
    $started = ($exit -eq 0) -or ($text.Length -gt 0)
    return @{
        Started = $started
        Pass    = ($exit -eq 0)
        Detail  = "openocd-rtt exit=$exit bytes=$($text.Length)"
        Text    = $text
        LogPath = $OutLog
    }
}

function Invoke-WfRttObservation {
    param(
        $RttCfg,
        [string]$ElfRelative,
        [string]$Device,
        [int]$JlinkSpeed,
        [int]$SettleSeconds,
        [int]$CaptureSeconds,
        [string]$RttLogPath,
        [string]$LogDir,
        [string]$Timestamp
    )
    $backend = Get-WfRttBackend -RttCfg $rttCfg
    $rttChannel = if ($null -ne $RttCfg.channel) { [int]$RttCfg.channel } else { 0 }
    $rttTool = if ($RttCfg.tool) { $RttCfg.tool } else { 'D:\JLink\JLinkRTTLogger.exe' }

    if ($backend -eq 'openocd-rtt') {
        $speedKhz = if ($RttCfg.speed_khz) { [int]$RttCfg.speed_khz } else { 1000 }
        $rttPort = if ($RttCfg.rtt_port) { [int]$RttCfg.rtt_port } else { 19021 }
        $connectDelay = if ($RttCfg.connect_delay_sec) { [int]$RttCfg.connect_delay_sec } else { 8 }

        Write-WfInfo "OpenOCD RTT：连接后等待 ${SettleSeconds}s + 继续采集 ${CaptureSeconds}s @ ${speedKhz}kHz"
        $ocd = Invoke-WfOpenOcdRttCapture -ElfRelative $ElfRelative `
            -CaptureSeconds $CaptureSeconds -SettleSeconds $SettleSeconds `
            -SpeedKHz $speedKhz -RttPort $rttPort -ConnectDelaySec $connectDelay -OutLog $RttLogPath

        return @{
            Started = $ocd.Started
            Pass    = $ocd.Pass
            Detail  = $ocd.Detail
            Text    = $ocd.Text
            SeggerCopy = $null
            Backend = 'openocd-rtt'
        }
    }

    $seggerDefault = Join-Path $env:APPDATA 'SEGGER\RTTLogger_Channel_Terminal.log'
    if (Test-Path -LiteralPath $seggerDefault) {
        Remove-Item -LiteralPath $seggerDefault -Force -ErrorAction SilentlyContinue
    }

    $session = Start-WfRttCapture -Device $Device -Speed $JlinkSpeed -Channel $rttChannel `
        -ToolPath $rttTool -StdoutLog $RttLogPath
    if (-not $session.Started) {
        return @{
            Started = $false
            Pass    = $false
            Detail  = $session.Detail
            Text    = ''
            SeggerCopy = $null
            Backend = 'jlink'
        }
    }

    if ($SettleSeconds -gt 0) {
        Write-WfInfo "采集中等待台架 ${SettleSeconds}s ..."
        Start-Sleep -Seconds $SettleSeconds
    }
    $remainCap = [Math]::Max(5, $CaptureSeconds - $SettleSeconds)
    Write-WfInfo "继续采集 RTT ${remainCap}s ..."
    Start-Sleep -Seconds $remainCap
    Stop-WfRttCapture -Process $session.Process

    $merged = Merge-WfRttLogs -Paths @($RttLogPath) -LogDir $LogDir -Timestamp $Timestamp
    return @{
        Started = $true
        Pass    = $true
        Detail  = 'jlink capture done'
        Text    = $merged.Text
        SeggerCopy = $merged.SeggerCopy
        Backend = 'jlink'
    }
}

# =============================================================================
# 报告
# =============================================================================

function Initialize-WfReport {
    param(
        [string]$ProfileId,
        [string]$ProfileTitle,
        [string]$Preset,
        [string]$Probe
    )
    $script:WfReport = [ordered]@{
        timestamp    = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
        profile_id   = $ProfileId
        profile_title = $ProfileTitle
        preset       = $Preset
        probe        = $Probe
        steps        = @()
        pass         = $false
    }
}

function Add-WfStep {
    param([string]$Name, [bool]$Pass, [string]$Detail)
    $script:WfReport.steps += [ordered]@{ name = $Name; pass = $Pass; detail = $Detail }
}

function Export-WfReport {
    param(
        [bool]$Pass,
        [string]$Summary,
        [string]$DebugHint,
        [string]$JsonPath,
        [string]$TxtPath,
        [string[]]$ExtraLines
    )
    $script:WfReport.pass = $Pass
    $script:WfReport.summary = $Summary
    if ($DebugHint) { $script:WfReport.debug_launch_config = $DebugHint }

    ($script:WfReport | ConvertTo-Json -Depth 10) | Set-Content -Path $JsonPath -Encoding UTF8

    $lines = @(
        'GC Logistic Car — Workflow Verification Report',
        "Time   : $($script:WfReport.timestamp)",
        "Profile: $($script:WfReport.profile_id) — $($script:WfReport.profile_title)",
        "Build  : $($script:WfReport.preset)  |  Probe: $($script:WfReport.probe)",
        "Result : $(if ($Pass) { 'PASS ✓' } else { 'FAIL ✗' })",
        "Summary: $Summary",
        '',
        'Steps:'
    )
    foreach ($s in $script:WfReport.steps) {
        $mark = if ($s.pass) { '[OK]  ' } else { '[FAIL]' }
        $lines += "  $mark $($s.name) — $($s.detail)"
    }
    if ($script:WfReport.rtt_checks) {
        $lines += '', 'RTT / 日志模式检查:'
        foreach ($c in $script:WfReport.rtt_checks) {
            $mark = if ($c.pass) { 'OK' } else { 'FAIL' }
            $lines += "    [$mark] $($c.type): $($c.pattern)"
        }
    }
    if ($ExtraLines) { $lines += ''; $lines += $ExtraLines }
    if (-not $Pass -and $DebugHint) {
        $lines += '', "调试建议 → VS Code 启动项: $DebugHint"
    }
    $lines += '', "JSON: $JsonPath"
    $lines | Set-Content -Path $TxtPath -Encoding UTF8

    Write-Host ''
    if ($Pass) {
        Write-Host '╔══════════════════════════════════════╗' -ForegroundColor Green
        Write-Host '║           验证通过 PASS              ║' -ForegroundColor Green
        Write-Host '╚══════════════════════════════════════╝' -ForegroundColor Green
        Write-WfOk $Summary
    } else {
        Write-Host '╔══════════════════════════════════════╗' -ForegroundColor Red
        Write-Host '║           验证失败 FAIL              ║' -ForegroundColor Red
        Write-Host '╚══════════════════════════════════════╝' -ForegroundColor Red
        Write-WfFail $Summary
        if ($DebugHint) { Write-WfWarn "调试: $DebugHint" }
    }
    Write-Host "报告文件: $TxtPath" -ForegroundColor Cyan
}

# =============================================================================
# 主编排：按 Profile 跑完整流水线
# =============================================================================

function Invoke-WorkflowVerification {
    param(
        [string]$Profile = 'pi-usb-protocol',
        [ValidateSet('Debug', 'Release')]
        [string]$Preset = 'Debug',
        [ValidateSet('JLink', 'STLink', 'DAPLink')]
        [string]$Probe = 'JLink',
        [int]$RttSeconds = 0,
        [int]$SettleSeconds = -1,
        [string]$ComPort = '',
        [string[]]$HostExtraArgs = @(),
        [switch]$SkipBuild,
        [switch]$SkipFlash,
        [switch]$SkipRtt,
        [switch]$SkipHostTest,
        [switch]$ListProfiles
    )

    if ($ListProfiles) {
        Write-WfHeader -Title '可用验证档案 (Profiles)'
        Get-WfProfileList | Format-Table -AutoSize Id, Title, File, Description
        return
    }

    $repoRoot = Get-WfRepoRoot
    $scriptsRoot = Join-Path $repoRoot 'workflow\scripts'
    $logDir = Join-Path $repoRoot 'Logkeeper'
    $timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'

    if (-not (Test-Path -LiteralPath $logDir)) {
        New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    }

    $p = Get-WfProfile -ProfileId $Profile -Preset $Preset -Probe $Probe
    $cfg = $p.Raw

    $reportJson = Join-Path $logDir "verify-$($cfg.id)-$timestamp.json"
    $reportTxt = Join-Path $logDir "verify-$($cfg.id)-$timestamp.txt"

    Write-WfHeader -Title $p.Title -Subtitle $p.Description
    Write-WfInfo "档案: $($p.Path)"
    Write-WfInfo "探针: $Probe  |  预设: $Preset"

    Initialize-WfReport -ProfileId $cfg.id -ProfileTitle $p.Title -Preset $Preset -Probe $Probe

    $debugHint = $null
    if ($cfg.debug_launch.$Probe) { $debugHint = $cfg.debug_launch.$Probe }

    $phaseTotal = 0
    if (-not $SkipBuild -and $cfg.pipeline.build.enabled -ne $false) { $phaseTotal++ }
    if (-not $SkipFlash -and $cfg.pipeline.flash.enabled -ne $false) { $phaseTotal++ }
    if ($cfg.pipeline.settle.enabled -ne $false) { $phaseTotal++ }
    $hostEnabled = (-not $SkipHostTest) -and ($cfg.host_test.enabled -eq $true)
    $rttCfg = $cfg.observability.rtt
    $rttWanted = (-not $SkipRtt) -and ($rttCfg.enabled -eq $true)
    $rttCanRun = $rttWanted -and (
        -not $rttCfg.requires_probe -or
        ($rttCfg.requires_probe -eq $Probe)
    )
    if ($hostEnabled) { $phaseTotal++ }
    if ($rttCanRun) { $phaseTotal++ }
    $phaseIdx = 0

    # --- 编译 ---
    if ($SkipBuild -or $cfg.pipeline.build.enabled -eq $false) {
        Add-WfStep 'build' $true 'skipped'
    } else {
        $phaseIdx++
        Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name '编译固件'
        $emmApi = ($cfg.pipeline.build.emm_api_test -eq $true)
        $fourProbe = ($cfg.pipeline.build.four_motor_probe -eq $true)
        $motorDrive = ($cfg.pipeline.build.motor_drive_test -eq $true)
        $fourMmcl = ($cfg.pipeline.build.four_motor_mmcl_test -eq $true)
        $chassisYaw = ($cfg.pipeline.build.chassis_yaw_control -eq $true)
        $chassisSquare = ($cfg.pipeline.build.chassis_square_path -eq $true)
        $canSmokeSpin = ($cfg.pipeline.build.can_smoke_spin -eq $true)
        $buildArgs = @{ Preset = $Preset }
        if ($emmApi) { $buildArgs['EmmApiTest'] = $true }
        if ($fourProbe) { $buildArgs['FourMotorProbe'] = $true }
        if ($motorDrive) { $buildArgs['MotorDriveTest'] = $true }
        if ($fourMmcl) { $buildArgs['FourMotorMmclTest'] = $true }
        if ($chassisYaw) { $buildArgs['ChassisYawControl'] = $true }
        if ($chassisSquare) { $buildArgs['ChassisSquarePath'] = $true }
        if ($canSmokeSpin) { $buildArgs['CanSmokeSpin'] = $true }
        $exit = Invoke-WfCommand -Label "cmake preset: $Preset" -Block {
            & (Join-Path $scriptsRoot 'build.ps1') @buildArgs 2>&1 | Out-Host
        }
        $ok = ($exit -eq 0) -and (Test-Path -LiteralPath $p.ElfFull)
        Add-WfStep 'build' $ok "exit=$exit elf=$(Test-Path -LiteralPath $p.ElfFull)"
        if (-not $ok) {
            Export-WfReport -Pass $false -Summary '编译失败' -DebugHint $debugHint `
                -JsonPath $reportJson -TxtPath $reportTxt
            exit 1
        }
        Write-WfOk '编译完成'
    }

    # --- 烧录 ---
    if ($SkipFlash -or $cfg.pipeline.flash.enabled -eq $false) {
        Add-WfStep 'flash' $true 'skipped'
    } else {
        $phaseIdx++
        Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name "烧录固件 ($Probe)"
        Get-Process -Name openocd -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 400
        $flashOk = $false
        $flashExit = -1
        try {
            $elfRel = $p.ElfRelative
            switch ($Probe) {
                'JLink' {
                    $flashExit = Invoke-WfNativeScript -ScriptPath (Join-Path $scriptsRoot 'flash.ps1') -ArgumentList @{
                        ElfPath = $elfRel
                        Device  = $p.Device
                        Speed   = $p.JlinkSpeed
                    }
                    $flashOk = ($flashExit -eq 0)
                }
                'STLink' {
                    $flashExit = Invoke-WfNativeScript -ScriptPath (Join-Path $scriptsRoot 'openocd-flash.ps1') -ArgumentList @{
                        Interface = 'STLink'
                        ImagePath = $elfRel
                    }
                    $flashOk = ($flashExit -eq 0)
                }
                'DAPLink' {
                    $dapSpeed = 2000
                    if ($cfg.pipeline.flash.adapter_speed_khz) {
                        $dapSpeed = [int]$cfg.pipeline.flash.adapter_speed_khz
                    }
                    $flashExit = Invoke-WfNativeScript -ScriptPath (Join-Path $scriptsRoot 'openocd-flash.ps1') -ArgumentList @{
                        Interface       = 'CMSISDAP'
                        ImagePath       = $elfRel
                        AdapterSpeedKHz = $dapSpeed
                    }
                    $flashOk = ($flashExit -eq 0)
                }
            }
        } catch { $flashOk = $false }
        Add-WfStep 'flash' $flashOk "probe=$Probe exit=$flashExit"
        if (-not $flashOk) {
            Export-WfReport -Pass $false -Summary '烧录失败，请检查探针连接与供电' -DebugHint $debugHint `
                -JsonPath $reportJson -TxtPath $reportTxt
            exit 1
        }
        Write-WfOk '烧录完成'
    }

    # --- 主机侧测试 + 可选 RTT ---
    $settleSec = $SettleSeconds
    if ($settleSec -lt 0) {
        $settleSec = if ($cfg.pipeline.settle.seconds) { [int]$cfg.pipeline.settle.seconds } else { 0 }
    }
    if ($cfg.pipeline.settle.enabled -eq $false) { $settleSec = 0 }

    $rttOk = $true
    $rttDetail = 'skipped'
    $hostLog = Join-Path $logDir "$($cfg.host_test.log_name)-$timestamp.log"
    if ([string]::IsNullOrWhiteSpace($cfg.host_test.log_name)) {
        $hostLog = Join-Path $logDir "host-test-$timestamp.log"
    }

    $captureSec = if ($RttSeconds -gt 0) { $RttSeconds } elseif ($rttCfg.capture_seconds) { [int]$rttCfg.capture_seconds } else { 12 }
    $rttBackend = Get-WfRttBackend -RttCfg $rttCfg
    $overlap = ($rttCfg.overlap_with_host_test -eq $true) -and ($rttBackend -eq 'jlink')
    if ($rttWanted -and $overlap -eq $false -and $rttCfg.overlap_with_host_test -eq $true -and $rttBackend -ne 'jlink') {
        Write-WfWarn 'openocd-rtt 不支持与 host_test 并行，将顺序执行'
    }

    $hostArgs = @($HostExtraArgs)
    if ($ComPort) { $hostArgs += $ComPort }
    $rttTool = if ($rttCfg.tool) { $rttCfg.tool } else { 'D:\JLink\JLinkRTTLogger.exe' }
    $rttChannel = if ($null -ne $rttCfg.channel) { [int]$rttCfg.channel } else { 0 }

    if ($hostEnabled -and $rttCanRun -and $overlap) {
        $phaseIdx++
        $hostTitle = if ($cfg.host_test.title) { $cfg.host_test.title } else { '主机联调测试' }
        Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name "$hostTitle + RTT 并行采集"

        $rttStdout = Join-Path $logDir "rtt-$($cfg.id)-$timestamp.log"
        $rttSession = Start-WfRttCapture -Device $p.Device -Speed $p.JlinkSpeed -Channel $rttChannel `
            -ToolPath $rttTool -StdoutLog $rttStdout
        if (-not $rttSession.Started) {
            $rttOk = $false
            $rttDetail = $rttSession.Detail
        } else {
            Start-Sleep -Seconds 2
        }

        $hostResult = Invoke-WfHostTest -HostTestConfig $cfg.host_test -LogPath $hostLog -ExtraArgs $hostArgs
        Add-WfStep 'host_test' $hostResult.Pass "exit=$($hostResult.ExitCode) log=$hostLog"
        if ($hostResult.Pass) { Write-WfOk '主机测试通过' } else { Write-WfFail '主机测试未通过' }

        if ($rttSession.Process) {
            $remain = [Math]::Max(3, $captureSec - 2)
            Write-WfInfo "继续采集 RTT ${remain}s ..."
            Start-Sleep -Seconds $remain
            Stop-WfRttCapture -Process $rttSession.Process
        }

        $merged = Merge-WfRttLogs -Paths @($rttStdout) -LogDir $logDir -Timestamp $timestamp
        if ($rttOk -and $rttCfg.patterns) {
            $rttResult = Test-WfLogPatterns -Text $merged.Text -PatternBlock $rttCfg.patterns
            $rttOk = $rttResult.pass
            $rttDetail = $rttResult.detail
            $script:WfReport.rtt_checks = $rttResult.checks
            $script:WfReport.rtt_log = $merged.SeggerCopy
        }
    } elseif ($hostEnabled) {
        $phaseIdx++
        $hostTitle = if ($cfg.host_test.title) { $cfg.host_test.title } else { '主机联调测试' }
        Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name $hostTitle
        if ($rttWanted -and -not $rttCanRun) {
            Write-WfWarn "RTT 终检已跳过（需要探针 $($rttCfg.requires_probe)，当前 $Probe）"
        }
        $hostResult = Invoke-WfHostTest -HostTestConfig $cfg.host_test -LogPath $hostLog -ExtraArgs $hostArgs
        Add-WfStep 'host_test' $hostResult.Pass "exit=$($hostResult.ExitCode)"
        if ($rttWanted -and -not $rttCanRun) { $rttDetail = "skipped requires $($rttCfg.requires_probe)" }
    } elseif ($rttCanRun) {
        $phaseIdx++
        $settleLabel = if ($cfg.pipeline.settle.label) { $cfg.pipeline.settle.label } else { 'RTT 连接与台架窗口' }
        $phaseName = if ($rttBackend -eq 'openocd-rtt') {
            'RTT 日志采集与模式终检 (OpenOCD / DAPLink)'
        } else {
            'RTT 日志采集与模式终检 (J-Link)'
        }
        Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name $phaseName
        if ($settleSec -gt 0) { Write-WfInfo $settleLabel }

        $rttStdout = Join-Path $logDir "rtt-$($cfg.id)-$timestamp.log"
        $obs = Invoke-WfRttObservation -RttCfg $rttCfg -ElfRelative $p.ElfRelative `
            -Device $p.Device -JlinkSpeed $p.JlinkSpeed `
            -SettleSeconds $settleSec -CaptureSeconds $captureSec `
            -RttLogPath $rttStdout -LogDir $logDir -Timestamp $timestamp

        if ($settleSec -gt 0) {
            $settleNote = if ($rttBackend -eq 'openocd-rtt') { "${settleSec}s (during openocd-rtt TCP)" } else { "${settleSec}s (during RTT)" }
            Add-WfStep 'settle' $true $settleNote
        } else {
            Add-WfStep 'settle' $true 'skipped'
        }

        if (-not $obs.Started) {
            $rttOk = $false
            $rttDetail = $obs.Detail
        } elseif ($rttCfg.patterns) {
            $stripTerm = ($obs.Backend -eq 'openocd-rtt')
            $rttResult = Test-WfLogPatterns -Text $obs.Text -PatternBlock $rttCfg.patterns -StripRttTerminal:$stripTerm
            $rttOk = $rttResult.pass
            $rttDetail = "$($obs.Detail); $($rttResult.detail)"
            $script:WfReport.rtt_checks = $rttResult.checks
            $script:WfReport.rtt_log = if ($obs.SeggerCopy) { $obs.SeggerCopy } else { $rttStdout }
            $script:WfReport.rtt_backend = $obs.Backend
        } else {
            $rttOk = $obs.Pass
            $rttDetail = $obs.Detail
            $script:WfReport.rtt_backend = $obs.Backend
        }
    } else {
        if ($cfg.pipeline.settle.enabled -ne $false -and $settleSec -gt 0) {
            $phaseIdx++
            $settleLabel = if ($cfg.pipeline.settle.label) { $cfg.pipeline.settle.label } else { '外设就绪等待' }
            Write-WfPhase -Index $phaseIdx -Total $phaseTotal -Name $settleLabel
            Write-WfInfo "等待 ${settleSec}s ..."
            Start-Sleep -Seconds $settleSec
            Add-WfStep 'settle' $true "${settleSec}s"
        }
        if ($SkipHostTest -or $cfg.host_test.enabled -ne $true) {
            Add-WfStep 'host_test' $true 'skipped'
        }
    }

    # 补全未执行的步骤记录（便于报告结构一致）
    $stepNames = @($script:WfReport.steps | ForEach-Object { $_.name })
    if ($stepNames -notcontains 'host_test') {
        Add-WfStep 'host_test' $true 'skipped'
    }
    if ($rttWanted) {
        if ($stepNames -notcontains 'rtt') { Add-WfStep 'rtt' $rttOk $rttDetail }
        if ($rttOk) { Write-WfOk "RTT 终检: $rttDetail" } elseif ($rttDetail -notmatch 'skipped') { Write-WfFail "RTT 终检: $rttDetail" }
    } else {
        if ($stepNames -notcontains 'rtt') { Add-WfStep 'rtt' $true 'disabled in profile' }
    }

    # 汇总门禁
    $gateNames = @('build', 'flash', 'host_test', 'rtt')
    $allPass = $true
    foreach ($s in $script:WfReport.steps) {
        if (($gateNames -contains $s.name) -and -not $s.pass) { $allPass = $false }
    }

    $extra = @("Host log: $hostLog")
    Export-WfReport -Pass $allPass `
        -Summary $(if ($allPass) { '全部门禁通过' } else { '存在未通过门禁，详见报告' }) `
        -DebugHint $debugHint `
        -JsonPath $reportJson -TxtPath $reportTxt -ExtraLines $extra

    exit $(if ($allPass) { 0 } else { 1 })
}
