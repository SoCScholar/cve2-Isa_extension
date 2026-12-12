# cve2-isqrt: custom instruction-set extensions for quantised neural-network inference on the CVE2 RISC-V core

Eight custom instructions in four groups for [CVE2](https://github.com/openhwfoundation/cve2) (OpenHW, RV32IMC, two-stage pipeline), implemented without a coprocessor interface (no CV-X-IF), without changing the register file (two read ports, one write port) and without changing the core configuration. Every unused custom encoding still raises an illegal-instruction exception.

| Group | Instructions | Encoding | Purpose |
|---|---|---|---|
| [isqrt](extensions/isqrt) | `isqrt rd, rs1` | custom-0, funct3 = 0 | exact integer square root, iterative (9 cycles with 2 bits/cycle, 17 with 1 bit/cycle) |
| [rsqrt](extensions/rsqrt) | `rsqrt rd, rs1` | custom-0, funct3 = 1 | table-based reciprocal square root, max. error 0.425 %, one cycle |
| [dot4](extensions/dot4) | `dot4`, `dot4u rd, rs1, rs2` | custom-1, funct3 = 0, 1 | four int8 multiply-accumulates in one instruction |
| [satclamp](extensions/satclamp) | `relu`, `sat8`, `usat8`, `sadd` | custom-1, funct3 = 2..5 | saturation and clamping for requantisation |

All instructions are R-type with funct7 = 0 (unary ones require rs2 = 0). Opcodes: custom-0 = `0x0b`, custom-1 = `0x2b`.

## Repository map

| Folder | Content |
|---|---|
| `extensions/<name>/` | One complete, self-contained project per group (core with the patch, unit, tests, firmware, FPGA top, scripts, `README.md` with the design decisions, `report.pdf`). Start with the README of the group you are interested in. |
| `integration/all_eight_single_cycle/` | All eight instructions in one core (`dot4`, `satclamp`, `rsqrt` single-cycle; `isqrt` multi-cycle). `make test` runs every test, the synthetic MLP and the digits network. |
| `integration/all_eight_two_cycle_dot4/` | Same, with `dot4` as a two-cycle unit. |
| `integration/all_eight_two_cycle_dot4_rsqrt/` | Same, with `dot4` and `rsqrt` as two-cycle units (best estimated clock). |
| `experiments/exhaustive_tests/` | C++ Verilator harnesses: all 2^32 inputs for `rsqrt`, for `relu`/`sat8`/`usat8`, and for `isqrt` (2 bit/cycle), with their output logs. |
| `experiments/digits_network/` | Training and quantisation of the int8 digits classifier (scikit-learn data), generated header and the three-way benchmark (`digits_bench.c`, already copied into the integration trees). |
| `experiments/timing_proxy/` | Script for the relative clock-frequency proxy (Yosys + nextpnr for Lattice ECP5). |
| `paper/` | The paper (LaTeX source and PDF). |

## Quick start

Requirements: Verilator 5.x, a RISC-V GCC (`riscv64-unknown-elf-gcc`, RV32IMC multilib), `make`; Python 3 with scikit-learn only for `experiments/digits_network/gen.py`; `pip install yowasp-yosys` for the area estimates.

```sh
cd integration/all_eight_single_cycle
make test                        # all unit-level, instruction-level and network tests
make run TEST=digits_bench       # trained digits network: plain C vs optimised C vs custom instructions
```

Each project under `extensions/` has its own `make test` and `make full` (the full register/encoding sweeps). `scripts/make_baseline.sh` in every project reconstructs the unmodified core for before/after comparisons, and `scripts/*_rtl.patch` is the complete RTL change as a diff against CVE2.

## Results (simulation; details and caveats in the paper)

| Item | Result |
|---|---|
| `dot4`, 256 int8 MACs | 14.04 to 2.79 cycles per MAC (5.0x) |
| `sadd` (saturating add) | 23.0 to 7.0 cycles (3.3x) |
| `rsqrt`, 256 values | 42.13 to 8.04 cycles per value (5.24x) |
| `isqrt` loop | 149 to 24 cycles (1 bit/cycle) or 16 cycles (2 bit/cycle) |
| Synthetic int8 MLP, 25 344 MACs | 267 791 (optimised C) to 76 777 cycles (3.49x) |
| Digits MLP (95.87 % accuracy, equal to the float model) | 70 372 (optimised C) to 21 508 cycles per image (3.27x) |
| Area, all eight instructions (Yosys, 7-series) | +574 LUT (+15 %) over 3817 LUT |
| Clock, ECP5 place-and-route proxy | 39.4 MHz baseline; 32.4 MHz (all single-cycle); 36.7 MHz (`dot4` and `rsqrt` two-cycle) |

## Limitations

* Clock frequency is a proxy from another FPGA family (ECP5), not Vivado timing for the Zynq-7010; power and energy are not measured.
* The larger network is trained on the small scikit-learn digits data set, not on an MLPerf Tiny model.
* Area figures come from Yosys and vary with synthesis context; the all-in-one build is the reference.
* All results are from simulation (Verilator).

## License

The CVE2 sources are Apache-2.0 (see `LICENSE` and `NOTICE`); the extensions and tests in this repository are released under the same license.
