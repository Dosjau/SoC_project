set top fcs_mpc
set sources [list hls/fcs_mpc.cpp]
set testbench [list tests/tb_fcs_mpc.cpp]
set stage csim
if {[info exists env(SOC_HLS_STAGE)] && $env(SOC_HLS_STAGE) ne ""} {
    set stage $env(SOC_HLS_STAGE)
}
set project build/hls_single_joint_$stage
if {[info exists env(SOC_HLS_JOINTS)] && $env(SOC_HLS_JOINTS) eq "4"} {
    set top fcs_mpc_multi4
    set testbench [list tests/tb_fcs_mpc_multi4.cpp]
    set project build/hls_multi4_$stage
    set directives tests/multi4_directives.tcl
    if {[info exists env(SOC_HLS_ARCHITECTURE)] && $env(SOC_HLS_ARCHITECTURE) eq "D"} {
        set top fcs_mpc_multi4_hybrid
        set tb_flags {-DFCS_MPC_MULTI_TOP=fcs_mpc_multi4_hybrid}
        set project build/hls_multi4_hybrid_$stage
    }
}
if {[info exists env(SOC_HLS_PROJECT)] && $env(SOC_HLS_PROJECT) ne ""} {
    set project $env(SOC_HLS_PROJECT)
}
if {[info exists env(SOC_HLS_REPLAY)] && $env(SOC_HLS_REPLAY) ne ""} {
    if {![file isfile $env(SOC_HLS_REPLAY)]} {
        error "Replay file does not exist: $env(SOC_HLS_REPLAY)"
    }
    set tb_args [list [file normalize $env(SOC_HLS_REPLAY)]]
}
