param(
    [string]$WorkDir = (Join-Path ([System.IO.Path]::GetTempPath()) ('arty-scale-' + [guid]::NewGuid().ToString('N').Substring(0, 8))),
    [string]$Python = 'python',
    [string]$Toolchain,
    [string]$Bitstream,
    [switch]$PynqLinux
)

$ErrorActionPreference = 'Stop'
$bench = Split-Path -Parent $PSScriptRoot
$project = (Resolve-Path (Join-Path $bench '../../..')).Path
$source = Join-Path $project 'hls/axi_lite'
$WorkDir = [IO.Path]::GetFullPath($WorkDir)
if ($WorkDir -match '[^\u0020-\u007e]' -or (Test-Path -LiteralPath $WorkDir)) {
    throw 'Choose a new, ASCII-only staging directory.'
}
New-Item -ItemType Directory -Path $WorkDir | Out-Null
foreach ($file in 'scale.cpp', 'save_vfp.S', 'scale.py', 'run_pynq.py') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $WorkDir
}
foreach ($file in 'start.S', 'ocm.ld', 'capture.tcl') {
    Copy-Item -LiteralPath (Join-Path $bench $file) -Destination $WorkDir
}
Copy-Item -LiteralPath (Join-Path $source 'fcs_mpc.cpp') -Destination $WorkDir
Copy-Item -LiteralPath (Join-Path $bench '../d8/xfcs_mpc_hw.h') -Destination $WorkDir
if ($Bitstream) {
    if ($PynqLinux) {
        $handoff = [IO.Path]::ChangeExtension($Bitstream, 'hwh')
        Copy-Item -LiteralPath $Bitstream -Destination (Join-Path $WorkDir 'fcs_overlay_d8.bit')
        Copy-Item -LiteralPath $handoff -Destination (Join-Path $WorkDir 'fcs_overlay_d8.hwh')
    } else {
        Copy-Item -LiteralPath $Bitstream -Destination (Join-Path $WorkDir 'fcs_arty_d8.bit')
    }
}

$header = Get-Content -Raw -LiteralPath (Join-Path $source 'fcs_mpc.h')
$stagedHeader = $header.Replace('constexpr int MAX_JOINTS = 4;', 'constexpr int MAX_JOINTS = 32;')
if ($stagedHeader -eq $header) {
    throw 'The kernel header no longer contains the expected software joint capacity.'
}
Set-Content -LiteralPath (Join-Path $WorkDir 'fcs_mpc.h') -Value $stagedHeader -Encoding ASCII
& $Python -B (Join-Path $PSScriptRoot 'scale.py') generate (Join-Path $WorkDir 'scale_vectors.inc')
if ($LASTEXITCODE -ne 0) { throw 'Vector generation failed.' }

if ($PynqLinux) {
    if (!$Toolchain) { $Toolchain = 'C:/Xilinx/Vitis/2022.1/gnu/aarch32/nt/gcc-arm-linux-gnueabi/bin' }
    $compiler = Join-Path $Toolchain 'arm-linux-gnueabihf-g++.exe'
} else {
    if (!$Toolchain) { $Toolchain = 'C:/Xilinx/Vitis/2022.1/gnu/aarch32/nt/gcc-arm-none-eabi/bin' }
    $compiler = Join-Path $Toolchain 'arm-none-eabi-g++.exe'
}
$target = @('-mcpu=cortex-a9', '-marm', '-mfpu=neon', '-mfloat-abi=hard')
$flags = @('-O2', '-std=c++14', '-ffp-contract=off', '-ffreestanding', '-fno-exceptions',
           '-fno-rtti', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables',
           '-Wall', '-Wextra', '-Werror')
Push-Location $WorkDir
try {
    & $compiler @target @flags -Wno-unknown-pragmas -Wno-unused-label -c fcs_mpc.cpp -o fcs_mpc.o
    if ($LASTEXITCODE -ne 0) { throw 'ARM kernel build failed.' }
    & $compiler @target @flags -c scale.cpp -o scale.o
    if ($LASTEXITCODE -ne 0) { throw 'Benchmark build failed.' }
    if ($PynqLinux) {
        & $compiler @target -static scale.o fcs_mpc.o -o scale_arm
    } else {
        & $compiler @target -nostdlib '-Wl,--build-id=none,-z,max-page-size=0x1000,-Map=benchmark.map' -T ocm.ld start.S save_vfp.S scale.o fcs_mpc.o -lc -lgcc -o benchmark.elf
    }
    if ($LASTEXITCODE -ne 0) { throw 'Benchmark link failed.' }
} finally {
    Pop-Location
}
Write-Output $WorkDir
