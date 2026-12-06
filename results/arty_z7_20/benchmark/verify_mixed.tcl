# Run through XSDB 2022.1 against an Arty Z7-20 with the PS/FCLK0 initialized.

proc select_target {serial name} {
    set filter [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    targets -set -filter $filter
}

proc read_word {address} {
    return [lindex [mrd -value $address] 0]
}

proc run_step {base reset inputs} {
    if {([read_word $base] & 4) == 0} {
        error "FCS-MPC was not idle before START"
    }
    mwr [expr {$base + 0x80}] $inputs
    mwr [expr {$base + 0x58}] $reset
    mwr $base 1
    set deadline [expr {[clock milliseconds] + 2000}]
    while {([read_word $base] & 2) == 0} {
        if {[clock milliseconds] > $deadline} {
            error "Timed out waiting for FCS-MPC DONE"
        }
        after 2
    }
    set indices [read_word [expr {$base + 0x18}]]
    set costs [mrd -value [expr {$base + 0x40}] 4]
    return [list $indices {*}$costs]
}

proc hex_words {words} {
    set formatted {}
    foreach word $words {
        lappend formatted [format 0x%08x $word]
    }
    return $formatted
}

proc check_step {label actual expected} {
    set actual [hex_words $actual]
    set expected [hex_words $expected]
    if {$actual ne $expected} {
        error "$label returned {$actual}, expected {$expected}"
    }
    return $actual
}

proc replay {file} {
    set base 0x40000000
    gets $file parameters
    gets $file weights
    gets $file seeds
    if {[llength $parameters] != 8 || [llength $weights] != 5 || [llength $seeds] != 1} {
        error "Invalid mixed replay header"
    }
    memmap -addr $base -size 0x10000 -flags 3
    mwr [expr {$base + 0x50}] 4
    mwr [expr {$base + 0x10}] $seeds
    mwr [expr {$base + 0x100}] [concat {*}[lrepeat 4 $parameters]]

    set zero_weights [lrepeat 5 0]
    # At zero current and nominal voltage, every candidate stays below the
    # current limit over the three-step horizon. Zero weights give an exact tie.
    set tie_inputs [concat {*}[lrepeat 4 {0 0 0 0 0x3f800000 0}]]
    mwr [expr {$base + 0x20}] $zero_weights
    set initial [check_step "reset" [run_step $base 1 $tie_inputs] [list $seeds 0 0 0 0]]
    puts [join [list RESET {*}$initial] ,]

    set frame 0
    while {[gets $file row] >= 0} {
        if {[llength $row] != 33} {
            error "Invalid mixed replay frame $frame"
        }
        set steps [lrange $row 0 3]
        set expected [lrange $row 4 8]
        mwr [expr {$base + 0x20}] $weights
        set actual [check_step "Maxon frame $frame" [run_step $base 0 [lrange $row 9 end]] $expected]

        mwr [expr {$base + 0x20}] $zero_weights
        set retained [check_step "history frame $frame" [run_step $base 0 $tie_inputs] \
            [list [lindex $expected 0] 0 0 0 0]]
        puts [join [list FRAME $frame {*}$steps {*}$actual {*}$retained] ,]
        incr frame
    }
    if {$frame != 128} {
        error "Expected 128 mixed replay frames, got $frame"
    }
    puts "ARTY_MIXED_COMPLETE $frame"
}

proc main {bit serial vectors} {
    if {![file isfile $bit] || ![file isfile $vectors]} {
        error "Provide the Arty bitstream and generated mixed replay vectors"
    }
    set file [open $vectors r]
    set failed [catch {
        connect
        select_target $serial APU
        if {([read_word 0xf8000170] & 0x03f03f30) != 0x00200500} {
            error "Expected the Arty PL clock configured for 100 MHz"
        }
        select_target $serial xc7z020
        fpga -file $bit
        if {[fpga -state] ne "FPGA is configured"} {
            error "FPGA configuration did not finish"
        }
        select_target $serial APU
        replay $file
    } detail options]
    catch {disconnect}
    close $file
    if {$failed} {
        return -options $options $detail
    }
}

if {$argc != 3} {
    puts stderr "Usage: xsdb verify_mixed.tcl ARTY_BITSTREAM BOARD_SERIAL MIXED_VECTORS"
    exit 2
}
if {[catch {main {*}$argv} message]} {
    puts stderr "ARTY_MIXED_ERROR $message"
    exit 1
}
exit 0
