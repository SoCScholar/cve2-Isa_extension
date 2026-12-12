# satclamp: relu, sat8, usat8 and sadd instructions for the CVE2 RISC-V core

Four new single-cycle instructions for quantised neural-network code, added to [CVE2](https://github.com/openhwfoundation/cve2): `relu` (max(x,0)), `sat8` (clamp to -128..127), `usat8` (clamp to 0..255) and `sadd` (signed saturating 32-bit add). A saturating add drops from 23 to 7 cycles per element (**3.3x**), ReLU + clamp to uint8 from 14.5 to 10.0 cycles per value (1.4x, limited by loads and stores), all in simulation of the real core.

This is one of several small, independent extension projects for the same core. Every project is a complete repository: the RTL of the unit, the changes in the core as a patch, tests, scripts for the FPGA area comparison, and the report.

**Contents:** [1 The problem](#1-the-problem) · [2 The idea](#2-the-idea) · [3 Where it sits in the CPU](#3-where-it-sits-in-the-cpu) · [4 How it computes](#4-how-it-computes) · [5 Design decisions](#5-design-decisions) · [6 Evidence](#6-evidence) · [7 Status and limits](#7-status-and-limits) · [Repository layout](#repository-layout) · [Quick start](#quick-start) · [Encoding map](#encoding-map-all-projects) · [License](#license)

---

## 1. The problem

After every layer of an int8 network the 32-bit accumulators are converted back to 8 bit: apply ReLU, then clamp (saturate) to the output range. Without saturation, a value that is slightly too large wraps around and becomes a completely wrong small or negative number. A base RV32IM core has no min/max/clamp instruction (the bit-manipulation extension that has them is not enabled in this configuration), so each clamp is a compare, a branch and a move, twice.

Measured on this core: relu + clamp to 0..255 takes **14.5 cycles per value**, and a saturating 32-bit add (checked with a 64-bit sum) takes **23 cycles**. Both loops are full of branches, and every taken branch costs extra cycles on this core.

![One saturating add in plain C (23 cycles measured) versus one sadd instruction (1 cycle).](docs/img/fig_timeline.svg)

*One saturating add in plain C (23 cycles measured) versus one sadd instruction (1 cycle).*


## 2. The idea

Every one of these operations needs only the sign bit, a few high bits, or one add that the ALU already contains. They fit into one cycle at almost no hardware cost.

![Input/output behaviour of the three unary instructions (the dashed line is the identity).](docs/img/fig_sat_ops.svg)

*Input/output behaviour of the three unary instructions (the dashed line is the identity).*

![Encoding of the four instructions (R-type, custom-1, funct7 = 0).](docs/img/fig_encoding.svg)

*Encoding of the four instructions (R-type, custom-1, funct7 = 0).*


## 3. Where it sits in the CPU

CVE2 is a two-stage pipeline: the **IF** stage fetches and expands compressed instructions, the **ID/EX** stage decodes, reads the register file, executes and writes the result back. Simple integer instructions finish in exactly one cycle of ID/EX: the decoder chooses an ALU operator, the ALU computes while the operands are read, and the result multiplexer sends the answer to the register-file write port at the end of the same cycle. The new unit is built into that path, not next to it.

![The satclamp unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.](docs/img/fig_cpu.svg)

*The satclamp unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.*

What was changed in the RTL (`scripts/satclamp_rtl.patch` lists every line against upstream CVE2 commit 48e6c27):

- `cve2_pkg.sv`: new opcode value and four entries (`ALU_RELU`, `ALU_SAT8`, `ALU_USAT8`, `ALU_SADD`) in `alu_op_e` (the enum is 7 bits wide and used 65 of 128 values, so no width change is needed);
- `cve2_decoder.sv`: legality check (which encodings are valid, which must still trap) and the mapping encoding -> ALU operator, including `rf_ren_a/b` so the load-use hazard logic knows which source registers are really read;
- `cve2_alu.sv`: instance of `cve2_satclamp` and one extra case in the result multiplexer;
- `cve2_tracer*.sv`: mnemonics for the instruction trace (simulation only, not synthesised).

Not changed: the register file (still two read ports and one write port), the ID controller (no stall, no new state), `cve2_core`, `cve2_ex_block`, the load/store unit, the CSRs, and the core configuration of the Verilator testbench in `tb/` (`tb/` is byte-identical to the original).


## 4. How it computes

![How each operation is decided from a few bits.](docs/img/fig_sat_logic.svg)

*How each operation is decided from a few bits.*

The unit `cve2_satclamp.sv` is one `case` statement on a 2-bit operation code. The three unary operations never subtract: whether `x` fits into int8 is decided by checking that bits 31..7 are all equal (all 0 or all 1), and into uint8 by checking that bits 31..8 are all 0. A 25-input AND/NOR is two LUT levels; a subtract-and-compare would use a carry chain. For `sadd` the overflow rule is the classic one: two operands of the same sign whose sum has the other sign overflowed, and the correct saturated value is decided by the sign of the operands.

```
ovf = (a[31] == b[31]) && (sum[31] != a[31]);
sadd = ovf ? (a[31] ? 32'h80000000 : 32'h7fffffff) : sum;
```


## 5. Design decisions


### Decision: four instructions in one unit

The four operations share the same pattern (look at the sign or the top bits, replace the value by a constant or keep it), so they share one small unit and one decoder rule. Splitting them into four projects would multiply the decoder and multiplexer overhead. The set was chosen from what the requantisation step of int8 inference actually needs: ReLU, signed clamp (`sat8`, for signed activations), unsigned clamp (`usat8`: negative values become 0, so it also performs the ReLU for unsigned output), and a saturating accumulate.


### Decision: unary instructions require rs2 = 0

`relu`, `sat8` and `usat8` use only `rs1`. The unused `rs2` field must be zero, otherwise the instruction is illegal. This keeps the decoder honest (no hidden behaviour behind unused bits), leaves those bits available for a future immediate/bound operand, and lets the decoder report `rf_ren_b = 0` so that a load that has not finished yet in register `rs2` cannot stall the instruction for no reason.


### Decision: no clamp with programmable bounds

A general `clamp rd, rs1, lo, hi` needs three source operands, and the register file has two read ports. The fixed ranges int8 and uint8 cover quantised inference; other ranges can be built with two ordinary compare instructions.


### Decision: sadd re-uses the adder of the ALU

![Sharing the adder avoids a second carry chain.](docs/img/fig_sat_decision.svg)

*Sharing the adder avoids a second carry chain.*

The ALU contains a 32-bit adder that is used by add, sub, compares and branches. In its default setting it computes `a + b`, so `sadd` only has to read its output (`adder_result`). A separate adder inside the unit works but costs 8 more CARRY4 and about 135 extra LUT in the whole-design result (measured: +361 LUT versus +226 LUT with sharing). Both versions pass exactly the same tests. The shared version does not change which operators drive the adder (only `ALU_SUB`, the compares and min/max negate operand b), so no existing instruction is affected.


### Decision: detect limits by bit patterns, not by compare

A compare against 127 or 255 would need an adder-based comparator (a second carry chain). Checking the upper bits is a wide AND of existing wires, which costs about the same area but only two LUT levels of delay. The unit test checks all 65 536 16-bit patterns for the unary operations, sign-extended and zero-extended, plus the thresholds and their neighbours, so the bit-pattern rule is proven equal to the arithmetic definition.


### Decision: use a custom opcode, keep every other encoding illegal

The base ISA reserves the four `custom-*` opcodes for vendor extensions, so the instruction can never collide with a standard extension that a compiler or toolchain assumes. Funct3 = 010, 011, 100, 101 select `relu`, `sat8`, `usat8`, `sadd` in custom-1. The decoder accepts only the exact bit patterns of the new instructions. Legal: `funct7 = 0`, `funct3 in {2,3,4}` with `rs2 = 0`, `funct3 = 5` with any `rs2`. Not legal: unary operations with `rs2 != 0`, any other `funct3` or `funct7` in custom-1, and the same patterns in the other custom opcodes. Everything else in the same opcode keeps raising an illegal-instruction exception: `mcause = 2`, `mepc` = address of the instruction, `mtval` = the instruction word, and `rd` is not written. This matters for software that probes for an extension by executing an instruction and catching the trap, and it keeps unused encodings free for later growth. The combined map of all projects is at the end of this document so that the three extensions can later be merged into one core without conflicts.


### Decision: one clock cycle, no stall logic

The task for the first project (`isqrt`) was solved with an iterative multi-cycle unit because a square root does not fit into one clock period. For the instructions in this project the opposite choice was made, because the goal is the smallest possible cycle count: the unit is purely combinational and its result is selected by the ALU result multiplexer. That gives a latency of one cycle, the same as `add`, and means that no handshake, busy flag, counter, or stall of the ID controller is needed: the instruction cannot be interrupted half-way, it cannot leave a half-written state, and `minstret` and exceptions behave exactly as for any ALU instruction. A software sequence for the same function contains branches, and each taken branch costs extra cycles on this core, so the single-cycle version is much more than one instruction faster.

The price of a one-cycle result is the length of the combinational path. A longer path can lower the maximum clock frequency of the whole core, because the clock must fit the slowest path. This was **not measured** (no Vivado/timing tool was available), see 'Status and limits'. If timing is a problem, the standard remedy is to split the unit and register the result, which would make it a 2-cycle instruction using the same stall mechanism that `div` and `isqrt` use.


### Decision: put the unit inside the ALU, not behind a new interface

| Option | Good | Bad |
|---|---|---|
| CV-X-IF coprocessor interface | designed for this | forbidden by the task; adds handshake latency and a new interface |
| Separate unit with its own result path (like the multiplier) | independent | needs a new input in the writeback mux and ready/valid control |
| **Inside the ALU result multiplexer (chosen)** | no new control, no new write port, same timing model as `add` | path length adds to the ALU path |

The ALU already receives the two source operands and already has a path to the register-file write port. Adding one more case to its result multiplexer is the smallest possible change; the decoder only has to say which operator to use.


## 6. Evidence


### Verification

| Test | What it does | Size |
|---|---|---|
| Unit test (`unit_tb/tb_satclamp_unit.sv`) | all 65 536 16-bit patterns (sign- and zero-extended) for the three unary ops; all pairs of 24 boundary values for all four ops; 2 million random operand pairs (including small values and pairs summing to about 0); reference uses a 64-bit sum | 2 395 520 checks, 0 errors |
| Boundary values (`sw/hw_satclamp.c`) | 28 values around -128/127/255/256/32767/INT_MIN/INT_MAX for each unary op, all pairs for sadd, hand-written spot values | approx. 900 checks |
| Random vs C model | 3000 random operand sets: small values, values with sum about zero | 12 000 operations |
| Register matrix | run time assembly into RAM for every rd/rs1 (unary) and rd/rs1/rs2 (sadd), including rd = rs1 = rs2 and rd = x0 | 6049 (make test), 35 840 (make full) |
| Illegal encodings | unused funct3, every funct7 bit, unary ops with rs2 != 0, other custom opcodes; each must trap with mcause = 2, correct mepc/mtval, rd unchanged | 1044 (make test), 32 745 (make full) |
| Hazards | result forwarded to add, chained relu -> sat8 -> usat8, lw -> sadd, sadd -> sw, div/mul -> unary, usat8 -> mul, branch on the result | 40 rounds x 8 patterns |
| Performance kernels | relu + clamp of 512 values and a saturating sum of 512 values, plain C versus instructions; the results must be equal | 2 kernels |

`make test`, `make full` and the unit test pass. On the unmodified core `hw_satclamp` stops at the first custom instruction with an illegal-instruction trap.


### Performance

![Measured cycles per element (mcycle, loop overhead included).](docs/img/fig_perf.svg)

*Measured cycles per element (mcycle, loop overhead included).*

|  | Plain C | With instruction | Factor |
|---|---|---|---|
| instruction latency (dependent chain of sat8) | - | 1 cycle (measured 1.01) | - |
| relu + clamp to uint8, 512 values | 7440 cycles (14.53 per value) | 5132 cycles (10.02 per value) | 1.45x |
| saturating sum, 512 values | 11 781 cycles (23.01 per add) | 3594 cycles (7.02 per add) | 3.28x |

The requantisation loop improves less than the saturating sum because the loop itself (load, store, pointer update, branch) already costs about 9 cycles per value, and the instruction can only remove the compares and branches. In a fused kernel where the value is already in a register the gain is larger; the benchmark was left as a plain loop for honesty.


### FPGA cost (Yosys, Xilinx 7-series mapping, same firmware and top level)

|  | LUT | FF | CARRY4 | DSP48E1 | BRAM36 |
|---|---|---|---|---|---|
| original core | 3817 | 1899 | 71 | 1 | 2 |
| with satclamp | 4043 | 1899 | 69 | 1 | 2 |
| difference | +226 | +0 | -2 | +0 | +0 |

The unit alone synthesises to 87 LUT (3 LUT2, 2 LUT3, 28 LUT4, 42 LUT5, 12 LUT6) and no carry chain; the whole-design difference is larger (+226 LUT) because of decoder logic, operand fan-out and the extra multiplexer input, and because the synthesis tool restructures the shared adder logic. Timing and power were not measured.


## 7. Status and limits

- Verified in simulation (Verilator, the Verilator testbench in `tb/`). Not run on a board.
- Area is a Yosys estimate; timing and power were not measured. `sadd` puts the overflow logic behind the ALU adder, so its path is longer than a plain add: check with `fpga_vivado.tcl` before relying on the 125 MHz target.
- Interrupts and debug are not driven by the Verilator testbench in `tb/`; the instructions are single-cycle without extra state.
- No compiler support: use the wrappers in `sw/lib/satclamp.h`.

## Repository layout

```
cve2/rtl/                 CVE2 core with the new unit (see scripts/satclamp_rtl.patch for every change)
tb/                       testbench supplied with the task, unmodified
sw/                       test programs and the helper library (sw_satclamp.c = software only, hw_satclamp.c = needs the instruction)
unit_tb/                  stand-alone unit test of the new module
scripts/                  baseline builder, Yosys/Vivado flow, demo builder, unit synthesis
fpga/                     FPGA top level, constraints (Zybo Z7-10, Zynq-7010), demo firmware
docs/img/                 figures used in this README
report/                   report.tex and report.pdf
results/                  logs of the runs quoted in this document
```

Files of this extension: `cve2/rtl/cve2_satclamp.sv` (unit), `unit_tb/tb_satclamp_unit.sv`, `sw/hw_satclamp.c`, `sw/sw_satclamp.c`, `sw/lib/satclamp.h`, `fpga/demo.c`.

FPGA demo: `fpga/demo.c`: usat8 and sadd over 4096 pseudo-random values, compared with a plain C checksum; LED value 0xb = pass.

## Quick start

```
make test                       # builds the Verilator model and runs the tests
make full                       # exhaustive sweep
sh scripts/run_unit_tb.sh       # unit test
```

Needs: Verilator >= 5.020, `riscv64-unknown-elf-gcc` with rv32imc, make. Optional: `pip install yowasp-yosys` for the area estimate.

## Encoding map (all projects)

| opcode | funct3 | instruction | project |
|---|---|---|---|
| custom-0 (0x0b) | 000 | `isqrt rd, rs1` | isqrt (first project) |
| custom-0 (0x0b) | 001 | `rsqrt rd, rs1` | rsqrt |
| custom-1 (0x2b) | 000 | `dot4 rd, rs1, rs2` | dot4 |
| custom-1 (0x2b) | 001 | `dot4u rd, rs1, rs2` | dot4 |
| custom-1 (0x2b) | 010 | `relu rd, rs1` | satclamp |
| custom-1 (0x2b) | 011 | `sat8 rd, rs1` | satclamp |
| custom-1 (0x2b) | 100 | `usat8 rd, rs1` | satclamp |
| custom-1 (0x2b) | 101 | `sadd rd, rs1, rs2` | satclamp |

## License

The CVE2 sources are Apache-2.0 (see `LICENSE`, `NOTICE`). The new files in this repository are offered under the same license; put your own name in the copyright line before publishing.
