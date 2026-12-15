# Run on an initialized Arty Z7-20. Each AXI-Lite call writes up to 8 actual slots.
set base 0x40000000
set ctrl [expr {$base + 0x000}]
set seed_regs [expr {$base + 0x010}]
set index_regs [expr {$base + 0x018}]
set weight_regs [expr {$base + 0x020}]
set cost_regs [expr {$base + 0x040}]
set count_reg [expr {$base + 0x060}]
set reset_reg [expr {$base + 0x068}]
set input_regs [expr {$base + 0x100}]
set param_regs [expr {$base + 0x200}]

proc select_target {serial name} {
    set filter [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    targets -set -filter $filter
}

proc words {address count} {
    set result {}
    foreach value [mrd -value [format 0x%08x $address] $count] {
        lappend result [expr {$value + 0}]
    }
    return $result
}

proc pack_seeds {seeds} {
    set padded [lrange [concat $seeds {0 0 0 0 0 0 0 0}] 0 7]
    set packed {}
    foreach {a b c d} $padded {
        lappend packed [expr {$a | ($b << 8) | ($c << 16) | ($d << 24)}]
    }
    return $packed
}

proc call_d8 {count inputs seeds} {
    global ctrl seed_regs index_regs cost_regs count_reg reset_reg input_regs
    if {[llength $inputs] != 6 * [llength $seeds] || [llength $seeds] > 8} {
        error "Only implemented slots can be written"
    }
    if {([lindex [words $ctrl 1] 0] & 4) == 0} {
        error "D8 is not idle"
    }
    mwr $input_regs $inputs
    mwr $seed_regs [pack_seeds $seeds]
    mwr $count_reg $count
    mwr $reset_reg 1
    mwr $ctrl 1
    set deadline [expr {[clock milliseconds] + 2000}]
    while {([lindex [words $ctrl 1] 0] & 2) == 0} {
        if {[clock milliseconds] > $deadline} {
            error "D8 DONE timeout at n_joints=$count"
        }
        after 1
    }
    return [concat [words $index_regs 2] [words $cost_regs 8]]
}

proc check_active {name got indices costs} {
    set actual_indices {}
    set count [llength $indices]
    for {set lane 0} {$lane < $count} {incr lane} {
        lappend actual_indices [expr {([lindex $got [expr {$lane / 4}]] >> (8 * ($lane % 4))) & 255}]
    }
    set actual_costs [lrange $got 2 [expr {$count + 1}]]
    if {$actual_indices ne $indices || $actual_costs ne $costs} {
        error "$name failed: indices {$actual_indices} expected {$indices}, costs {$actual_costs} expected {$costs}"
    }
    return $actual_indices
}

proc frame_slice {frame first count} {
    lassign $frame all_inputs all_indices all_costs
    set last [expr {$first + $count - 1}]
    set input_first [expr {6 * $first}]
    set input_last [expr {6 * ($last + 1) - 1}]
    return [list [lrange $all_inputs $input_first $input_last] \
                 [lrange $all_indices $first $last] [lrange $all_costs $first $last]]
}

proc show_outputs {values} {
    set result {}
    foreach value $values {
        lappend result [format 0x%08x $value]
    }
    return [join $result ,]
}

proc test_capacity {filename} {
    global base param_regs weight_regs
    set f [open $filename r]
    set data [split [string trim [read $f]] "\n"]
    close $f
    lassign $data parameters weights original_seeds
    if {[llength $parameters] != 8 || [llength $weights] != 5 || [llength $original_seeds] != 33} {
        error "Wrong fixture header"
    }
    set frames {}
    foreach row [lrange $data 3 end] {
        set values {}
        foreach value $row {
            lappend values [expr {$value + 0}]
        }
        if {[llength $values] != 264} {
            error "Wrong frame width"
        }
        lappend frames [list [lrange $values 0 197] [lrange $values 198 230] [lrange $values 231 263]]
    }
    if {[llength $frames] != 4} {
        error "Wrong number of frames"
    }
    memmap -addr $base -size 0x10000 -flags 3
    mwr $param_regs [concat {*}[lrepeat 8 $parameters]]
    mwr $weight_regs $weights

    set seeds [lrange $original_seeds 0 7]
    lassign [frame_slice [lindex $frames 0] 0 8] inputs indices costs
    set before [call_d8 8 $inputs $seeds]
    check_active "initial n=8" $before $indices $costs
    puts "SINGLE,n=8,DONE=1,golden=8/8,[show_outputs $before]"

    set new_seeds $indices
    lassign [frame_slice [lindex $frames 1] 0 8] next_inputs next_indices next_costs
    foreach invalid {9 16 32} {
        set observed [call_d8 $invalid $next_inputs $new_seeds]
        if {$observed ne $before} {
            error "Out-of-range n=$invalid unexpectedly changed the output registers"
        }
        puts "SINGLE,n=$invalid,DONE=1,outputs_unchanged=10/10,[show_outputs $observed]"
    }
    set after [call_d8 8 $next_inputs $new_seeds]
    check_active "recovery n=8" $after $next_indices $next_costs
    if {$after eq $before} {
        error "Control case failed to distinguish fresh and stale outputs"
    }
    puts "RECOVERY,n=8,DONE=1,golden=8/8,new_output=1,[show_outputs $after]"

    set history $original_seeds
    set k 0
    foreach frame $frames {
        set next_history {}
        for {set first 0} {$first < 33} {incr first 8} {
            set count [expr {min(8, 33 - $first)}]
            lassign [frame_slice $frame $first $count] batch_inputs indices costs
            set seeds [lrange $history $first [expr {$first + $count - 1}]]
            set got [call_d8 $count $batch_inputs $seeds]
            lappend next_history {*}[check_active "batch k=$k first=$first" $got $indices $costs]
        }
        set history $next_history
        puts "BATCH,n=33,frame=$k,calls=5,golden=33/33"
        incr k
    }
    puts "ARTY_CAPACITY_COMPLETE"
}

proc main {bit serial fixture} {
    connect
    set failure [catch {
        select_target $serial APU
        if {([lindex [words 0xf8000170 1] 0] & 0x03f03f30) != 0x00200500} {
            error "Expected Arty PL clock at 100 MHz"
        }
        select_target $serial xc7z020
        fpga -file $bit
        if {[fpga -state] ne "FPGA is configured"} {
            error "Could not load D8"
        }
        select_target $serial APU
        test_capacity $fixture
    } detail options]
    catch {disconnect}
    if {$failure} {
        return -options $options $detail
    }
}

if {$argc != 3} {
    puts stderr "Usage: xsdb verify_capacity.tcl D8_BITSTREAM BOARD_SERIAL CAPACITY_VECTORS"
    exit 2
}
if {[catch {main {*}$argv} message]} {
    puts stderr "ARTY_CAPACITY_ERROR $message"
    puts stderr $::errorInfo
    exit 1
}
exit 0




