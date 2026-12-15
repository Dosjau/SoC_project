# Run only after a graceful OS shutdown and confirmation of the U-Boot prompt.
if {$argc != 3} {error "Expected Arty serial, matching ps7_init.tcl and board_idle.elf"}
lassign $argv serial init elf
proc select_arty {name} {
    global serial
    set f [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    if {[llength [targets -target-properties -filter $f]] != 1} {error "Expected one target $name"}
    targets -set -filter $f
}
connect
after 2500
select_arty "ARM Cortex-A9 MPCore #1"
if {![dict get [lindex [targets -target-properties -filter "name == \"ARM Cortex-A9 MPCore #1\" && jtag_cable_serial == \"$serial\""] 0] suspended]} {stop}
select_arty "ARM Cortex-A9 MPCore #0"
stop
rst -processor
after 400
select_arty "APU"
source $init
ps7_init
ps7_post_config
# Match the reference bare-metal memory map, with only OCM bank 3 mapped high.
# Linux has shut down, both cores are stopped, and the standalone app lives in DDR.
mwr 0xf8000008 0xdf0d
set ocm [lindex [mrd -value 0xf8000910] 0]
mwr 0xf8000910 [expr {($ocm & ~15) | 8}]
mwr 0xf8000004 0x767b
if {([lindex [mrd -value 0xf8000910] 0] & 15) != 8} {error "OCM remap verification failed"}
select_arty "ARM Cortex-A9 MPCore #0"
dow $elf
con
after 600
stop
puts "IDLE_PC [rrd pc] CPSR [rrd cpsr] MMU [rrd cp15 c1 sctlr]"
con
disconnect
puts "D8_STANDALONE_READY"
exit

