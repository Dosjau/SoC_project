# Run with Vivado 2022.1 XSDB from a short ASCII working directory.
# xsdb.bat capture.tcl ARTY_BITSTREAM BOARD_SERIAL ?ACTIVE_JOINTS? ?PROFILE?

proc select_target {serial name} {
    set filter [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    targets -set -filter $filter
    return [lindex [targets -target-properties -filter $filter] 0]
}

proc read_word {address} {
    return [lindex [mrd -value $address] 0]
}

proc cpu_register {args} {
    set entries [rrd -nvlist {*}$args]
    if {[llength $entries] != 2} {
        error "Expected one CPU register for $args"
    }
    return [expr {0x0 + "0x[lindex $entries 1]"}]
}

proc expect_word {label actual expected} {
    if {$actual != $expected} {
        error [format "%s: actual 0x%08x, expected 0x%08x" $label $actual $expected]
    }
    puts [format "BENCH_CHECK %s 0x%08x" $label $actual]
}

proc restore_cpu {saved} {
    # Mode does not change and interrupts are masked until both context and PC match.
    set cpsr 0x[dict get $saved cpsr]
    rwr cpsr [expr {$cpsr | 0xc0}]
    foreach name {r0 r1 r2 r3 r4 r5 r6 r7 r8 r9 r10 r11 r12 sp lr pc} {
        rwr $name 0x[dict get $saved $name]
    }
    rwr cpsr $cpsr
}

proc capture {bit serial {joints 4} {profile standard}} {
    if {($profile eq "standard" && $joints ni {1 2 3 4 8}) ||
        ($profile eq "mixed" && $joints != 8) ||
        ($profile eq "scale" && $joints != 32) ||
        $profile ni {standard mixed scale}} {
        error "Use standard for 1–4 or 8 joints, mixed for 8 joints, or scale for 1–32"
    }
    set scratch 0xffff1000
    set scratch_bytes 0xb000
    set results 0xffff6000
    set result_bytes [expr {$joints == 8 ? 76 + 48 * 128 * 3 : 76 + 28 * 128 * 5}]
    if {$profile eq "mixed"} {
        set result_bytes [expr {80 + 56 * 64 * 5}]
    }
    if {$profile eq "scale"} {
        set result_bytes [expr {64 + 32 * 48 * 12}]
    }
    set core0 "ARM Cortex-A9 MPCore #0"
    set core1 "ARM Cortex-A9 MPCore #1"
    set resume_cores {}
    set saved {}
    set touched 0
    set core0_live 0

    connect
    set failed [catch {
        foreach core [list $core1 $core0] {
            set info [select_target $serial $core]
            if {![dict get $info suspended]} {
                stop
                lappend resume_cores $core
            }
            set pc [cpu_register pc]
            if {$pc >= $scratch && $pc < $scratch + $scratch_bytes} {
                error "$core is already using the benchmark OCM window"
            }
        }
        set saved [rrd -nvlist]
        set cpsr 0x[dict get $saved cpsr]
        if {($cpsr & 0x3f) != 0x1f} {
            error "Expected ARM system mode on the connected board"
        }
        expect_word "SCTLR M/C/I enabled, TRE disabled" \
            [expr {[cpu_register cp15 c1 sctlr] & 0x10001005}] 0x00001005
        expect_word "TTBCR" [cpu_register cp15 c2 ttbcr] 0
        set ttbr0 [expr {[cpu_register cp15 c2 ttbr0] & ~0x3fff}]

        select_target $serial APU
        expect_word "OCM bank 3 mapped high" [expr {[read_word 0xf8000910] & 0xf}] 8
        expect_word "MPC strongly ordered identity mapping" \
            [read_word [expr {$ttbr0 + 4 * 0x400}]] 0x40000c02
        expect_word "SLCR device identity mapping" \
            [read_word [expr {$ttbr0 + 4 * 0xf80}]] 0xf8000c06
        expect_word "global timer device identity mapping" \
            [read_word [expr {$ttbr0 + 4 * 0xf8f}]] 0xf8f00c06
        expect_word "OCM executable identity mapping" \
            [read_word [expr {$ttbr0 + 4 * 0xfff}]] 0xfff04c0e
        expect_word "global timer enabled, prescaler zero" [read_word 0xf8f00208] 1
        mrd -bin -file original_ocm.bin $scratch [expr {$scratch_bytes / 4}]
        if {[file size original_ocm.bin] != $scratch_bytes} {
            error "Could not back up the complete OCM window"
        }

        select_target $serial xc7z020
        fpga -file $bit
        expect_word "FPGA configured" [expr {[fpga -state] eq "FPGA is configured"}] 1

        select_target $serial $core0
        set touched 1
        dow benchmark.elf
        expect_word "benchmark ELF entry" [cpu_register pc] $scratch
        rwr r0 $joints
        expect_word "active joint count argument" [cpu_register r0] $joints
        con
        set core0_live 1
        # Leave the debugger disconnected from MMIO and CPU state during measurement.
        after [expr {$profile eq "scale" ? 8000 : 500}]
        stop
        set core0_live 0
        puts [format "BENCH_STOP_PC 0x%08x" [cpu_register pc]]
        select_target $serial APU
        mrd -bin -file results.bin $results [expr {$result_bytes / 4}]
        expect_word "completed benchmark magic" [read_word $results] 0x4d504342
        set count_offset [expr {$profile eq "scale" ? 8 : 72}]
        expect_word "active joint count result" [read_word [expr {$results + $count_offset}]] $joints
        set status [read_word [expr {$results + 4}]]
        puts [format "BENCH_STATUS %u" $status]
        if {$profile eq "scale" && $status != 0} {
            error "Scaling benchmark failed validation. Decode results.bin for the failing count and slot."
        }
        if {$profile eq "mixed"} {
            expect_word "mixed history steps including warm-up" [read_word [expr {$results + 76}]] [expr {64 * 6}]
        }
    } detail options]

    # Restore borrowed CPU registers and every byte of the OCM working window.
    set cleanup_failed [catch {
        if {$touched} {
            if {$core0_live} {
                select_target $serial $core0
                stop
            }
            select_target $serial APU
            mwr -bin -file original_ocm.bin $scratch [expr {$scratch_bytes / 4}]
            mrd -bin -file restored_ocm.bin $scratch [expr {$scratch_bytes / 4}]
            set a [open original_ocm.bin rb]
            set b [open restored_ocm.bin rb]
            set identical [expr {[read $a] eq [read $b]}]
            close $a
            close $b
            expect_word "OCM restored byte for byte" $identical 1
            select_target $serial $core0
            restore_cpu $saved
        }
        foreach core [lreverse $resume_cores] {
            select_target $serial $core
            con
        }
    } cleanup_detail]
    disconnect
    if {$failed} {
        puts stderr [dict get $options -errorinfo]
        error $detail
    }
    if {$cleanup_failed} {
        error "Could not restore the board's previous CPU context: $cleanup_detail"
    }
    puts "BENCH_CAPTURE_COMPLETE"
}

if {$argc ni {2 3 4}} {
    puts stderr "Usage: xsdb capture.tcl ARTY_BITSTREAM BOARD_SERIAL ?ACTIVE_JOINTS? ?PROFILE?"
    exit 2
}
if {[catch {capture {*}$argv} message]} {
    puts stderr "BENCH_ERROR $message"
    exit 1
}
exit 0
