#!/bin/sh
set -eu
export LC_ALL=C
kit=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-arm_capacity_5461}
cpu=${BENCH_CPU:-0}
case "$(uname -m)" in
    armv7l|armv8l) ;;
    *) echo "Use a 32-bit ARM Linux target (e.g. Zynq-7020)." >&2; exit 2 ;;
esac
mkdir -- "$out"
out=$(cd "$out" && pwd)
(cd "$kit" && sha256sum -c SHA256SUMS) > "$out/fixture_check.log"
freq="/sys/devices/system/cpu/cpu${cpu}/cpufreq"
{
    uname -a
    cat /proc/cpuinfo
    printf 'CPU=%s\nREPEATS=%s\nSIZES=%s\nTimer=CLOCK_MONOTONIC_RAW\nScope=fcs_mpc only\n' "$cpu" "${REPEATS:-10}" "${SIZES:-default}"
    for key in scaling_governor scaling_cur_freq scaling_min_freq scaling_max_freq; do
        if [ -r "$freq/$key" ]; then printf '%s_before=%s\n' "$key" "$(cat "$freq/$key")"; fi
    done
} > "$out/metadata.txt"
set -- "$kit/arm_capacity" "$kit/fixtures" "$out" "${REPEATS:-10}"
if [ -n "${SIZES:-}" ]; then set -- "$@" "$SIZES"; fi
if taskset -c "$cpu" "$@" > "$out/run.log" 2>&1; then
    cat "$out/run.log"
else
    cat "$out/run.log" >&2
    exit 1
fi
if [ -r "$freq/scaling_cur_freq" ]; then
    printf 'scaling_cur_freq_after=%s\n' "$(cat "$freq/scaling_cur_freq")" >> "$out/metadata.txt"
fi
