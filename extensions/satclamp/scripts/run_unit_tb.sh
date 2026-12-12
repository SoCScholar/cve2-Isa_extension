#!/bin/sh
# Stand-alone test of the satclamp unit (Verilator). Run from the repository root.
set -e
mkdir -p build/unit
verilator --binary --timing -O1 -Wno-fatal -Wno-lint -Wno-style --top-module tb_satclamp_unit \
  --Mdir build/unit unit_tb/tb_satclamp_unit.sv cve2/rtl/cve2_satclamp.sv >/dev/null
build/unit/Vtb_satclamp_unit
