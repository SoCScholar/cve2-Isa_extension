#!/bin/sh
# Relative clock-frequency proxy: synthesise the FPGA top level of a tree for a Lattice ECP5 (Yosys + slang)
# and place-and-route it with nextpnr three times (seeds 1..3). NOT the Zynq clock: use it only to compare designs.
#   pip install yowasp-yosys yowasp-nextpnr-ecp5
# usage (from the repository root, relative paths!): experiments/timing_proxy/run_proxy.sh <tree> <name>
set -e
T=$1; O=build_proxy/$2; HEX=experiments/timing_proxy/demo.hex
mkdir -p build_proxy
sed "s#fpga/demo_hw.hex#$HEX#" $T/fpga/fpga_top.sv > $O.top.sv
FILES=$(grep -v '^//' $T/files_fpga.f | grep -v '^+incdir' | grep -v '^$' | sed "s#^#$T/#" | sed "s#$T/fpga/fpga_top.sv#$O.top.sv#")
cat > $O.ys <<YS
read_slang -j 1 --top fpga_top -DSYNTHESIS -DYOSYS -I $T/cve2/rtl -I $T/cve2/vendor/lowrisc_ip/ip/prim/rtl -I $T/cve2/vendor/lowrisc_ip/dv/sv/dv_utils --allow-use-before-declare $(echo $FILES)
hierarchy -top fpga_top
synth_ecp5 -top fpga_top -json $O.json
YS
yowasp-yosys -q $O.ys >/dev/null
for s in 1 2 3; do
  yowasp-nextpnr-ecp5 --85k --package CABGA381 --json $O.json --freq 40 --seed $s --timing-allow-fail > $O.s$s.log 2>&1
  echo "seed $s: $(grep 'Max frequency' $O.s$s.log | tail -1 | grep -oE '[0-9.]+ MHz' | head -1)"
done
