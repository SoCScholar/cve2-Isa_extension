#!/bin/sh
# Synthesise the isqrt unit alone for Xilinx 7-series (Yosys + slang): area and longest LUT path.
set -e
mkdir -p build/syn
cat > build/syn/unit.ys <<YS
read_slang -j 1 --top cve2_isqrt cve2/rtl/cve2_isqrt.sv
synth_xilinx -top cve2_isqrt -family xc7 -flatten
tee -o build/syn/unit.stat.txt stat
ltp -noff
YS
yowasp-yosys -q -l build/syn/unit.log build/syn/unit.ys >/dev/null
grep -E "^ +[0-9]+ +(LUT|FD|CARRY|MUXF)" build/syn/unit.stat.txt
grep -A12 "Longest topological path" build/syn/unit.log | head -30
