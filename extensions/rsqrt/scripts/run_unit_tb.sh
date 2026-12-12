#!/bin/sh
# Stand-alone test of the rsqrt unit (Verilator). Run from the repository root.
set -e
mkdir -p build/unit
verilator --binary --timing -O1 -Wno-fatal -Wno-lint -Wno-style --top-module tb_rsqrt_unit \
  --Mdir build/unit unit_tb/tb_rsqrt_unit.sv cve2/rtl/cve2_rsqrt.sv >/dev/null
build/unit/Vtb_rsqrt_unit
