# Run Vitis HLS 2022.1 using the configured design sources and testbench.
if {![info exists env(SOC_HLS_CONFIG)] || ![file isfile $env(SOC_HLS_CONFIG)]} {
    error "Set SOC_HLS_CONFIG to the path of a run configuration (see README.md)."
}

set stage cosim
set directives {}
set source_flags {}
set tb_flags {}
set tb_data {}
set tb_args {}
source $env(SOC_HLS_CONFIG)

foreach name {top sources testbench project} {
    if {![info exists $name] || [set $name] eq ""} {
        error "Missing run configuration variable: $name"
    }
}
if {$stage ni {csim synth cosim export impl}} {
    error "Unknown stage '$stage': use csim, synth, cosim, export or impl."
}
set inputs [concat $sources $testbench $tb_data]
if {$directives ne ""} {
    lappend inputs $directives
}
foreach path $inputs {
    if {![file isfile $path]} {
        error "Input file does not exist: $path"
    }
}
foreach variable {sources testbench tb_data} {
    set absolute_paths {}
    foreach path [set $variable] {
        lappend absolute_paths [file normalize $path]
    }
    set $variable $absolute_paths
}
if {$directives ne ""} {
    set directives [file normalize $directives]
}
if {[file exists $project]} {
    error "Output project already exists: $project. Choose a fresh path for this run."
}
file mkdir [file dirname $project]

# Vitis HLS 2022.1 requires a bare name for a new project.
cd [file dirname $project]
open_project [file tail $project]
set_top $top
foreach path $sources {
    add_files -cflags $source_flags [list $path]
}
foreach path $testbench {
    add_files -tb -cflags $tb_flags [list $path]
}
foreach path $tb_data {
    add_files -tb [list $path]
}
open_solution solution1 -flow_target vivado
set_part xc7z020clg400-1
create_clock -period 10 -name default
if {$directives ne ""} {
    source $directives
}

if {$tb_args ne ""} {
    csim_design -argv $tb_args
} else {
    csim_design
}
if {$stage ne "csim"} {
    csynth_design
}
if {$stage in {cosim export impl}} {
    if {$tb_args ne ""} {
        cosim_design -tool xsim -argv $tb_args
    } else {
        cosim_design -tool xsim
    }
}
if {$stage eq "export"} {
    export_design -format ip_catalog
}
if {$stage eq "impl"} {
    export_design -format ip_catalog -flow impl
}
close_project
puts "SOC_HLS_COMPLETE $stage"
exit
