param(
    [Parameter(Mandatory)]
    [ValidateRange(8, 262144)]
    [int]$Capacity,
    [Parameter(Mandatory)]
    [string]$IpRepo,
    [ValidateSet('synth', 'impl')]
    [string]$Stage = 'impl',
    [string]$WorkRoot = [System.IO.Path]::GetTempPath(),
    [string]$Vivado = 'C:/Xilinx/Vivado/2022.1/bin/vivado.bat',
    [string]$BoardRepo = 'C:/Xilinx/Vivado/2022.1/data/boards/board_files'
)

$ErrorActionPreference = 'Stop'
$workBase = (Resolve-Path -LiteralPath $WorkRoot).Path
$sourceIp = (Resolve-Path -LiteralPath $IpRepo).Path
if ($workBase -match '[^\x20-\x7e]') { throw 'Choose an ASCII-only Vivado work root.' }
if (!(Test-Path -LiteralPath "$sourceIp/component.xml")) { throw 'Package the capacity IP before building.' }
$work = Join-Path $workBase "az$Capacity-$([guid]::NewGuid().ToString('N').Substring(0, 6))"
New-Item -ItemType Directory -Path $work | Out-Null
$root = Split-Path -Parent $PSScriptRoot
Copy-Item -LiteralPath "$root/results/arty_z7_20/benchmark/build_arty.tcl" -Destination $work
$stageArgs = if ($Stage -eq 'synth') { @('synth') } else { @() }
$marker = if ($Stage -eq 'synth') { 'SOC_OVERLAY_SYNTH_COMPLETE' } else { 'SOC_OVERLAY_COMPLETE' }
Write-Output "SOC_D_CAPACITY_ARTY_WORK $work"
Push-Location $work
try {
    & $Vivado -mode batch -source build_arty.tcl -tclargs $BoardRepo $sourceIp "dcap$Capacity" @stageArgs *> console.log
    $code = $LASTEXITCODE
    if ($code -ne 0 -or !(Select-String -Quiet -SimpleMatch $marker -LiteralPath 'console.log')) {
        Get-Content -LiteralPath 'console.log' -Tail 35
        $implLog = 'v/v.runs/impl_1/runme.log'
        if (Test-Path -LiteralPath $implLog) {
            Get-Content -LiteralPath $implLog -Tail 35
        }
        throw "Vivado $Stage failed at $Capacity joints."
    }
    $report = if ($Stage -eq 'synth') { 'utilization_synth.rpt' } else { 'overlay/utilization_routed.rpt' }
    Select-String -LiteralPath $report -Pattern '\| Slice LUTs\s|\| Block RAM Tile\s|\| DSPs\s' | ForEach-Object Line
} finally {
    Pop-Location
}
