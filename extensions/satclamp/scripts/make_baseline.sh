#!/bin/sh
# Build build/baseline/: a copy of this tree whose cve2/rtl is the ORIGINAL core (without satclamp).
# Used for the "before" FPGA run. Needs patch(1). Run from the repository root.
set -e
rm -rf build/baseline; mkdir -p build/baseline
cp -r cve2 fpga files_fpga.f files.f files_sim.f build/baseline/
(cd build/baseline && patch -R -p1 -s < ../../scripts/satclamp_rtl.patch)
rm -f build/baseline/cve2/rtl/cve2_satclamp.sv
sed -i '/cve2_satclamp.sv/d' build/baseline/files.f build/baseline/files_fpga.f
echo "baseline tree in build/baseline"
