open_project p
set_top fcs_mpc
set flags {-ffp-contract=off -DFCS_MPC_AXI_LITE_D8}
add_files -cflags $flags hls/axi_lite/fcs_mpc.cpp
add_files -tb -cflags $flags tests/tb_fcs_mpc_axi_lite.cpp
open_solution solution1 -flow_target vivado
set_part xc7z020clg400-1
create_clock -period 10 -name default
config_op fmul -impl meddsp
config_op fadd -impl fabric
config_export -library axi_lite_d8
csim_design -argv [list [file normalize golden.txt] 0]
csynth_design
export_design -format ip_catalog
exit
