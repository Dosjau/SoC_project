# Run through XSDB 2022.1 with the Arty PS and FCLK0 already initialized.
proc select_arty {serial name} {
    set filter [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    targets -set -filter $filter
}

proc read_word {address} {
    return [lindex [mrd -value $address] 0]
}

proc write_words {address filename} {
    set size [file size $filename]
    if {$size == 0 || $size % 4 != 0} {
        error "Expected whole 32-bit words in $filename"
    }
    mwr -bin -file $filename $address [expr {$size / 4}]
}

proc call_controller {phase reset directory} {
    global joints ctrl_addr count_addr reset_addr x_addr idx_out_addr cost_out_addr
    if {([read_word $ctrl_addr] & 4) == 0} {
        error "Controller is not idle"
    }
    write_words $x_addr [file join $directory inputs_$phase.bin]
    mwr $count_addr $joints
    mwr $reset_addr $reset
    mwr $ctrl_addr 1
    set deadline [expr {[clock milliseconds] + 5000}]
    while {([read_word $ctrl_addr] & 2) == 0} {
        if {[clock milliseconds] > $deadline} {
            error "Timeout in phase $phase"
        }
        after 1
    }
    mrd -bin -file [file join $directory actual_index_$phase.bin] $idx_out_addr [expr {($joints + 3) / 4}]
    mrd -bin -file [file join $directory actual_cost_$phase.bin] $cost_out_addr $joints
    puts "BOARD_PHASE phase=$phase slots=$joints AP_DONE=1"
}

proc main {bit serial directory} {
    global base_addr size_addr par_addr w_addr prev_init_addr
    uplevel #0 [list source [file join $directory register_map.tcl]]
    connect
    set failed [catch {
        select_arty $serial APU
        if {([read_word 0xf8000170] & 0x03f03f30) != 0x00200500} {
            error "Expected Arty PL clock at 100 MHz"
        }
        select_arty $serial xc7z020
        fpga -file $bit
        if {[fpga -state] ne "FPGA is configured"} {
            error "D capacity bitstream did not configure"
        }
        select_arty $serial APU
        memmap -addr $base_addr -size $size_addr -flags 3
        write_words $par_addr [file join $directory params.bin]
        write_words $w_addr [file join $directory weights.bin]
        write_words $prev_init_addr [file join $directory seeds.bin]
        call_controller 0 1 $directory
        call_controller 1 0 $directory
        write_words $w_addr [file join $directory weights_zero.bin]
        call_controller tie 0 $directory
        puts "SOC_D_CAPACITY_CAPTURE_COMPLETE"
    } detail options]
    catch {disconnect}
    if {$failed} {
        return -options $options $detail
    }
}

if {$argc != 3} {
    puts stderr "Usage: xsdb verify_d_capacity.tcl BITSTREAM BOARD_SERIAL PREPARED_VECTORS"
    exit 2
}
if {[catch {main {*}$argv} message]} {
    puts stderr "SOC_D_CAPACITY_ERROR $message"
    puts stderr $::errorInfo
    exit 1
}
exit 0
