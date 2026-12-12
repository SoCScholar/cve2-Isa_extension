#!/bin/sh
# Open-source resource estimate for the FPGA top level (used because Vivado was not available when
# this was written). Maps to Xilinx 7-series primitives with Yosys (synth_xilinx) using the slang
# SystemVerilog front end from YoWASP:   pip install yowasp-yosys
# usage: scripts/fpga_yosys.sh <tree> <hexfile> <out-prefix>
#   <tree> = "." (modified core) or build/baseline (original core, see make_baseline.sh)
set -e
TREE=${1:-.}; HEX=${2:-fpga/demo_hw.hex}; OUT=${3:-build/syn/mod}
mkdir -p "$(dirname $OUT)"
# the firmware image path is a string parameter default: substitute it into a private copy of the top
sed "s#fpga/demo_hw.hex#$HEX#" $TREE/fpga/fpga_top.sv > $OUT.top.sv
FILES=$(grep -v '^//' $TREE/files_fpga.f | grep -v '^+incdir' | grep -v '^$' | sed "s#^#$TREE/#" | sed "s#$TREE/fpga/fpga_top.sv#$OUT.top.sv#")
cat > $OUT.ys <<YS
read_slang -j 1 --top fpga_top -DSYNTHESIS -DYOSYS \
  -I $TREE/cve2/rtl -I $TREE/cve2/vendor/lowrisc_ip/ip/prim/rtl -I $TREE/cve2/vendor/lowrisc_ip/dv/sv/dv_utils \
  --allow-use-before-declare $(echo $FILES)
hierarchy -top fpga_top
synth_xilinx -top fpga_top -family xc7 -flatten -abc9
tee -o $OUT.stat.txt stat
ltp -noff
YS
yowasp-yosys -q -l $OUT.log $OUT.ys > /dev/null
grep -E "^ +[0-9]+ +(LUT|FD|CARRY|DSP|RAMB|MUXF|IBUF|OBUF|BUFG|SRL|RAM)|Number of cells|=== " $OUT.stat.txt | head -40
