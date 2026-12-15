# Restore the normal SD boot after the dedicated bare-metal session.
if {$argc != 1} {error "Expected Arty serial"}
set f [format {name == "ARM Cortex-A9 MPCore #0" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} [lindex $argv 0]]
connect
set end [expr {[clock milliseconds] + 12000}]
while {![llength [targets -target-properties -filter $f]] && [clock milliseconds] < $end} {after 250}
targets -set -filter $f
rst -system
after 400
set cpu [lindex [targets -target-properties -filter $f] 0]
if {$cpu ne "" && [dict get $cpu suspended]} {
    targets -set -filter $f
    con
}
disconnect
puts "ARTY_NORMAL_BOOT_REQUESTED"
exit
