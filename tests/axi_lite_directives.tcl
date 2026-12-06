source [file join [file dirname [info script]] multi4_directives.tcl]
if {[info exists env(SOC_HLS_JOINTS)] && $env(SOC_HLS_JOINTS) eq "8"} {
    config_export -library axi_lite_d8
} else {
    config_export -library axi_lite
}
