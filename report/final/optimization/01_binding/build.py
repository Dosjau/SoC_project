"""Build the three 8-joint designs from one revision of the D8 HLS source."""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys


VARIANTS = ("baseline", "maxDSP", "fabric")


def run(command, cwd, log):
    with (cwd / log).open("w", encoding="utf-8") as output:
        subprocess.run(command, cwd=cwd, stdout=output, stderr=subprocess.STDOUT, check=True)


def build(variant, repo, root, xilinx):
    work = root / variant
    work.mkdir(parents=True, exist_ok=False)
    source = repo / "hls/axi_lite"
    kernel = work / "hls/axi_lite"
    kernel.mkdir(parents=True)
    shutil.copy2(source / "fcs_mpc.cpp", kernel)
    shutil.copy2(source / "fcs_mpc.h", kernel)
    (work / "tests").mkdir()
    shutil.copy2(repo / "tests/tb_fcs_mpc_axi_lite.cpp", work / "tests")
    run([sys.executable, "-B", str(repo / "scripts/check_trace.py"),
         str(repo / "traces/maxon_repeat.csv"), "--replay-output", "golden.txt",
         "--replay-with-cost"], work, "vectors.log")
    impl = "maxdsp" if variant == "maxDSP" else "meddsp"
    add_directive = "config_op fadd -impl fabric" if variant == "fabric" else ""
    hls = f"""open_project p
set_top fcs_mpc
set flags {{-ffp-contract=off -DFCS_MPC_AXI_LITE_D8}}
add_files -cflags $flags hls/axi_lite/fcs_mpc.cpp
add_files -tb -cflags $flags tests/tb_fcs_mpc_axi_lite.cpp
open_solution solution1 -flow_target vivado
set_part xc7z020clg400-1
create_clock -period 10 -name default
config_op fmul -impl {impl}
{add_directive}
config_export -library axi_lite_d8
csim_design -argv [list [file normalize golden.txt] 0]
csynth_design
export_design -format ip_catalog
exit
"""
    (work / "hls.tcl").write_text(hls, encoding="ascii")
    (work / "variant.json").write_text(json.dumps({
        "variant": variant, "original_cpp_sha256": hashlib.sha256((source / "fcs_mpc.cpp").read_bytes()).hexdigest(),
        "fmul": impl, "fadd": "fabric" if variant == "fabric" else "default"
    }, indent=2))
    run([str(xilinx / "Vitis_HLS/2022.1/bin/vitis_hls.bat"), "-f", "hls.tcl"], work, "hls.log")
    ip = work / "p/solution1/impl/ip"
    if not (ip / "component.xml").is_file():
        raise RuntimeError(f"Missing IP after HLS export: {ip}")
    bd = repo / "results/arty_z7_20/benchmark/build_arty.tcl"
    (work / "build_arty.tcl").write_text(
        bd.read_text(encoding="utf-8").replace("-jobs 4", "-jobs 1"), encoding="utf-8")
    board = xilinx / "Vivado/2022.1/data/boards/board_files"
    run([str(xilinx / "Vivado/2022.1/bin/vivado.bat"), "-mode", "batch", "-source",
         "build_arty.tcl", "-tclargs", str(board), ip.as_posix(), "D8"], work, "implementation.log")
    if not (work / "overlay/timing_routed.rpt").is_file():
        raise RuntimeError(f"Missing implementation outputs for {variant}")
    return variant


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("scratch", type=Path)
    parser.add_argument("--xilinx", type=Path, default=Path("C:/Xilinx"))
    parser.add_argument("--variants", nargs="+", choices=VARIANTS, default=VARIANTS)
    args = parser.parse_args()
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        pending = {pool.submit(build, v, args.repo.resolve(), args.scratch.resolve(), args.xilinx): v for v in args.variants}
        failed = []
        for task in concurrent.futures.as_completed(pending):
            try:
                print("Implemented", task.result(), flush=True)
            except Exception as error:
                failed.append(pending[task])
                print(pending[task], str(error), file=sys.stderr, flush=True)
    sys.exit(bool(failed))
