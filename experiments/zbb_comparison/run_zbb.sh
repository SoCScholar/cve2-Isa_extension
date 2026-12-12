#!/bin/sh
# Fairer software baseline: the standard Zbb extension (min/max/clz/...) instead of custom instructions.
# CVE2 contains the bit-manipulation unit but the top level fixes RV32B = RV32BNone (cve2_top.sv). This script
#   1. copies a tree to build_zbb/<name> (the original tree is not touched),
#   2. sets RV32B = RV32BBalanced (Zbb) in the copy and compiles the firmware with -march=rv32imc_zbb,
#      so the compiler may use min/max for the clamps,
#   3. runs the two network benchmarks (plain C, optimised C, custom instructions) on that core,
#   4. estimates the area of the Zbb core with Yosys (needs the unmodified-core tree, see below).
# usage (repository root):  experiments/zbb_comparison/run_zbb.sh <tree-with-all-eight> [<baseline-tree>]
#   e.g. experiments/zbb_comparison/run_zbb.sh integration/all_eight_single_cycle extensions/isqrt/build/baseline
# The baseline tree is created by  (cd extensions/isqrt && sh scripts/make_baseline.sh)
set -e
T=$1; BASE=$2; W=build_zbb/$(basename $T)
rm -rf $W; mkdir -p build_zbb; cp -r $T $W; rm -rf $W/build
sed -i 's/RV32B            = RV32BNone;/RV32B            = RV32BBalanced;/' $W/cve2/rtl/cve2_top.sv
grep -q "RV32BBalanced;" $W/cve2/rtl/cve2_top.sv
sed -i 's/-march=rv32imc_zicsr_zifencei/-march=rv32imc_zbb_zicsr_zifencei/' $W/Makefile
for t in mlp_bench digits_bench; do (cd $W && make run TEST=$t 2>&1 | grep -E "PERF|PASSED|FAIL"); done
echo "min/max instructions in the compiled mlp_bench: $(grep -cE '\s(max|min|maxu|minu)\s' $W/build/mlp_bench.dis)"
if [ -n "$BASE" ]; then   # area: unmodified core with only the Zbb configuration changed
  Z=build_zbb/baseline_zbb; rm -rf $Z; cp -r $BASE $Z
  sed -i 's/RV32B            = RV32BNone;/RV32B            = RV32BBalanced;/' $Z/cve2/rtl/cve2_top.sv
  cp experiments/timing_proxy/demo.hex $Z/fpga/demo_hw.hex
  sh extensions/isqrt/scripts/fpga_yosys.sh $Z $Z/fpga/demo_hw.hex build_zbb/zbb_area
fi
