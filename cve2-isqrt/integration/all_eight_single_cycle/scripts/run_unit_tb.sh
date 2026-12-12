#!/bin/sh
# Stand-alone unit tests (Verilator) of every unit that exists as a separate single-cycle or iterative module in
# this tree. Run from the integration folder: scripts/run_unit_tb.sh   (or: make unit)
set -e
mkdir -p build/unit
run() {   # name  top  rtl-file  [extra verilator args]
  echo "== unit test: $1"
  verilator --binary --timing -O1 -Wno-fatal -Wno-lint -Wno-style --top-module $2 $4 --Mdir build/unit/$1 unit_tb/$2.sv cve2/rtl/$3 >/dev/null
  build/unit/$1/V$2
}
run isqrt tb_isqrt_unit cve2_isqrt.sv "-GIPC=${IPC:-2}"
run satclamp tb_satclamp_unit cve2_satclamp.sv
run dot4 tb_dot4_unit cve2_dot4.sv
run rsqrt tb_rsqrt_unit cve2_rsqrt.sv
echo "UNIT TESTS DONE"
