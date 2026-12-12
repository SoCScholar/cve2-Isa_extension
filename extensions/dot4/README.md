# dot4 / dot4u: int8 dot-product instructions for the CVE2 RISC-V core

Two new instructions, `dot4` and `dot4u`, added to [CVE2](https://github.com/openhwfoundation/cve2): the dot product of four packed 8-bit values with four packed 8-bit values, `rd = a0*b0 + a1*b1 + a2*b2 + a3*b3`, in **one clock cycle**. This is the inner loop of every quantised (int8) neural network layer. An int8 dot product of 256 elements drops from 3594 to 715 cycles (**5.0x**; 14.0 -> 2.8 cycles per multiply-accumulate), measured in simulation of the real core.

This is one of several small, independent extension projects for the same core. Every project is a complete repository: the RTL of the unit, the changes in the core as a patch, tests, scripts for the FPGA area comparison, and the report.

**Contents:** [1 The problem](#1-the-problem) · [2 The idea](#2-the-idea) · [3 Where it sits in the CPU](#3-where-it-sits-in-the-cpu) · [4 How it computes](#4-how-it-computes) · [5 Design decisions](#5-design-decisions) · [6 Evidence](#6-evidence) · [7 Status and limits](#7-status-and-limits) · [Repository layout](#repository-layout) · [Quick start](#quick-start) · [Encoding map](#encoding-map-all-projects) · [License](#license)

---

## 1. The problem

Neural-network inference on small devices uses 8-bit integers: weights are `int8`, activations are `int8` or `uint8`, and the heart of a convolution or a fully connected layer is a long sum of products `sum(a[i]*w[i])`. A base RV32IM core has no instruction that works on bytes inside a register: each multiplication needs a byte load (or shift and mask), a sign extension, a 32-bit `mul` and an `add`.

Measured on this core (`sw/hw_dot4.c`, compiled with `-O2`, 256 elements): **3594 cycles = 14.04 cycles per multiply-accumulate**. The loop also needs a counter and a branch.

![Four multiply-accumulates in plain C (about 56 cycles at 14 per MAC, first 40 drawn) versus one dot4 instruction (1 cycle).](docs/img/fig_timeline.svg)

*Four multiply-accumulates in plain C (about 56 cycles at 14 per MAC, first 40 drawn) versus one dot4 instruction (1 cycle).*


## 2. The idea

A 32-bit register already holds four int8 values. If the ALU multiplies the four byte pairs at the same time and adds the four products, one instruction does the work of four loads, four multiplications and three additions. The data stays packed in memory (four weights per 32-bit word, loaded with one `lw`), so the memory traffic also drops by 4x per multiply-accumulate.

```
// plain C                                  // with the extension
for (i = 0; i < n; i++)                    for (i = 0; i < n/4; i++)
    sum += a[i] * b[i];                        sum += dot4_hw(pa[i], pb[i]);   // pa, pb: uint32_t* to the same bytes
```

![Encoding of dot4 and dot4u (R-type, custom-1, funct7 = 0).](docs/img/fig_encoding.svg)

*Encoding of dot4 and dot4u (R-type, custom-1, funct7 = 0).*


## 3. Where it sits in the CPU

CVE2 is a two-stage pipeline: the **IF** stage fetches and expands compressed instructions, the **ID/EX** stage decodes, reads the register file, executes and writes the result back. Simple integer instructions finish in exactly one cycle of ID/EX: the decoder chooses an ALU operator, the ALU computes while the operands are read, and the result multiplexer sends the answer to the register-file write port at the end of the same cycle. The new unit is built into that path, not next to it.

![The dot4 unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.](docs/img/fig_cpu.svg)

*The dot4 unit sits inside the ALU. Only the decoder, the ALU result multiplexer and the tracer (simulation) are touched; the register file, the load/store unit, the multiplier/divider and the ID controller are unchanged.*

What was changed in the RTL (`scripts/dot4_rtl.patch` lists every line against upstream CVE2 commit 48e6c27):

- `cve2_pkg.sv`: new opcode value and two entries (`ALU_DOT4`, `ALU_DOT4U`) in `alu_op_e` (the enum is 7 bits wide and used 65 of 128 values, so no width change is needed);
- `cve2_decoder.sv`: legality check (which encodings are valid, which must still trap) and the mapping encoding -> ALU operator, including `rf_ren_a/b` so the load-use hazard logic knows which source registers are really read;
- `cve2_alu.sv`: instance of `cve2_dot4` and one extra case in the result multiplexer;
- `cve2_tracer*.sv`: mnemonics for the instruction trace (simulation only, not synthesised).

Not changed: the register file (still two read ports and one write port), the ID controller (no stall, no new state), `cve2_core`, `cve2_ex_block`, the load/store unit, the CSRs, and the core configuration of the Verilator testbench in `tb/` (`tb/` is byte-identical to the original).


## 4. How it computes

The unit `cve2_dot4.sv` has four identical lanes. Lane *i* takes byte *i* of `rs1` and of `rs2`, widens them, multiplies them, and the four products go into an adder tree:

![Worked example: rs1 = 0x807ffe03, rs2 = 0x80ff0705 gives 16384 - 127 - 14 + 15 = 16258.](docs/img/fig_dot4_lanes.svg)

*Worked example: rs1 = 0x807ffe03, rs2 = 0x80ff0705 gives 16384 - 127 - 14 + 15 = 16258.*

In SystemVerilog the whole lane is two lines (`a_ext` is 9 bit signed, `b_s` is 8 bit signed; the product is 17 bit):

```
wire signed [8:0] a_ext = {a_unsigned_i ? 1'b0 : a[7], a[7:0]};
wire signed [7:0] b_s   = b[7:0];
wire signed [16:0] prod = a_ext * b_s;
```

The 17-bit products are summed in a 19-bit adder (two bits of headroom) and sign-extended to 32 bits. The widths are enough for every case. Largest results: `dot4` 4 x (-128) x (-128) = 65536, `dot4u` 4 x 255 x 127 = 129540; smallest: `dot4u` 4 x 255 x (-128) = -130560. So the full range is -130560 ... +129540, which needs 18 bits.


## 5. Design decisions

Each decision lists what was considered, what was chosen and what it costs. Numbers are measured on this repository unless marked otherwise.


### Decision: two instructions, signed and unsigned activations

![dot4 treats the first operand as signed, dot4u as unsigned. Both share one multiplier.](docs/img/fig_dot4_signed.svg)

*dot4 treats the first operand as signed, dot4u as unsigned. Both share one multiplier.*

Weights are almost always signed int8. Activations are signed in some networks and unsigned in others (after a ReLU the values are 0..255). If only a signed instruction existed, every unsigned activation would have to be converted (subtract 128 and correct the sum afterwards), which costs instructions in the inner loop. Supporting both costs one AND gate on the sign bit of each lane, because a 9-bit signed multiplier covers both the signed -128..127 and the unsigned 0..255 range of operand `a`. A fully unsigned x unsigned mode was left out: it would need a second multiplier variant and is rare in practice.


### Decision: no accumulator input

![A three-operand multiply-accumulate would need a third register-file read port.](docs/img/fig_dot4_decision.svg)

*A three-operand multiply-accumulate would need a third register-file read port.*

A fused `acc + dot4` is what some commercial cores offer, but CVE2's register file has exactly two read ports and the task forbids changing the core configuration. So the result is returned alone and the `add` is a normal instruction. Measured effect: the loop (two loads, `dot4`, `add`, loop control) takes about 11 cycles per 4 multiply-accumulates (715 cycles / 64 iterations = 2.79 per MAC); the `add` is only one of them.


### Decision: let the synthesiser use DSP blocks

Eight-bit multipliers are tiny. Yosys maps each lane onto one DSP48E1 slice of the Zynq (4 slices; the XC7Z010 has 80, the original core already uses 1 for the 32x32 multiplier). The other option, building the multipliers from LUTs, would use LUTs and carry chains instead (not measured here) and would free the DSPs. DSPs were accepted because they are otherwise unused, they have dedicated routing and add no flip-flops. The source stays vendor-neutral (plain `*`), so a LUT mapping can be forced with a synthesis attribute if DSPs are needed elsewhere. The area table shows the result: +116 LUT and +4 DSP.


### Decision: lane results are not saturated or truncated

The sum is returned as a 32-bit two's-complement integer, never wrapped to 8 or 16 bits. One instruction cannot overflow (the range -130560 ... +129540 uses 18 bits), and a 32-bit accumulator can take about 16 000 worst-case instructions before it could overflow. Re-quantisation to int8 is a separate step; the `satclamp` project provides `sat8`/`usat8` for it.


### Decision: result sign-extended, rs2 is a full register field

Both source fields are real registers, so the instruction needs `rf_ren_a = rf_ren_b = 1`; the decoder sets this so the load-use stall logic waits for loaded operands. Unlike the unary instructions of the other projects there is no 'rs2 must be zero' rule, so 32 values of `rs2` are all legal.


### Decision: use a custom opcode, keep every other encoding illegal

The base ISA reserves the four `custom-*` opcodes for vendor extensions, so the instruction can never collide with a standard extension that a compiler or toolchain assumes. Funct3 = 000 selects `dot4` and 001 selects `dot4u` in custom-1. The decoder accepts only the exact bit patterns of the new instructions. Legal: `funct7 = 0`, `funct3 in {0,1}`, `opcode = 0101011`, any `rs1`, `rs2`, `rd`. Not legal: any other `funct7` or `funct3` in custom-1, and the same field pattern in the other custom opcodes. Everything else in the same opcode keeps raising an illegal-instruction exception: `mcause = 2`, `mepc` = address of the instruction, `mtval` = the instruction word, and `rd` is not written. This matters for software that probes for an extension by executing an instruction and catching the trap, and it keeps unused encodings free for later growth. The combined map of all projects is at the end of this document so that the three extensions can later be merged into one core without conflicts.


### Decision: one clock cycle, no stall logic

The task for the first project (`isqrt`) was solved with an iterative multi-cycle unit because a square root does not fit into one clock period. For the instructions in this project the opposite choice was made, because the goal is the smallest possible cycle count: the unit is purely combinational and its result is selected by the ALU result multiplexer. That gives a latency of one cycle, the same as `add`, and means that no handshake, busy flag, counter, or stall of the ID controller is needed: the instruction cannot be interrupted half-way, it cannot leave a half-written state, and `minstret` and exceptions behave exactly as for any ALU instruction. Compared with a multi-cycle design (for example 4 cycles with one multiplier) it is 4x faster per instruction; compared with the software loop the saving comes from removing 3 of the 4 loads and all of the sign extension.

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
| Unit test (`unit_tb/tb_dot4_unit.sv`, Verilator) | all 65536 byte pairs in each of the 4 lanes, in both modes; the same with random data in the other lanes (lane isolation); extreme patterns; 2 million random operand pairs per mode | 4 655 432 checks, 0 errors |
| Directed values (`sw/hw_dot4.c`) | zeros, ones, extremes (-128 x -128, 255 x -128), mixed signs, computed by hand and by two independent C models | 9 vectors x 2 modes |
| Random vs C model | random operands, and every byte pair in lane 0 with random neighbours | 11 192 operations |
| Register matrix | assemble the instruction at run time into RAM for every rd/rs1/rs2 and execute it (`fence.i`); covers rd = rs1, rd = rs2, rs1 = rs2, rd = x0 | 5954 (make test), 65 536 (make full) |
| Illegal encodings | all funct7 x funct3 combinations in custom-1 except the two legal ones, plus the same pattern in custom-0, -2, -3; each must trap with mcause = 2, correct mepc and mtval, rd unchanged | 1028 (make test), 32 710 (make full) |
| Hazards | result used by the next instruction (add, shift), chained dot4 -> dot4u, load -> dot4, dot4 -> store, div/mul -> dot4, dot4 -> mul, branch on the result | 50 rounds x 9 patterns |
| Performance kernels | 256-element int8 dot product in C and with dot4/dot4u; both results must be equal | 2 kernels |

`make test`, `make full` and the unit test all pass. On the unmodified core `sw_dot4` passes (software only) and `hw_dot4` stops with an illegal-instruction exception, as it should.


### Performance

![int8 dot product of 256 elements (measured with mcycle on the simulated core).](docs/img/fig_perf.svg)

*int8 dot product of 256 elements (measured with mcycle on the simulated core).*

|  | Plain C (-O2) | dot4 / dot4u | Factor |
|---|---|---|---|
| instruction latency (dependent chain) | - | 1 cycle (measured 1.06 including counter-read overhead) | - |
| 256-element int8 dot product | 3594 cycles | 715 cycles | 5.03x |
| cycles per multiply-accumulate | 14.04 | 2.79 | 5.0x |
| unsigned activations (dot4u) | 3594 cycles | 715 cycles | 5.03x |

The loop speed-up (5.0x) is below the theoretical 14x per instruction because the loop still has two word loads, an add and loop control per four elements. Unrolling the loop would likely raise the factor further; this was not done so that the numbers show a plain, compiler-style loop.


### FPGA cost (Yosys, Xilinx 7-series mapping, same firmware and top level)

|  | LUT | FF | CARRY4 | DSP48E1 | BRAM36 |
|---|---|---|---|---|---|
| original core | 3817 | 1899 | 71 | 1 | 2 |
| with dot4 | 3933 | 1899 | 69 | 5 | 2 |
| difference | +116 | +0 | -2 | +4 | +0 |

The unit alone synthesises to 4 DSP48E1 and 4 LUT; the whole-design difference (+116 LUT) comes from the adder tree, the operand fan-out and the decoder. No flip-flops are added because the unit is combinational. These are open-source (Yosys) estimates for the XC7Z010 target; Vivado results will differ slightly. Timing and power were **not** measured.


## 7. Status and limits

- Verified in simulation (Verilator, the Verilator testbench in `tb/`). Not run on a board.
- Area is a Yosys estimate; timing (maximum clock frequency) and power were not measured because no Vivado licence/tool was available. The 4 multipliers plus adder tree are one combinational stage in front of the register-file write port: check `fpga_vivado.tcl` output before relying on the 125 MHz target.
- Interrupts and debug requests are not driven by the Verilator testbench in `tb/`. The instruction is single-cycle and has no extra state, so it cannot be interrupted half-way; this is argued from the design, not simulated.
- dot4 cannot be emitted by a compiler automatically; it is used through the inline-assembly wrappers in `sw/lib/dot4.h`.
- Custom encodings can clash with other vendors' extensions if you integrate third-party code; see the encoding map.

## Repository layout

```
cve2/rtl/                 CVE2 core with the new unit (see scripts/dot4_rtl.patch for every change)
tb/                       testbench supplied with the task, unmodified
sw/                       test programs and the helper library (sw_dot4.c = software only, hw_dot4.c = needs the instruction)
unit_tb/                  stand-alone unit test of the new module
scripts/                  baseline builder, Yosys/Vivado flow, demo builder, unit synthesis
fpga/                     FPGA top level, constraints (Zybo Z7-10, Zynq-7010), demo firmware
docs/img/                 figures used in this README
report/                   report.tex and report.pdf
results/                  logs of the runs quoted in this document
```

Files of this extension: `cve2/rtl/cve2_dot4.sv` (unit), `unit_tb/tb_dot4_unit.sv`, `sw/hw_dot4.c`, `sw/sw_dot4.c`, `sw/lib/dot4.h`, `fpga/demo.c`.

FPGA demo: `fpga/demo.c`: 64 dot products of 256 elements, result compared with an independent C checksum; LED value 0xb = pass.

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
