# Vivado batch flow: synthesis + implementation + reports for fpga_top on xc7z010clg400-1.
#
#   vivado -mode batch -source scripts/fpga_vivado.tcl -tclargs <tag> <tree> <hexfile> [period_ns]
#
#   after : vivado -mode batch -source scripts/fpga_vivado.tcl -tclargs after  .               fpga/demo_hw.hex
#   before: scripts/make_baseline.sh
#           vivado -mode batch -source scripts/fpga_vivado.tcl -tclargs before build/baseline  fpga/demo_sw.hex
#
# Run from the repository root. Reports go to build/vivado_<tag>/ :
#   utilization.rpt  timing_summary.rpt  power.rpt  (and fmax.txt = period - WNS)
set tag    [lindex $argv 0]
set tree   [lindex $argv 1]
set hex    [lindex $argv 2]
set period [expr {[llength $argv] > 3 ? [lindex $argv 3] : 8.000}]
set out    build/vivado_$tag
file mkdir $out

set_part xc7z010clg400-1

# read the RTL from files_fpga.f (skip comments and +incdir lines)
set incs {}
set files {}
set fh [open $tree/files_fpga.f]
foreach line [split [read $fh] "\n"] {
  set line [string trim $line]
  if {$line eq "" || [string match "//*" $line]} continue
  if {[string match "+incdir+*" $line]} { lappend incs $tree/[string range $line 8 end]; continue }
  lappend files $tree/$line
}
close $fh
read_verilog -sv $files
read_xdc fpga/zybo_z7_10.xdc
# apply the requested clock period
create_clock -name sys_clk -period $period [get_ports clk_i]

synth_design -top fpga_top -part xc7z010clg400-1 -include_dirs $incs \
  -verilog_define SYNTHESIS -generic INIT_FILE=\"$hex\" -flatten_hierarchy rebuilt
opt_design
place_design
phys_opt_design
route_design

report_utilization    -file $out/utilization.rpt
report_timing_summary -file $out/timing_summary.rpt -delay_type max -max_paths 5
report_power          -file $out/power.rpt
set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
set fp [open $out/fmax.txt w]
puts $fp "period_ns $period wns_ns $wns fmax_mhz [expr {1000.0 / ($period - $wns)}]"
close $fp
write_checkpoint -force $out/routed.dcp
