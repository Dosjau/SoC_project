#!/bin/bash
# build.sh - builds the SD image sd/BOOT.BIN (boot loader + D8 bitstream + application)
#
# Runs on Ubuntu 24.04 or WSL, no Vitis needed:
#   sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi \
#                    libstdc++-arm-none-eabi-newlib bootgen-xlnx git unzip curl
#
#   ./build.sh                  build sd/BOOT.BIN
#   BIT=my_d8.bit ./build.sh    use another D8 bitstream (100 MHz, IP at 0x40000000)
#   MOCK=1 ./build.sh           emulator test build, software model instead of the IP
#
# AI-assisted (Claude).
set -eu
cd "$(dirname "$0")"
HERE=$PWD
REPO=$(cd ../.. && pwd)
MOCK=${MOCK:-}
BIT=${BIT:-}
W=${WORK:-$REPO/build/baremetal}${MOCK:+_mock}
DL=${DOWNLOADS:-$REPO/build/downloads}
mkdir -p "$W/obj" "$W/inc" "$DL" sd

# --- Third-party sources, pinned ------------------------------------------------
ESW=$DL/embeddedsw                      # Xilinx boot loader + standalone BSP (MIT)
if [ ! -d "$ESW/lib" ]; then
    git clone -q --depth 1 -b xilinx_v2022.1 --filter=blob:none --sparse \
        https://github.com/Xilinx/embeddedsw "$ESW"
    git -C "$ESW" sparse-checkout set lib/sw_apps/zynq_fsbl lib/bsp/standalone \
        lib/sw_services/xilffs XilinxProcessorIPLib/drivers/{sdps,devcfg,uartps}
fi
PS7=$DL/ps7                             # Digilent's generated clock/DDR/pin set-up
if [ ! -f "$PS7/ps7_init.h" ]; then
    mkdir -p "$PS7"
    for f in ps7_init.c ps7_init.h; do
        curl -fsSL -o "$PS7/$f" "https://raw.githubusercontent.com/Digilent/Petalinux-Arty-Z7-20/43dca7d99acccf50b5ae94d35b1a16747b6f5020/Arty-Z7-20/project-spec/hw-description/$f"
    done
fi
if [ -z "$BIT" ]; then                  # routed D8 baseline from the optimisation study
    unzip -q -o -j "$REPO/report/final/optimization/D8_Arty_DSP_experiment.zip" \
        D8-baseline/fcs_arty_d8.bit -d "$W"
    BIT=$W/fcs_arty_d8.bit
fi

