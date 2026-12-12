# isqrt: a custom integer-square-root instruction for the CVE2 RISC-V core

One new instruction, `isqrt rd, rs1`, added to [CVE2](https://github.com/openhwfoundation/cve2)
(a small 2-stage RV32IMC core): `rd = floor(sqrt(rs1))`, `rs1` unsigned 32-bit, result 0..65535.
A 16-iteration software loop (about 149 cycles) becomes one instruction of **9 cycles**
(9.3x faster in a realistic loop, 16.5x for the operation itself). The unit has a parameter
`IterPerCycle`: **2** (default) = 9 cycles, **1** = 17 cycles with a shorter logic path and fewer LUTs.
The walkthrough below explains the 1-bit-per-cycle version (17 cycles); the 2-bit version simply
does two of the same steps per clock, see [Faster variant](#faster-variant-2-bits-per-cycle).

```
 31      25 24   20 19   15 14  12 11    7 6       0
| 0000000 | 00000 |  rs1  | 000  |  rd  | 0001011 |   custom-0
  funct7     rs2     rs1   funct3   rd     opcode
```
Any other custom-0 encoding still raises an illegal-instruction exception, and `rd` is not written.

**Contents:** [1 Problem](#1-the-problem) · [2 Idea](#2-the-idea) · [3 Where it sits](#3-where-it-sits-in-the-cpu) ·
[4 Pipeline wait](#4-how-the-pipeline-waits) · [5 How it computes](#5-how-it-computes) · [6 Evidence](#6-evidence) ·
[Layout](#repository-layout) · [Quick start](#quick-start) · [Limits](#status-and-limits) · [License](#license)

---

## 1. The problem

A processor without a square-root instruction has to run a loop: one result bit per pass, each pass
shifting, comparing, subtracting and branching. A 32-bit input needs 16 passes. On this core one call
of the software routine costs **about 149 cycles**.

![Software square root loop](docs/img/stage1_problem.svg)

## 2. The idea

Move the loop out of software into a small hardware unit and give programmers one instruction that
starts it. The C code is nearly unchanged (`isqrt_hw(x)` instead of `isqrt_ref(x)`), but the work now
takes **17 cycles**.

![Software call versus isqrt instruction](docs/img/stage2_idea.svg)

```c
#include "isqrt.h"
uint32_t r = isqrt_hw(1000000);   // 1000, emits: isqrt rd, rs1
```

## 3. Where it sits in the CPU

The new unit is **next to the ALU and the multiply/divide block**, behind the decoder. The decoder
recognises opcode `0x0b` and sends `rs1` to the unit instead of the ALU. All three execution units
feed one result mux, which writes back to the register file. The existing ALU and divider are untouched.

![Where the isqrt unit sits in the CVE2 core](docs/img/stage3_where.svg)

Same view as an editable diagram (GitHub renders it):

```mermaid
flowchart LR
  IF[Fetch] --> ID[Decode / ID-EX]
  RF[(Register file)] -- rs1 --> ID
  ID --> ALU[ALU]
  ID --> MD[Multiply / divide]
  ID -- "rs1 + enable" --> SQ["isqrt unit (new)"]
  ALU --> MUX{{Result mux}}
  MD --> MUX
  SQ --> MUX
  MUX -- "rd (cycle 16)" --> RF
  SQ -. "valid: release stall" .-> ID
```

| File | What changed |
|---|---|
| `cve2_decoder.sv` | opcode `0x0b` legal only if funct3 = funct7 = rs2 = 0; raises `isqrt_en`/`isqrt_sel`; everything else is illegal |
| `cve2_id_stage.sv` | `isqrt` enters the multi-cycle state and stalls ID until the unit is done |
| `cve2_ex_block.sv` | instantiates the unit; result mux and `ex_valid` get one more input |
| `cve2_core.sv`, `cve2_pkg.sv` | wiring and the new opcode constant |
| `cve2_isqrt.sv` | **new**: the square-root unit |

## 4. How the pipeline waits

The unit needs 16 clock cycles, so the core cannot start the next instruction. It holds the `isqrt`
in the decode stage, exactly as it does for a divide. In cycle 16 the unit raises `valid`, the register
file is written with the result, and the stall is released. The next instruction starts in cycle 17,
so back-to-back `isqrt` instructions take **17 cycles each**.

![Timeline of one isqrt instruction](docs/img/stage4_pipeline_wait.svg)

- Cycle 0: instruction enters ID/EX, iteration 1 is computed straight from `rs1`.
- Cycles 1-15: iterations 2-16.
- Cycle 16: `valid_o` = 1, `rd` written, instruction retires.
- Interrupts and debug requests wait for an `isqrt` in flight (worst case +16 cycles), like a divide.

## 5. How it computes

One result bit per clock cycle, using **one 19-bit subtractor and a few registers**
(operand shift register, 17-bit remainder, 16-bit root, 4-bit counter, 2-state FSM = 70 flip-flops).
For each of the 16 bit pairs of `rs1`, most significant first:

```
rem   = (rem << 2) | next_two_bits
trial = 4*root + 1
if rem >= trial:  rem -= trial;  root = 2*root + 1     # result bit = 1
else:                            root = 2*root         # result bit = 0
```

The unit in motion (`isqrt(1000000)`, one frame per clock cycle; regenerate for any operand with
`python3 scripts/make_anim.py <operand>`):

![isqrt unit, cycle by cycle](docs/anim/isqrt_steps.gif)

Worked example, `isqrt(1000000)` (answer 1000 = `1111101000`):

| Iter | Cycle | Next 2 bits | rem shifted in | trial = 4*root+1 | rem >= trial? | root (binary) | rem after |
|---:|---:|:---:|---:|---:|:---|:---|---:|
| 1 | 0 | `00` | 0 | 1 | no | 0 | 0 |
| 2 | 1 | `00` | 0 | 1 | no | 0 | 0 |
| 3 | 2 | `00` | 0 | 1 | no | 0 | 0 |
| 4 | 3 | `00` | 0 | 1 | no | 0 | 0 |
| 5 | 4 | `00` | 0 | 1 | no | 0 | 0 |
| 6 | 5 | `00` | 0 | 1 | no | 0 | 0 |
| 7 | 6 | `11` | 3 | 1 | yes: subtract | 1 | 2 |
| 8 | 7 | `11` | 11 | 5 | yes: subtract | 11 | 6 |
| 9 | 8 | `01` | 25 | 13 | yes: subtract | 111 | 12 |
| 10 | 9 | `00` | 48 | 29 | yes: subtract | 1111 | 19 |
| 11 | 10 | `00` | 76 | 61 | yes: subtract | 11111 | 15 |
| 12 | 11 | `10` | 62 | 125 | no | 111110 | 62 |
| 13 | 12 | `01` | 249 | 249 | yes: subtract | 1111101 | 0 |
| 14 | 13 | `00` | 0 | 501 | no | 11111010 | 0 |
| 15 | 14 | `00` | 0 | 1001 | no | 111110100 | 0 |
| 16 | 15 | `00` | 0 | 2001 | no | 1111101000 | 0 |

The unit is in `cve2/rtl/cve2_isqrt.sv`. Try other values with `make unit` or by running the C
reference model `isqrt_ref()` in `sw/lib/isqrt.h`.

## 6. Evidence

| Speed (simulation) | |
|---|---|
| Instruction latency, back to back | **17 cycles** |
| Software routine (call included) | 149 cycles |
| Loop with load, isqrt, accumulate | 24 vs 149 cycles per iteration: **6.2x** |
| Instruction vs software call | **8.8x** |

| Area (Yosys estimate, whole FPGA design) | before | after | change |
|---|---:|---:|---:|
| LUTs | 3817 | 4055 | +238 (+6.2 %) |
| Flip-flops | 1899 | 1969 | +70 (+3.7 %) |
| DSP / block RAM | 1 / 2 | 1 / 2 | 0 |

The unit alone is 109 LUTs and 70 flip-flops.

| Tests | Result |
|---|---|
| `make test` (sw_isqrt, hw_isqrt: directed, boundaries, random, all 32x32 registers, illegal encodings, hazards) | pass |
| `make full`: all 65,536 square-root boundaries, all 32,767 illegal custom-0 encodings | pass |
| `make unit`: 1,262,163 operations on the unit alone, including abandon-and-restart | pass, 0 errors |

## Faster variant: 2 bits per cycle

`cve2_isqrt #(.IterPerCycle(2))` chains **two** subtract-and-select stages in one clock cycle, so
8 clock cycles compute all 16 result bits and the result is registered in cycle 8:
**9 cycles per instruction instead of 17**. Everything else (decode, stall, retire) is unchanged.

| Measured | `IterPerCycle=1` | `IterPerCycle=2` (default) |
|---|---:|---:|
| Instruction latency, back to back | 17 cycles | **9 cycles** |
| Loop with load, isqrt, accumulate | 24 cycles/iter (6.2x) | **16 cycles/iter (9.3x)** |
| Instruction vs software call (149 cycles) | 8.8x | **16.5x** |
| Unit alone (Yosys, xc7) | 109 LUT, 70 FF, 6 CARRY4 | 144 LUT, 68 FF, 11 CARRY4 |
| Whole FPGA design (Yosys, xc7) | 4055 LUT, 1969 FF | 4148 LUT, 1967 FF |
| Unmodified core, for reference | 3817 LUT, 1899 FF | |

Cost: two 19-bit carry chains are now in series, so the unit's longest logic path is roughly twice as
long. **Timing was not measured** (no Vivado here); on a 125 MHz clock it is expected to fit, but check
it with `scripts/fpga_vivado.tcl` before relying on it. If the core's clock must go faster, build with
`IterPerCycle=1`.

All tests pass for both settings (`IPC=1 sh scripts/run_unit_tb.sh`, `make test`, `make full`). To use
the 1-bit version in the core, change the default of `IterPerCycle` to 1 in `cve2_isqrt.sv`.

## Repository layout

| Path | Content |
|---|---|
| `cve2/rtl/` | the core with the isqrt changes (`cve2_isqrt.sv` is new) |
| `scripts/isqrt_rtl.patch` | every RTL change versus upstream CVE2 |
| `tb/`, `Makefile` | Verilator testbench and flow |
| `sw/` | start-up code, `isqrt.h` (instruction + C model), tests `hw_isqrt.c`, `sw_isqrt.c` |
| `unit_tb/` | exhaustive stand-alone test of the unit |
| `fpga/`, `scripts/fpga_*` | FPGA top level, XDC (Zybo Z7-10), Vivado and Yosys flows |
| `docs/img/` | figures used in this README |
| `report.pdf` | design report |

## Quick start

```sh
sudo apt install verilator gcc-riscv64-unknown-elf build-essential git   # Ubuntu 24.04
make test      # build + run sw_isqrt and hw_isqrt
make full      # exhaustive sweeps
make unit      # exhaustive test of the isqrt unit alone
```

## Status and limits

- Simulation: all tests pass (see `results/`).
- FPGA: area comes from Yosys only. **Timing (max clock) and power were not measured**; run
  `scripts/fpga_vivado.tcl` to get them.
- Interrupts and debug requests during an `isqrt` are not simulated (the testbench has no stimulus for them).
- Alternatives (unrolled 1-cycle, radix-4 in 9 cycles, reuse of the ALU adder, Newton-Raphson, early
  termination) are discussed in `report.pdf`.

## License

Apache-2.0. Based on CVE2 (OpenHW Group); see `NOTICE`.
