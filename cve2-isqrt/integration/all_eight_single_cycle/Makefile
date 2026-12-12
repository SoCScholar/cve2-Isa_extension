# Build and run CVE2 simulations with Verilator.
#   make test                 build everything, run all software, instruction-level and network tests
#   make run TEST=hw_dot4     run one program (sw/<TEST>.c)
#   make full                 exhaustive register/encoding sweeps of all four hw_* tests (-DFULL_SWEEP), no trace
#   make unit                 stand-alone unit tests (scripts/run_unit_tb.sh)
# Each run writes build/<TEST>_00000000.log (instruction trace) and build/<TEST>.vcd (first 20000 cycles).
# On macOS add RISCV=riscv64-elf-
RISCV   ?= riscv64-unknown-elf-
TEST    ?= hw_dot4
CC      := $(RISCV)gcc
OBJCOPY := $(RISCV)objcopy
OBJDUMP := $(RISCV)objdump

BUILD   := build
CFLAGS  := -march=rv32imc_zicsr_zifencei -mabi=ilp32 -O2 -g -ffreestanding -nostdlib -mno-relax \
           -Wall -Wextra -Isw/lib -DCOMBINED
LDFLAGS := -T sw/lib/link.ld -nostartfiles -Wl,--no-warn-rwx-segments
LIBSRC  := sw/lib/crt0.S sw/lib/jit.S sw/lib/printf.c sw/lib/trap.c
TESTS   := sw_isqrt sw_dot4 sw_satclamp sw_rsqrt hw_isqrt hw_dot4 hw_satclamp hw_rsqrt mlp_bench digits_bench
RTL     := $(wildcard cve2/rtl/*.sv) files.f files_sim.f
TBSRC   := tb/tb_top.sv tb/tb_mem.sv tb/tb_main.cpp tb/tb_waves.vlt

SIM     := $(BUILD)/obj/Vtb_top

all: $(SIM)

$(SIM): $(RTL) $(TBSRC)
	@mkdir -p $(BUILD)
	verilator --cc --exe --build --trace -j 2 -O1 --top-module tb_top \
	  -DRVFI -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD -Wno-MULTIDRIVEN \
	  --Mdir $(BUILD)/obj -f files.f -f files_sim.f \
	  tb/tb_waves.vlt tb/tb_top.sv tb/tb_mem.sv $(abspath tb/tb_main.cpp)

$(BUILD)/%.elf: sw/%.c $(LIBSRC) sw/lib/*.h sw/lib/link.ld
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(LIBSRC) $< -lgcc

$(BUILD)/%.hex: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $(BUILD)/$*.bin
	od -An -v -t x4 -w4 $(BUILD)/$*.bin | tr -d ' ' > $@
	$(OBJDUMP) -d -M no-aliases $< > $(BUILD)/$*.dis

.PRECIOUS: $(BUILD)/%.elf $(BUILD)/%.hex

run: $(SIM) $(BUILD)/$(TEST).hex
	$(SIM) +hex=$(BUILD)/$(TEST).hex +cve2_tracer_enable=1 \
	  +cve2_tracer_file_base=$(BUILD)/$(TEST) +waves=$(BUILD)/$(TEST).vcd

test: $(SIM)
	@for t in $(TESTS); do $(MAKE) --no-print-directory run TEST=$$t || exit 1; done
	@echo "ALL TESTS PASSED"

# exhaustive sweeps: no tracer and no waves (the trace would be hundreds of MB)
FULLTESTS := hw_isqrt hw_dot4 hw_satclamp hw_rsqrt
full: $(SIM)
	@mkdir -p $(BUILD)
	@for t in $(FULLTESTS); do \
	  echo "== full sweep $$t"; \
	  $(CC) $(CFLAGS) -DFULL_SWEEP $(LDFLAGS) -o $(BUILD)/$${t}_full.elf $(LIBSRC) sw/$$t.c -lgcc || exit 1; \
	  $(OBJCOPY) -O binary $(BUILD)/$${t}_full.elf $(BUILD)/$${t}_full.bin; \
	  od -An -v -t x4 -w4 $(BUILD)/$${t}_full.bin | tr -d ' ' > $(BUILD)/$${t}_full.hex; \
	  $(SIM) +hex=$(BUILD)/$${t}_full.hex +cve2_tracer_enable=0 +max_cycles=200000000 || exit 1; \
	done
	@echo "ALL FULL SWEEPS DONE"

unit:
	scripts/run_unit_tb.sh

clean:
	rm -rf $(BUILD)

.PHONY: all run test full unit clean
