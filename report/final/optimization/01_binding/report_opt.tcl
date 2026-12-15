if {$argc != 2} {error "Expected post-opt checkpoint and output report path"}
open_checkpoint [lindex $argv 0]
report_utilization -file [lindex $argv 1]
close_design
exit
