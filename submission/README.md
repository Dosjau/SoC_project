# Group 4 code and scripts

Use [Group4_SoC_Code_and_Scripts.zip](https://github.com/Dosjau/SoC_project/raw/refs/heads/main/submission/Group4_SoC_Code_and_Scripts.zip) as the single code attachment. The report, presentation and each student's individual evaluation are separate submissions. No peer evaluations are in the archive.

1. Extract the ZIP to a short path. Keep the `Group4_SoC` tree together.
2. Open `README.md`, `docs/FILES.md` and `docs/BUILD.md`. `SOURCE_REVISION.txt` identifies the source commit. `INVENTORY.tsv` lists each included Git file.
3. From inside `Group4_SoC`, use `sha256sum -c SHA256SUMS.txt` on Linux or a compatible checksum tool. Then run `python3 -B scripts/verify_submission.py`. Use `--data-only` if a compiler is unavailable.
4. For Linux feedback, change into `pynq/closed_loop_d8` and run `bash build.sh` followed by `./cl_bench sw 8 4800`. Hardware tests require the matched board and platform described in the local guides.

The ZIP includes the Simulink model, C plant, HLS sources, ARM and FPGA testbenches, constraints in Tcl and IP packages, build scripts, reference trace, controller optimizations, PYNQ-Z1 standalone application and Linux feedback harness. Nested IP and hardware packages retain their original formats. The ZIP omits the historical root executable, older full report, defence deck, duplicate general figures bundle and any earlier submission ZIP.

## Rebuild from Git

From a Git clone, use `python3 scripts/package_submission.py --revision COMMIT --output /path/to/Group4_SoC_Code_and_Scripts.zip`. Replace `COMMIT` with the hash in `SOURCE_REVISION.txt`. Choose a new output file. The script packages the named committed tree, independent of untracked files or workspace edits. The archive's commit is the source snapshot immediately before the ZIP was added to the branch.
