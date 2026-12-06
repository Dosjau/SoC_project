set top fcs_mpc
set sources [list hls/axi_lite/fcs_mpc.cpp]
set testbench [list tests/tb_fcs_mpc_axi_lite.cpp]
set source_flags {-ffp-contract=off}
set tb_flags {-ffp-contract=off}
set directives tests/axi_lite_directives.tcl
set stage $env(SOC_HLS_STAGE)
set project axi
if {[info exists env(SOC_HLS_ARCHITECTURE)]} {
    switch -- $env(SOC_HLS_ARCHITECTURE) {
        B { append source_flags { -DFCS_MPC_AXI_LITE_REPLICATED} }
        C { append source_flags { -DFCS_MPC_AXI_LITE_SHARED} }
    }
}
if {[info exists env(SOC_HLS_JOINTS)] && $env(SOC_HLS_JOINTS) eq "8"} {
    append source_flags { -DFCS_MPC_AXI_LITE_D8}
    append tb_flags { -DFCS_MPC_AXI_LITE_D8}
}
if {[info exists env(SOC_HLS_REPLAY)] && $env(SOC_HLS_REPLAY) ne ""} {
    if {![file isfile $env(SOC_HLS_REPLAY)]} {
        error "Replay file does not exist: $env(SOC_HLS_REPLAY)"
    }
    set tb_args [list [file normalize $env(SOC_HLS_REPLAY)] $env(SOC_HLS_REPLAY_SAMPLES)]
}
