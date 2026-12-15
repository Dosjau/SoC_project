"""Reproduce the two-candidate build using the original D8-fabric settings."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys


def run(command, work, filename):
    with (work / filename).open("w") as log:
        subprocess.run(command, cwd=work, stdout=log, stderr=subprocess.STDOUT, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("work", type=Path, help="New, short ASCII path for Xilinx tools")
    parser.add_argument("--xilinx", type=Path, default=Path("C:/Xilinx"))
    parser.add_argument("--compact", action="store_true",
                        help="Allow two cycles per pair to share arithmetic units")
    args = parser.parse_args()
    repo, work = args.repo.resolve(), args.work.resolve()
    here = Path(__file__).resolve().parent
    work.mkdir(parents=True, exist_ok=False)
    shutil.copytree(here / "hls", work / "hls")
    if args.compact:
        kernel = work / "hls/axi_lite/fcs_mpc.cpp"
        head, loop = kernel.read_text().split("\nLEVEL3:\n")
        kernel.write_text(head + "\nLEVEL3:\n" +
                          loop.replace("#pragma HLS PIPELINE II = 1", "#pragma HLS PIPELINE II = 2", 1))
    (work / "tests").mkdir()
    shutil.copy2(repo / "tests/tb_fcs_mpc_axi_lite.cpp", work / "tests")
    shutil.copy2(here / "hls.tcl", work)
    run([sys.executable, "-B", str(repo / "scripts/check_trace.py"), str(repo / "traces/maxon_repeat.csv"),
         "--replay-output", "golden.txt", "--replay-with-cost"], work, "vectors.log")
    run([str(args.xilinx / "Vitis_HLS/2022.1/bin/vitis_hls.bat"), "-f", "hls.tcl"], work, "hls.log")
    impl = repo / "results/arty_z7_20/benchmark/build_arty.tcl"
    (work / "build_arty.tcl").write_text(impl.read_text().replace("-jobs 4", "-jobs 1"))
    vivado = args.xilinx / "Vivado/2022.1"
    run([str(vivado / "bin/vivado.bat"), "-mode", "batch", "-source", "build_arty.tcl",
         "-tclargs", str(vivado / "data/boards/board_files"),
         (work / "p/solution1/impl/ip").as_posix(), "D8"], work, "implementation.log")
    if not (work / "overlay/fcs_arty_d8.bit").is_file():
        raise RuntimeError("Board implementation did not produce a bitstream")
