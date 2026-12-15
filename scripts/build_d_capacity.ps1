param(
    [Parameter(Mandatory)]
    [ValidateRange(8, 262144)]
    [int]$Capacity,
    [ValidateSet('synth', 'export')]
    [string]$Stage = 'export',
    [string]$WorkRoot = [System.IO.Path]::GetTempPath(),
    [string]$VitisHls = 'C:/Xilinx/Vitis_HLS/2022.1/bin/vitis_hls.bat'
)

$ErrorActionPreference = 'Stop'
$workBase = (Resolve-Path -LiteralPath $WorkRoot).Path
if ($workBase -match '[^\x20-\x7e]') { throw 'Choose an ASCII-only HLS work root.' }
$work = Join-Path $workBase "d$Capacity-$([guid]::NewGuid().ToString('N').Substring(0, 6))"
New-Item -ItemType Directory -Path "$work/src" | Out-Null
$root = Split-Path -Parent $PSScriptRoot
Copy-Item -LiteralPath "$root/hls/axi_lite/fcs_mpc.cpp","$root/hls/axi_lite/fcs_mpc.h" -Destination "$work/src"
Copy-Item -LiteralPath "$PSScriptRoot/build_d_capacity.tcl" -Destination $work
Write-Output "SOC_D_CAPACITY_WORK $work"
$savedCapacity = $env:SOC_D_CAPACITY
$savedStage = $env:SOC_D_STAGE
Push-Location $work
try {
    $env:SOC_D_CAPACITY = "$Capacity"
    $env:SOC_D_STAGE = $Stage
    & $VitisHls -f build_d_capacity.tcl *> console.log
    $code = $LASTEXITCODE
    if ($code -ne 0 -or !(Select-String -Quiet -SimpleMatch "SOC_D_CAPACITY_COMPLETE $Capacity $Stage" -LiteralPath 'console.log')) {
        Get-Content -LiteralPath 'console.log' -Tail 35
        throw "Vitis HLS $Stage failed at $Capacity joints."
    }
    Get-Content -LiteralPath 'p/s/syn/report/fcs_mpc_csynth.rpt' | Select-String '\|Total|\|Available|\|CTRL_s_axi'
} finally {
    $env:SOC_D_CAPACITY = $savedCapacity
    $env:SOC_D_STAGE = $savedStage
    Pop-Location
}