# --- Compile ----------------------------------------------------------------------
P=arm-none-eabi-
CPU="-mcpu=cortex-a9 -mfpu=vfpv3 -mfloat-abi=hard"
S=$ESW/lib/bsp/standalone/src
D=$ESW/XilinxProcessorIPLib/drivers
F=$ESW/lib/sw_services/xilffs/src
cp bsp/*.h "$W/inc/"
INC="-I$W/inc -I$S/common -I$S/arm/common -I$S/arm/common/gcc -I$S/arm/cortexa9 -I$S/arm/cortexa9/gcc
     -I$D/sdps/src -I$D/devcfg/src -I$D/uartps/src -I$F/include"
LIBFLAGS="$CPU -O2 -w -ffunction-sections -fdata-sections $INC"

obj() { local o="$W/obj/$1.o"; shift; "$@" -o "$o"; }

BSPOBJ=()
for f in "$S"/arm/cortexa9/gcc/{asm_vectors,boot,cpu_init,translation_table,xil-crt0}.S \
         "$S"/arm/cortexa9/{xil_cache,xil_mmu,xtime_l,usleep,sleep,xil_misc_psreset_api}.c \
         "$S"/arm/common/{vectors,xil_exception,putnum}.c \
         "$S"/arm/common/gcc/{_exit,_sbrk,sbrk,close,errno,fstat,getpid,isatty,kill,lseek,read,write}.c \
         "$S"/common/{print,xil_printf,xil_assert,xil_util,xil_mem,xil_sleepcommon,xplatform_info}.c \
         "$D"/sdps/src/{xsdps,xsdps_card,xsdps_host,xsdps_options,xsdps_g,xsdps_sinit}.c \
         "$D"/devcfg/src/{xdevcfg,xdevcfg_g,xdevcfg_hw,xdevcfg_intr,xdevcfg_sinit}.c \
         "$D"/uartps/src/xuartps_hw.c "$F"/{diskio,ff,ffsystem}.c bsp/outbyte.c; do
    n=bsp_$(basename "${f%.*}")
    obj "$n" ${P}gcc $LIBFLAGS -c "$f"
    BSPOBJ+=("$W/obj/$n.o")
done

crt() { ${P}gcc $CPU -print-file-name="$1"; }
LINK="$CPU -nostartfiles -Wl,--gc-sections,--build-id=none,--no-warn-rwx-segments"

# First-stage boot loader, unmodified
FS=$ESW/lib/sw_apps/zynq_fsbl/src
FSBLOBJ=()
for f in main image_mover pcap sd md5 fsbl_hooks nand nor qspi rsa; do
    obj "fsbl_$f" ${P}gcc $LIBFLAGS -DFSBL_DEBUG_INFO -I"$PS7" -I"$FS" -c "$FS/$f.c"
    FSBLOBJ+=("$W/obj/fsbl_$f.o")
done
obj fsbl_handoff ${P}gcc $LIBFLAGS -I"$FS" -c "$FS/fsbl_handoff.S"
obj fsbl_ps7     ${P}gcc $LIBFLAGS -I"$PS7" -c "$PS7/ps7_init.c"
FSBLOBJ+=("$W/obj/fsbl_handoff.o" "$W/obj/fsbl_ps7.o")
${P}gcc $LINK -T "$FS/lscript.ld" -o "$W/fsbl.elf" "$(crt crti.o)" "$(crt crtbegin.o)" \
    "${FSBLOBJ[@]}" "${BSPOBJ[@]}" -lc -lgcc "$(crt crtend.o)" "$(crt crtn.o)"

# Application: same kernel flags as pynq/closed_loop_d8/build.sh
D8="-DFCS_MPC_AXI_LITE_D8 ${MOCK:+-DCL_MOCK_IP}"
PYNQ=$REPO/pynq/closed_loop_d8
APPINC="-I$HERE -I$PYNQ $INC"
WARN="-Wall -Wextra -Wno-unknown-pragmas -Wno-unused-label"
CXX="${P}g++ $CPU -std=gnu++17 -O2 -fno-exceptions -fno-rtti -fno-threadsafe-statics $WARN $D8 $APPINC"
CCC="${P}gcc $CPU -std=gnu11 -O2 $WARN $D8 $APPINC"
obj app_motor   $CCC -c "$REPO/arm/motor.c"
obj app_hw      $CCC -c cl_hw_bare.c
obj app_timer   $CCC -c cl_timer_bare.c
obj app_fcs_mpc $CXX -c "$REPO/hls/axi_lite/fcs_mpc.cpp"
obj app_sw      $CXX -c "$PYNQ/cl_sw.cpp"
obj app_loop    $CXX -c "$PYNQ/cl_loop.cpp"
obj app_main    $CXX -c main.cpp
APPOBJ=("$W"/obj/app_{motor,hw,timer,fcs_mpc,sw,loop,main}.o)
if [ -n "$MOCK" ]; then
    obj app_mock $CXX -c mock_ip.cpp
    APPOBJ+=("$W/obj/app_mock.o")
fi
${P}g++ $LINK -T bsp/app.ld -o "$W/closed_loop_d8.elf" "$(crt crti.o)" "$(crt crtbegin.o)" \
    "${APPOBJ[@]}" "${BSPOBJ[@]}" -lstdc++ -lm -lc -lgcc "$(crt crtend.o)" "$(crt crtn.o)"
${P}size "$W/fsbl.elf" "$W/closed_loop_d8.elf"

# --- Package ----------------------------------------------------------------------
cat > "$W/boot.bif" <<BIF
the_ROM_image:
{
    [bootloader] $W/fsbl.elf
    $BIT
    $W/closed_loop_d8.elf
}
BIF
if [ -n "$MOCK" ]; then OUT=$W/BOOT.BIN; else OUT=$HERE/sd/BOOT.BIN; fi
bootgen -arch zynq -image "$W/boot.bif" -w on -o "$OUT"
ls -l "$OUT"
