set root /apatb_fcs_mpc_top/AESL_inst_fcs_mpc
set names {ap_clk ap_start ap_done idx_out_we0 idx_out_d0 cost_out_we0 cost_out_d0}
open_vcd {slide9.vcd}
foreach n $names {
  set sig [get_objects $root/$n]
  if {![llength $sig]} {error "Missing $n"}
  log_vcd $sig
  log_wave $sig
}
run 50000 ns
close_vcd
quit
