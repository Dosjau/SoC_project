[CmdletBinding()]
param(
    [string]$GoldenCsv,
    [switch]$AxiLite,
    [ValidateRange(0, 2147483647)]
    [int]$ReplaySamples = 0,
    [ValidateSet('1', '4', '8')]
    [int]$Joints = 1,
    [ValidateSet('B', 'C', 'D')]
    [string]$Architecture = 'C',
    [ValidateSet('csim', 'synth', 'cosim', 'export', 'impl')]
    [string]$Stage = 'csim',
    [string]$VitisHls = 'C:/Xilinx/Vitis_HLS/2022.1/bin/vitis_hls.bat',
    [string]$WorkRoot = [System.IO.Path]::GetTempPath()
)

$ErrorActionPreference = 'Stop'
if ($AxiLite -and -not $PSBoundParameters.ContainsKey('Architecture')) {
    $Architecture = 'D'
}
if ($Architecture -eq 'B' -and -not $AxiLite) {
    throw 'Architecture B requires -AxiLite.'
}
if ($Joints -eq 8 -and (-not $AxiLite -or $Architecture -ne 'D')) {
    throw '-Joints 8 requires the AXI-Lite architecture D.'
}
if ($GoldenCsv -and $Joints -ne 1 -and -not $AxiLite) {
    throw 'The v1 golden CSV format represents one joint. Run replay with -Joints 1.'
}
if ($Joints -eq 1 -and $Architecture -eq 'D' -and -not $AxiLite) {
    throw 'The hybrid architecture requires -Joints 4.'
}
if ($ReplaySamples -gt 0 -and (-not $AxiLite -or -not $GoldenCsv)) {
    throw '-ReplaySamples requires -AxiLite and -GoldenCsv.'
}
$repo = Split-Path -Parent $PSScriptRoot
$kernel = if ($AxiLite) { 'hls/axi_lite' } else { 'hls' }
foreach ($name in @('fcs_mpc.h', 'fcs_mpc.cpp')) {
    if (-not (Test-Path -LiteralPath (Join-Path $repo "$kernel/$name") -PathType Leaf)) {
        throw "Missing kernel file: $kernel/$name"
    }
}
$launcher = (Resolve-Path -LiteralPath $VitisHls).Path
$workRootPath = (Resolve-Path -LiteralPath $WorkRoot).Path
if ($workRootPath -match '[^\x20-\x7e]') {
    throw 'Choose an existing ASCII directory with -WorkRoot for Vitis HLS.'
}

# Vivado can exceed MAX_PATH when it expands an HLS IP in a deep project tree.
$work = Join-Path $workRootPath ('hls-' + [guid]::NewGuid().ToString('N').Substring(0, 12))
New-Item -ItemType Directory -Path $work | Out-Null
$variant = if ($AxiLite) { "AXI-Lite, architecture $Architecture" } else { "$Joints joint(s), architecture $Architecture" }
Write-Host "Vitis HLS workspace ($Stage, $variant): $work"
Copy-Item -LiteralPath (Join-Path $repo 'hls') -Destination $work -Recurse
New-Item -ItemType Directory -Path "$work/tests","$work/scripts" | Out-Null
$bench = if ($AxiLite) { 'tb_fcs_mpc_axi_lite.cpp' } elseif ($Joints -eq 1) { 'tb_fcs_mpc.cpp' } else { 'tb_fcs_mpc_multi4.cpp' }
$config = if ($AxiLite) { 'csim_axi_lite.tcl' } else { 'csim_single_joint.tcl' }
Copy-Item -LiteralPath "$repo/tests/$bench","$repo/tests/$config" -Destination "$work/tests"
if ($Joints -eq 4 -or $AxiLite) {
    Copy-Item -LiteralPath "$repo/tests/multi4_directives.tcl" -Destination "$work/tests"
}
if ($AxiLite) {
    Copy-Item -LiteralPath "$repo/tests/axi_lite_directives.tcl" -Destination "$work/tests"
}
Copy-Item -LiteralPath "$repo/scripts/run_hls.tcl" -Destination "$work/scripts"

$replayFile = $null
if ($GoldenCsv) {
    $trace = (Resolve-Path -LiteralPath $GoldenCsv).Path
    $replayFile = Join-Path $work 'golden_replay.txt'
    $replayOptions = @('--replay-output', $replayFile)
    if ($AxiLite) { $replayOptions += '--replay-with-cost' }
    & python -X utf8 "$repo/scripts/check_trace.py" $trace @replayOptions
    if ($LASTEXITCODE -ne 0) { throw 'Golden trace validation failed.' }
}

$saved = @{}
$settings = @{
    SOC_HLS_CONFIG = Join-Path $work "tests/$config"
    SOC_HLS_REPLAY = $replayFile
    SOC_HLS_PROJECT = if ($Stage -eq 'impl') { 'out' } else { $null }
    SOC_HLS_STAGE = $Stage
    SOC_HLS_JOINTS = [string]$Joints
    SOC_HLS_ARCHITECTURE = $Architecture.ToUpperInvariant()
    SOC_HLS_REPLAY_SAMPLES = [string]$ReplaySamples
}
Push-Location -LiteralPath $work
try {
    foreach ($name in $settings.Keys) {
        $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
        [Environment]::SetEnvironmentVariable($name, $settings[$name], 'Process')
    }
    & $launcher -f scripts/run_hls.tcl | Tee-Object -Variable transcript
    if ($LASTEXITCODE -ne 0 -or $transcript -notcontains "SOC_HLS_COMPLETE $Stage") {
        throw "Vitis HLS $Stage failed. See $work/vitis_hls.log."
    }
} finally {
    foreach ($name in $saved.Keys) {
        [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process')
    }
    Pop-Location
}
