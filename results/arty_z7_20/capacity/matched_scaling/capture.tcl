# Run from a fresh staged directory with the pre-initialized Arty PS.
set serial [lindex $argv 0]
set halt_pc [lindex $argv 1]
set cpu0 {ARM Cortex-A9 MPCore #0}
set cpu1 {ARM Cortex-A9 MPCore #1}
proc pick {name} {
    global serial
    set f [format {name == "%s" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $name $serial]
    targets -set -filter $f
    return [lindex [targets -target-properties -filter $f] 0]
}
proc regnum {args} { return [expr "0x[lindex [rrd -nvlist {*}$args] 1]"] }
proc word {addr} { return [lindex [mrd -value $addr] 0] }
proc check {label value wanted} {
    if {$value != $wanted} {error [format "%s: got 0x%x, need 0x%x" $label $value $wanted]}
}
proc binary_read {path} {set fd [open $path rb]; set data [read $fd]; close $fd; return $data}
proc binary_write {path data} {set fd [open $path wb]; puts -nonewline $fd $data; close $fd}
proc run_op {cmd delay} {
    global cpu0 halt_pc
    pick $cpu0
    rwr pc 0xffff1000
    rwr r0 $cmd
    con
    after $delay
    stop
    check "command $cmd halt PC" [regnum pc] $halt_pc
    pick APU
    check "command $cmd magic" [word 0xffff6000] 0x46504341
    set status [word 0xffff6004]
    if {$status!=0} {
        error "command $cmd status $status: N/pass/frame/slot [mrd -value 0xffff6010 4]"
    }
}
proc pull_chunk {k} {
    run_op [expr {256+$k}] 30
    mrd -bin -file transfer.tmp 0xffff7000 4096
    set data [binary_read transfer.tmp]
    check "chunk size" [string length $data] 16384
    return $data
}
proc push_chunk {k data} {
    check "chunk size" [string length $data] 16384
    binary_write transfer.tmp $data
    pick APU
    mwr -bin -file transfer.tmp 0xffff7000 4096
    run_op [expr {512+$k}] 30
}
proc capture {} {
    global cpu0 cpu1
    set resume {}; set original {}; set written 0; set touched 0
    set fixture [binary_read fixture.bin]
    check "fixture size" [string length $fixture] [expr {21*16384}]
    connect
    set rc [catch {
        foreach core [list $cpu1 $cpu0] {
            set info [pick $core]
            if {![dict get $info suspended]} {stop; lappend resume $core}
            foreach r {pc sp} {
                set v [regnum $r]
                if {($v>=0x10000000 && $v<0x10054000) || ($v>=0xffff1000 && $v<0xffffc000)} {
                    error "Target $core $r overlaps borrowed RAM"
                }
            }
        }
        set saved [rrd -nvlist]
        check "system mode" [expr {[regnum cpsr]&0x3f}] 0x1f
        check "MMU and caches" [expr {[regnum cp15 c1 sctlr]&0x10001005}] 0x1005
        check TTBCR [regnum cp15 c2 ttbcr] 0
        set ttbr [expr {[regnum cp15 c2 ttbr0]&~0x3fff}]
        pick APU
        check "OCM high bank" [expr {[word 0xf8000910]&15}] 8
        foreach {section desc} {0x400 0x40000c02 0xfff 0xfff04c0e 0xf80 0xf8000c06 0xf8f 0xf8f00c06} {
            check "mapping $section" [word [expr {$ttbr+4*$section}]] $desc
        }
        set desc [word [expr {$ttbr+4*0x100}]]
        check "DDR identity section" [expr {$desc & 0xfffc0003}] 0x10000002
        puts [format "DDR section descriptor 0x%08x" $desc]
        check "FCLK0" [expr {[word 0xf8000170]&0x03f03f30}] 0x00200500
        check "global timer" [word 0xf8f00208] 1
        mrd -bin -file saved_ocm.tmp 0xffff1000 11264
        check "OCM snapshot bytes" [file size saved_ocm.tmp] 45056
        pick xc7z020
        fpga -file fcs_arty_dcap5461.bit
        if {[fpga -state] ne "FPGA is configured"} {error "FPGA configuration failed"}
        pick APU
        memmap -addr 0x40000000 -size 0x80000 -flags 3
        foreach {file addr} {params.bin 0x40040000 weights.bin 0x40000020 seeds.bin 0x40002000} {
            mwr -bin -file $file $addr [expr {[file size $file]/4}]
        }
        pick $cpu0
        set touched 1
        dow benchmark.elf
        for {set k 0} {$k<21} {incr k} {
            lappend original [pull_chunk $k]
            set written [expr {$k+1}]
            push_chunk $k [string range $fixture [expr {$k*16384}] [expr {($k+1)*16384-1}]]
        }
        puts "Fixture loaded. Timing 16 sizes, one warm-up pair and ten measured pairs."
        run_op 0 10000
        mrd -bin -file results.bin 0xffff6000 648
        puts "PASS measured_calls=[word 0xffff600c] checked_joint_outputs=[word 0xffff6008]"
    } msg opts]
    set clean [catch {
        if {$touched} {
            pick $cpu0
            catch {stop}
            for {set k 0} {$k<$written} {incr k} {
                push_chunk $k [lindex $original $k]
                if {[pull_chunk $k] ne [lindex $original $k]} {error "DDR restore check failed in block $k"}
            }
            pick APU
            mwr -bin -file saved_ocm.tmp 0xffff1000 11264
            mrd -bin -file verify_ocm.tmp 0xffff1000 11264
            if {[binary_read saved_ocm.tmp] ne [binary_read verify_ocm.tmp]} {error "OCM restore check failed"}
            pick $cpu0
            foreach r {r0 r1 r2 r3 r4 r5 r6 r7 r8 r9 r10 r11 r12 sp lr pc cpsr} {rwr $r 0x[dict get $saved $r]}
            puts "DDR and OCM restored and verified"
        }
        foreach core [lreverse $resume] {pick $core; con}
    } detail]
    disconnect
    if {$clean} {error "Original outcome '$msg'; cleanup: $detail"}
    if {$rc} {return -options $opts $msg}
}
if {[catch capture problem]} {puts stderr $::errorInfo; exit 1}
puts "ARTY_CAPACITY_TIMING_COMPLETE"
exit 0
