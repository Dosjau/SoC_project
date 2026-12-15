# Vitis HLS 2022.1. Run in a fresh ASCII staging directory.
if {![info exists env(SOC_D_CAPACITY)] || ![info exists env(SOC_D_STAGE)] ||
    ![string is integer -strict $env(SOC_D_CAPACITY)] ||
    $env(SOC_D_CAPACITY) < 8 || $env(SOC_D_STAGE) ni {synth export}} {
    error "Set SOC_D_CAPACITY and SOC_D_STAGE before calling vitis_hls -f build_d_capacity.tcl"
}
set capacity $env(SOC_D_CAPACITY)
set stage $env(SOC_D_STAGE)
if {[file exists p]} {
    error "Choose a fresh staged working directory"
}
open_project p
set_top fcs_mpc
set flags "-ffp-contract=off -DFCS_MPC_AXI_LITE_D8 -DFCS_MPC_AXI_LITE_D_CAPACITY=$capacity"
add_files -cflags $flags src/fcs_mpc.cpp
open_solution s -flow_target vivado
set_part xc7z020clg400-1
create_clock -period 10 -name default
config_op fmul -impl meddsp
set_directive_loop_tripcount -min 1 -max [expr {($capacity + 3) / 4}] fcs_mpc/JOINT_GROUPS
config_export -library axi_lite_dcap
csynth_design
if {$stage eq "export"} {
    export_design -format ip_catalog
}
puts "SOC_D_CAPACITY_COMPLETE $capacity $stage"
exit
