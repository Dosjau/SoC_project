#!/bin/sh
set -eu
export LC_ALL=C

case "$(uname -m)" in
    armv7l|armv8l) ;;
    *)
        echo 'Run this kit on the 32-bit ARM Linux target, such as a PYNQ-Z1.' >&2
        exit 2
        ;;
esac

kit=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-arm_capture}
cpu=${BENCH_CPU:-0}
freq="/sys/devices/system/cpu/cpu${cpu}/cpufreq"
mkdir -- "$out"
{
    uname -smr
    printf 'CPU=%s\nTimer=CLOCK_MONOTONIC_RAW\nScope=fcs_mpc only\n' "$cpu"
    sha256sum "$kit/scale_arm" "$kit/scale_vectors.inc"
    if [ -r "$freq/scaling_governor" ]; then
        printf 'CPU governor=%s\n' "$(cat "$freq/scaling_governor")"
    fi
    if [ -r "$freq/scaling_cur_freq" ]; then
        printf 'CPU kHz before=%s\n' "$(cat "$freq/scaling_cur_freq")"
    fi
} > "$out/metadata.txt"

if ! taskset -c "$cpu" "$kit/scale_arm" --arm-only "$out/results.bin" > "$out/run.log" 2>&1; then
    cat "$out/run.log" >&2
    if [ ! -s "$out/results.bin" ]; then
        exit 1
    fi
fi

if [ -r "$freq/scaling_cur_freq" ]; then
    printf 'CPU kHz after=%s\n' "$(cat "$freq/scaling_cur_freq")" >> "$out/metadata.txt"
fi
python3 "$kit/scale.py" decode "$out/results.bin" "$out/samples.csv" "$out/summary.csv" --platform arm-linux
