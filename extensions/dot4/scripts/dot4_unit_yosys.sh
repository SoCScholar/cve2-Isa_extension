#!/bin/sh
# Synthesise the dot4 unit alone for Xilinx 7-series (Yosys + slang): area estimate.
set -e
mkdir -p build/syn
cat > build/syn/unit.ys <<YS
read_slang -j 1 --top cve2_dot4 cve2/rtl/cve2_dot4.sv
synth_xilinx -top cve2_dot4 -family xc7 -flatten -abc9
tee -o build/syn/unit.stat.txt stat
YS
yowasp-yosys -q -l build/syn/unit.log build/syn/unit.ys >/dev/null
grep -E "^ +[0-9]+ +(LUT|FD|CARRY|DSP|MUXF)" build/syn/unit.stat.txt
