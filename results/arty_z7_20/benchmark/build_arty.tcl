# Run in an empty, short-path build directory with Vivado 2022.1.
if {$argc ni {3 4} ||
    ([string tolower [lindex $argv 2]] ni {b c d d8} &&
     ![regexp -nocase {^dcap[1-9][0-9]*$} [lindex $argv 2]]) ||
    ($argc == 4 && [lindex $argv 3] ne "synth")} {
    error "Usage: vivado -mode batch -source build_arty.tcl -tclargs BOARD_REPO IP_REPO {B|C|D|D8|DCAP<joints>} ?synth?"
}
set board_repo [file normalize [lindex $argv 0]]
set ip_repo [file normalize [lindex $argv 1]]
if {![file isdirectory $board_repo] || ![file isfile [file join $ip_repo component.xml]]} {
    error "Provide the Arty Z7-20 board repository and the extracted AXI-Lite IP"
}
if {[file exists v] || [file exists overlay]} {
    error "Choose a fresh build directory"
}

set_param board.repoPaths [list $board_repo]
set parts {}
foreach part [get_board_parts -quiet -latest_file_version] {
    if {[string match -nocase *:arty-z7-20:part0:* $part]} {
        lappend parts $part
    }
}
if {[llength $parts] != 1} {
    error "Expected one Arty Z7-20 board part, found: $parts"
}
set architecture [string tolower [lindex $argv 2]]
set jobs 4
if {[string match dcap* $architecture]} {
    set jobs 2
}
set bd fcs_arty_$architecture
create_project v v -part xc7z020clg400-1
set_property board_part [lindex $parts 0] [current_project]
set_property ip_repo_paths [list $ip_repo] [current_project]
update_ip_catalog

create_bd_design $bd
set ps [create_bd_cell -type ip -vlnv xilinx.com:ip:processing_system7:5.5 ps]
apply_bd_automation -rule xilinx.com:bd_rule:processing_system7 -config {
    make_external "FIXED_IO, DDR" apply_board_preset "1" Master "Disable" Slave "Disable"
} $ps
set_property -dict [list CONFIG.PCW_USE_M_AXI_GP0 1 CONFIG.PCW_EN_CLK0_PORT 1 \
                         CONFIG.PCW_EN_RST0_PORT 1 CONFIG.PCW_FPGA0_PERIPHERAL_FREQMHZ 100] $ps
set axi [create_bd_cell -type ip -vlnv xilinx.com:ip:axi_interconnect:2.1 axi]
set_property -dict [list CONFIG.NUM_SI 1 CONFIG.NUM_MI 1] $axi
set rst [create_bd_cell -type ip -vlnv xilinx.com:ip:proc_sys_reset:5.0 rst]
create_bd_cell -type ip -vlnv xilinx.com:ip:xlconstant:1.1 locked
set_property -dict [list CONFIG.CONST_WIDTH 1 CONFIG.CONST_VAL 1] [get_bd_cells locked]
set ip_library axi_lite
if {$architecture eq "d8"} {
    set ip_library axi_lite_d8
} elseif {[string match dcap* $architecture]} {
    set ip_library axi_lite_dcap
}
create_bd_cell -type ip -vlnv xilinx.com:${ip_library}:fcs_mpc:1.0 fcs_mpc_0

connect_bd_intf_net [get_bd_intf_pins ps/M_AXI_GP0] [get_bd_intf_pins axi/S00_AXI]
connect_bd_intf_net [get_bd_intf_pins axi/M00_AXI] [get_bd_intf_pins fcs_mpc_0/s_axi_CTRL]
connect_bd_net [get_bd_pins ps/FCLK_CLK0] [get_bd_pins {ps/M_AXI_GP0_ACLK
    axi/ACLK axi/S00_ACLK axi/M00_ACLK rst/slowest_sync_clk fcs_mpc_0/ap_clk}]
connect_bd_net [get_bd_pins ps/FCLK_RESET0_N] [get_bd_pins rst/ext_reset_in]
connect_bd_net [get_bd_pins locked/dout] [get_bd_pins rst/dcm_locked]
connect_bd_net [get_bd_pins rst/interconnect_aresetn] [get_bd_pins axi/ARESETN]
connect_bd_net [get_bd_pins rst/peripheral_aresetn] [get_bd_pins {axi/S00_ARESETN
    axi/M00_ARESETN fcs_mpc_0/ap_rst_n}]
if {[string match dcap* $architecture]} {
    set component [open [file join $ip_repo component.xml] r]
    set metadata [read $component]
    close $component
    if {![regexp {<spirit:range[^>]*>([0-9]+)</spirit:range>} $metadata _ bytes]} {
        error "Could not read the generated AXI-Lite window size"
    }
    set range [format 0x%x [expr {max($bytes, 65536)}]]
    assign_bd_address -target_address_space [get_bd_addr_spaces ps/Data] \
        -offset 0x40000000 -range $range [get_bd_addr_segs fcs_mpc_0/s_axi_CTRL/Reg] -force
} else {
    assign_bd_address
}
validate_bd_design
if {[get_property CONFIG.C_EXT_RESET_HIGH $rst] ne "0"} {
    error "Reset controller did not infer active-low reset from the PS"
}
save_bd_design

set bd_file [get_files $bd.bd]
generate_target all $bd_file
add_files -norecurse [make_wrapper -files $bd_file -top]
set_property top ${bd}_wrapper [current_fileset]
update_compile_order -fileset sources_1
if {$argc == 4} {
    launch_runs synth_1 -jobs $jobs
    wait_on_run synth_1
    if {![string match "synth_design Complete*" [get_property STATUS [get_runs synth_1]]]} {
        error "Vivado synthesis did not complete"
    }
    open_run synth_1
    report_utilization -file utilization_synth.rpt
    puts "SOC_OVERLAY_SYNTH_COMPLETE"
    exit
}
launch_runs impl_1 -to_step write_bitstream -jobs $jobs
wait_on_run impl_1
set status [get_property STATUS [get_runs impl_1]]
if {![string match "write_bitstream Complete*" $status]} {
    error "Vivado implementation failed: $status"
}

set root [get_property DIRECTORY [current_project]]
set bit [file join [get_property DIRECTORY [get_runs impl_1]] ${bd}_wrapper.bit]
set hwh [file join $root v.gen sources_1 bd $bd hw_handoff $bd.hwh]
if {![file isfile $bit] || ![file isfile $hwh]} {
    error "Vivado did not produce both bitstream and hardware handoff"
}
file mkdir overlay
file copy $bit overlay/$bd.bit
file copy $hwh overlay/$bd.hwh
open_run impl_1
report_timing_summary -file overlay/timing_routed.rpt
report_utilization -file overlay/utilization_routed.rpt
puts "SOC_OVERLAY_COMPLETE"
