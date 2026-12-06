#!/bin/sh
# *** Made with Claude ***
# Builds architecture A for the timing sweep: same core source as the board,
# only MAX_JOINTS raised from 4 to 32 (in a generated copy; hls/ is not changed).
set -e
mkdir -p build_sweep
sed 's/MAX_JOINTS = 4;/MAX_JOINTS = 32;/' ../../hls/axi_lite/fcs_mpc.h > build_sweep/fcs_mpc.h
grep -q 'MAX_JOINTS = 32;' build_sweep/fcs_mpc.h || { echo "MAX_JOINTS edit failed"; exit 1; }
cp  ../../hls/axi_lite/fcs_mpc.cpp build_sweep/
g++ -O2 -std=c++14 -ffp-contract=off -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard \
    -Wno-unknown-pragmas build_sweep/fcs_mpc.cpp bench_a.cpp -I build_sweep -o bench_a -lm
echo "built ./bench_a"
