#!/bin/bash
# build.sh - builds libcl.so and cl_bench on the PYNQ (run from pynq/closed_loop_d8)
set -e
D8="-DFCS_MPC_AXI_LITE_D8"          # MAX_JOINTS=8, same code path as the D8 IP
CXXFLAGS="-std=c++17 -O2 -fPIC -Wno-unknown-pragmas $D8"
CFLAGS="-O2 -fPIC $D8"

gcc $CFLAGS -c ../../arm/motor.c -o motor.o
gcc $CFLAGS -c cl_hw.c           -o cl_hw.o
gcc $CFLAGS -c cl_timer.c        -o cl_timer.o
g++ $CXXFLAGS -c ../../hls/axi_lite/fcs_mpc.cpp -o fcs_mpc.o
g++ $CXXFLAGS -c cl_sw.cpp       -o cl_sw.o

g++ $CXXFLAGS -c cl_loop.cpp -o cl_loop.o
g++ -shared -o libcl.so cl_loop.o cl_sw.o fcs_mpc.o cl_hw.o cl_timer.o motor.o -lm

g++ $CXXFLAGS -DCL_BENCH_MAIN -c cl_loop.cpp -o cl_bench.o
g++ -o cl_bench cl_bench.o cl_sw.o fcs_mpc.o cl_hw.o cl_timer.o motor.o -lm
echo "built libcl.so and cl_bench"
