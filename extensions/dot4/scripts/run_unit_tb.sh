#!/bin/sh
# Stand-alone test of the dot4 unit (Verilator). Run from the repository root.
set -e
mkdir -p build/unit
verilator --binary --timing -O1 -Wno-fatal -Wno-lint -Wno-style --top-module tb_dot4_unit \
  --Mdir build/unit unit_tb/tb_dot4_unit.sv cve2/rtl/cve2_dot4.sv >/dev/null
build/unit/Vtb_dot4_unit
