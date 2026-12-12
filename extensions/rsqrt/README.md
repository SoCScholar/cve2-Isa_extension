# rsqrt: reciprocal square-root estimate instruction for the CVE2 RISC-V core

One new single-cycle instruction, `rsqrt rd, rs1`, added to [CVE2](https://github.com/openhwfoundation/cve2): an estimate of the reciprocal square root, `rd ~ 2^32 / sqrt(rs1)`, correct to 7.9 bits (maximum error 0.425 %). It is the core of normalisation layers (layer norm, L2 normalise, RMS norm). A software version of the same algorithm costs 42 cycles per value, the instruction 8 (**5.2x**, loop included); the instruction itself takes one cycle.

This is one of several small, independent extension projects for the same core. Every project is a complete repository: the RTL of the unit, the changes in the core as a patch, tests, scripts for the FPGA area comparison, and the report.

**Contents:** [1 The problem](#1-the-problem) · [2 The idea](#2-the-idea) · [3 Where it sits in the CPU](#3-where-it-sits-in-the-cpu) · [4 How it computes](#4-how-it-computes) · [5 Design decisions](#5-design-decisions) · [6 Evidence](#6-evidence) · [7 Status and limits](#7-status-and-limits) · [Repository layout](#repository-layout) · [Quick start](#quick-start) · [Encoding map](#encoding-map-all-projects) · [License](#license)

---

## 1. The problem

Normalisation needs `1/sqrt(v)` for a variance or a norm, and the quantity is an integer on an integer-only core without floating point. Doing it exactly means an integer square root (about 150 cycles, see the first project) plus a division. A faster software route finds the leading one, normalises the number, looks up a table and shifts: about **42 cycles per value** measured here, mostly spent on the leading-one search and the normalisation.

![42 cycles of a software rsqrt (first 40 drawn) versus one rsqrt instruction.](docs/img/fig_timeline.svg)

*42 cycles of a software rsqrt (first 40 drawn) versus one rsqrt instruction.*


## 2. The idea

Write `x = t * 2^(2e)` with `t` in [1, 4). Then `1/sqrt(x) = t^(-1/2) * 2^(-e)`. The power of two is a shift. The factor `t^(-1/2)` is a smooth function of `t` in a limited range, so a small table gives it with a few bits of precision. The hardware therefore needs a leading-one detector, a shifter, a 128-entry table and another shifter, and all of that is combinational logic, so the answer is ready in the cycle of the instruction.

![Left: the table (red) follows t^(-1/2) with one value per cell. Right: relative error of the instruction over the whole 32-bit range (max 0.425 % at x = 2).](docs/img/fig_rsqrt_math.svg)

*Left: the table (red) follows t^(-1/2) with one value per cell. Right: relative error of the instruction over the whole 32-bit range (max 0.425 % at x = 2).*

![Encoding of rsqrt (R-type, custom-0, funct3 = 001, rs2 field = 0).](docs/img/fig_encoding.svg)

*Encoding of rsqrt (R-type, custom-0, funct3 = 001, rs2 field = 0).*


## 3. Where it sits in the CPU

CVE2 is a two-stage pipeline: the **IF** stage fetches and expands compressed instructions, the **ID/EX** stage decodes, reads the register file, executes and writes the result back. Simple integer instructions finish in exactly one cycle of ID/EX: the decoder chooses an ALU operator, the ALU computes while the operands are read, and the result multiplexer sends the answer to the register-file write port at the end of the same cycle. The new unit is built into that path, not next to it.

![The rsqrt unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.](docs/img/fig_cpu.svg)

*The rsqrt unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.*

What was changed in the RTL (`scripts/rsqrt_rtl.patch` lists every line against upstream CVE2 commit 48e6c27):

- `cve2_pkg.sv`: new opcode value and one entry (`ALU_RSQRT`) in `alu_op_e` (the enum is 7 bits wide and used 65 of 128 values, so no width change is needed);
- `cve2_decoder.sv`: legality check (which encodings are valid, which must still trap) and the mapping encoding -> ALU operator, including `rf_ren_a/b` so the load-use hazard logic knows which source registers are really read;
- `cve2_alu.sv`: instance of `cve2_rsqrt` and one extra case in the result multiplexer;
- `cve2_tracer*.sv`: mnemonics for the instruction trace (simulation only, not synthesised).

Not changed: the register file (still two read ports and one write port), the ID controller (no stall, no new state), `cve2_core`, `cve2_ex_block`, the load/store unit, the CSRs, and the core configuration of the Verilator testbench in `tb/` (`tb/` is byte-identical to the original).


## 4. How it computes

![A complete example, step by step.](docs/img/fig_rsqrt_worked.svg)

*A complete example, step by step.*

![Block diagram of `cve2_rsqrt.sv`.](docs/img/fig_rsqrt_datapath.svg)

*Block diagram of `cve2_rsqrt.sv`.*

Step by step, for a 32-bit input `x`:

- **Leading one**: `n` = index of the highest set bit (0..31). If `x = 0` the result is forced to 0xFFFFFFFF (the closest value to infinity that fits).
- **Octave and parity**: `x = t * 2^(2e)` with `e = n >> 1`. If `n` is even `t` is in [1, 2), if `n` is odd `t` is in [2, 4). Parity `p = n[0]` tells which one.
- **Normalise**: shift `x` left by `31 - n` so the leading one is bit 31. The six bits just below it, `f`, say in which of 64 equal cells of the interval `t` lies.
- **Table**: address `{p, f}` (7 bits, 128 entries) gives `T = round(1024 / sqrt(t_mid))`, with `t_mid` the middle of the cell. All entries are between 512 and 1021, so 10 bits.
- **Scale**: result = `T << (22 - e)`. Here 2^32 * t^(-1/2) * 2^(-e) = (1024 t^(-1/2)) * 2^(22-e).

The table is generated by a Python script (`scripts/gen_table.py`) and pasted into the RTL and into the C model. The unit test does not trust it: it recomputes every entry with `$sqrt`. The first entries are: 1020, 1012, 1005, 997, 990, 983, 976, 969, ... (cell width is 1/64 of t for even n, 2/64 for odd n).


## 5. Design decisions


### Decision: output format - a 0.32 fixed-point value of 2^32/sqrt(x)

The core has no floating point, so the answer must be an integer. Returning `2^32/sqrt(x)` means the result occupies the whole register (for small x it is near 2^32), keeps full resolution for large inputs (x near 2^32 gives about 65536), and is a plain unsigned number that can be multiplied with `mulhu` to scale another value: `a / sqrt(x) = mulhu(a, rsqrt(x))`. The result for `x = 1` is 0xFF000000 instead of 2^32 because 2^32 does not fit into 32 bits; for `x = 0` the result is 0xFFFFFFFF.


### Decision: table size, entry width and where to sample

![Accuracy of other table choices (computed with the Python model of the same algorithm, not by synthesis).](docs/img/fig_rsqrt_tradeoff.svg)

*Accuracy of other table choices (computed with the Python model of the same algorithm, not by synthesis).*

| Entries | 10-bit entries: max error | 8-bit entries: max error | table address bits |
|---|---|---|---|
| 32 | 1.562 % | 1.668 % | 5 |
| 64 | 0.839 % | 0.979 % | 6 |
| **128 (chosen)** | **0.425 %** | 0.628 % | 7 |
| 256 | 0.244 % | 0.472 % | 8 |

128 entries of 10 bits was chosen as the smallest table that gets below 0.5 % (7.9 bits), enough for 8-bit quantised data and enough as a starting value for one refinement step. The table address is 7 bits, which fits one 6-input LUT plus a multiplexer per output bit (a 128 x 1 ROM is 2 LUT6 and a MUXF7). 256 entries would double the table and the 8-bit entries are clearly worse. Taking the value at the **middle** of each cell instead of its edge cuts the maximum error from 0.789 % to 0.425 %, because the error becomes symmetric around zero, at no cost.


### Decision: separate tables for even and odd exponent (parity bit)

Square roots need an even power of two: for odd `n` the factor 2^(n/2) is not an integer power of two. The trick is to treat the number as `t * 2^(2e)` with `t` in [1,4) instead of [1,2), and the parity bit chooses between the interval [1,2) for even `n` and [2,4) for odd `n`. The two halves have different slopes, so they get separate cells. The alternative, multiplying odd octaves by sqrt(2) afterwards, would need an extra multiplier.


### Decision: estimate only; refinement is software

![Correct bits of the estimate and after Newton-Raphson steps done in software with integer arithmetic (the second step is limited by fixed-point truncation).](docs/img/fig_rsqrt_nr.svg)

*Correct bits of the estimate and after Newton-Raphson steps done in software with integer arithmetic (the second step is limited by fixed-point truncation).*

One Newton-Raphson step `y' = y (3 - x y^2) / 2` roughly doubles the number of correct bits (7.9 -> about 15.2 bits in the worst case, since the relative error e becomes about 1.5 e^2 = 2.7e-5; 400 random inputs measured 15.4 bits, which is a sample maximum, not a bound), but needs three multiplications. A hardware version would use the 32x32 multiplier over several cycles, and then the instruction would stall the pipeline and need extra state, against the goal of fewer cycles. Because 7.9 bits are already enough for 8-bit quantised data, and the step needs only a few `mul`/`mulhu` instructions, the refinement is optional software: `rsqrt_nr()` in `sw/lib/rsqrt.h`. Measured: estimate + 1 step = 44.0 cycles per value versus 78.7 cycles for the pure software route (1.8x); estimate alone = 8.0 versus 42.1 (5.2x).


### Decision: unary instruction, rs2 must be 0, x = 0 returns all ones

Only `rs1` is read; the `rs2` field must be 0 so that the unused bits are not a hidden operand. For `x = 0` the mathematical answer is infinity. All ones is the usual saturating stand-in and it is what the next `mulhu` produces a sensible (large) result from. The alternative, 0, would silently turn infinity into a tiny number.


### Decision: no iteration, no division, no multiplier in the unit

The unit contains no adder and no multiplier: only a priority encoder, two shifters and a ROM. That keeps it from interfering with the ALU adder or the DSP of the multiplier, keeps the area small (the whole design grows by 337 LUT, no DSP, no flip-flop), and allows a one-cycle result. The cost is accuracy (0.425 %).


### Decision: use a custom opcode, keep every other encoding illegal

The base ISA reserves the four `custom-*` opcodes for vendor extensions, so the instruction can never collide with a standard extension that a compiler or toolchain assumes. Funct3 = 001 in custom-0 selects `rsqrt`; funct3 = 000 stays free for the `isqrt` instruction of the first project, so both can live in the same core. The decoder accepts only the exact bit patterns of the new instructions. Legal: `funct7 = 0`, `funct3 = 1`, `rs2 = 0`, `opcode = 0001011`, any `rs1`, `rd`. Not legal: any other combination in custom-0 (including funct3 = 0 in this project) and the same patterns in the other custom opcodes. Everything else in the same opcode keeps raising an illegal-instruction exception: `mcause = 2`, `mepc` = address of the instruction, `mtval` = the instruction word, and `rd` is not written. This matters for software that probes for an extension by executing an instruction and catching the trap, and it keeps unused encodings free for later growth. The combined map of all projects is at the end of this document so that the three extensions can later be merged into one core without conflicts.


### Decision: one clock cycle, no stall logic

The task for the first project (`isqrt`) was solved with an iterative multi-cycle unit because a square root does not fit into one clock period. For the instructions in this project the opposite choice was made, because the goal is the smallest possible cycle count: the unit is purely combinational and its result is selected by the ALU result multiplexer. That gives a latency of one cycle, the same as `add`, and means that no handshake, busy flag, counter, or stall of the ID controller is needed: the instruction cannot be interrupted half-way, it cannot leave a half-written state, and `minstret` and exceptions behave exactly as for any ALU instruction. A table-based unit has no data-dependent timing, so latency does not vary with the operand (the first project's iterative unit also has a fixed latency).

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
| Unit test (`unit_tb/tb_rsqrt_unit.sv`) | **every** input below 2^24 (16.8 M), every cell boundary of every octave +-2, powers of two and neighbours, 4 million random inputs of all magnitudes; reference recomputes the table with `$sqrt` and normalises with a different method; also checks the relative error against `2^32/sqrt(x)` on every input | 20 787 550 checks, 0 errors, worst error 0.425002 % at x = 2 |
| Cell boundaries (`sw/hw_rsqrt.c`) | first and last integer of each of the 64 cells in each of the 32 octaves (the function is monotone inside a cell, so the ends cover it) | 4096 values |
| Bit-exact vs C model | model uses the same table in C; also x = 0, 1, powers of two | about 4300 values |
| Accuracy | square-root-free check `|x*y^2/2^32 - 2^32| <= 2^32/99` (error <= 0.5 %), computed with 64-bit partial products so that nothing overflows | every value above |
| Newton-Raphson | estimate + 1 step deviation below 2^32/8000 on 400 random inputs (sample maximum 2^32/21874) | 400 values |
| Register matrix | every rd x rs1 from RAM, rd = rs1, rd = x0 | 1024 (all) |
| Illegal encodings | all funct7 x funct3 in custom-0 except the legal one, rs2 != 0, other custom opcodes; trap checks as in the other projects | 1030 (make test), 32 770 (make full) |
| Hazards | result to addi, srli -> rsqrt chain, lw -> rsqrt, rsqrt -> sw, divu/mul -> rsqrt, rsqrt -> mul | 40 rounds x 7 patterns |
| Performance kernels | 256 values, software model vs instruction, with and without one Newton step | 4 kernels |

`make test`, `make full` and the unit test pass.


### Performance

![Measured cycles per value for 256 values (mcycle, loop overhead included).](docs/img/fig_perf.svg)

*Measured cycles per value for 256 values (mcycle, loop overhead included).*

|  | Software model (same algorithm) | rsqrt | Factor |
|---|---|---|---|
| instruction latency (dependent chain) | about 45 cycles per call | 1 cycle (measured 1.01) | about 45x |
| 256 values, loop included | 10 784 cycles (42.1 per value) | 2058 cycles (8.0 per value) | 5.24x |
| with one Newton-Raphson step | 20 138 cycles (78.7 per value) | 11 274 cycles (44.0 per value) | 1.79x |


### FPGA cost (Yosys, Xilinx 7-series mapping, same firmware and top level)

|  | LUT | FF | CARRY4 | DSP48E1 | BRAM36 |
|---|---|---|---|---|---|
| original core | 3817 | 1899 | 71 | 1 | 2 |
| with rsqrt | 4154 | 1899 | 73 | 1 | 2 |
| difference | +337 | +0 | +2 | +0 | +0 |

The unit alone: 202 LUT (+4 MUXF7), 2 CARRY4, no flip-flops, no DSP. The whole-design difference (+337 LUT, +8.8 %) is larger than the unit because the synthesis tool also duplicates operand logic for the long priority-encoder / shifter path. Timing and power were not measured.


## 7. Status and limits

- Verified in simulation (Verilator, the Verilator testbench in `tb/`). Not run on a board.
- Area is a Yosys estimate; timing and power were not measured. This unit has the longest combinational path of the three projects (leading-one detector, shifter, ROM, shifter): check `fpga_vivado.tcl` results at the 125 MHz target. If it fails, the unit can be pipelined into a 2-cycle instruction.
- The result is an approximation (0.425 % max). It is not a drop-in replacement for an exactly rounded `1/sqrt`.
- Interrupts and debug are not driven by the Verilator testbench in `tb/`; the instruction is single-cycle without extra state.
- No compiler support: use the wrapper in `sw/lib/rsqrt.h`.

## Repository layout

```
cve2/rtl/                 CVE2 core with the new unit (see scripts/rsqrt_rtl.patch for every change)
tb/                       testbench supplied with the task, unmodified
sw/                       test programs and the helper library (sw_rsqrt.c = software only, hw_rsqrt.c = needs the instruction)
unit_tb/                  stand-alone unit test of the new module
scripts/                  baseline builder, Yosys/Vivado flow, demo builder, unit synthesis
fpga/                     FPGA top level, constraints (Zybo Z7-10, Zynq-7010), demo firmware
docs/img/                 figures used in this README
report/                   report.tex and report.pdf
results/                  logs of the runs quoted in this document
```

Files of this extension: `cve2/rtl/cve2_rsqrt.sv` (unit), `scripts/gen_table.py` (table generator + error analysis), `unit_tb/tb_rsqrt_unit.sv`, `sw/hw_rsqrt.c`, `sw/sw_rsqrt.c`, `sw/lib/rsqrt.h`, `fpga/demo.c`.

FPGA demo: `fpga/demo.c`: 4096 pseudo-random values, accuracy of every result checked without a square root; LED value 0xb = pass.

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
