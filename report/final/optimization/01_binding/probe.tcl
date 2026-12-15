connect
after 1000
puts [targets]
foreach p [targets -target-properties -filter {name == "xc7z020" && jtag_cable_product == "Arty Z7"}] {
    puts "ARTY_SERIAL [dict get $p jtag_cable_serial]"
}
disconnect
exit
