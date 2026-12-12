#!/bin/sh
# Stand-alone exhaustive test of the isqrt unit (Verilator). Run from the repository root.
set -e
mkdir -p build/unit
verilator --binary --timing -O1 -Wno-fatal -Wno-lint -Wno-style --top-module tb_isqrt_unit \
  -GIPC=${IPC:-2} --Mdir build/unit unit_tb/tb_isqrt_unit.sv cve2/rtl/cve2_isqrt.sv >/dev/null
build/unit/Vtb_isqrt_unit
