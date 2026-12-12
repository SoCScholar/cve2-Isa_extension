# Build and run CVE2 simulations with Verilator.
#   make test                 build everything, run sw_combined and hw_combined
#   make run TEST=hw_combined    run one program (sw/<TEST>.c)
#   make full                 exhaustive sweep (exhaustive checks), no trace
#   make unit                 stand-alone test of the combined unit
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

# exhaustive sweep: no tracer and no waves (the trace would be hundreds of MB)
full: $(SIM)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -DFULL_SWEEP $(LDFLAGS) -o $(BUILD)/hw_combined_full.elf $(LIBSRC) sw/hw_combined.c -lgcc
	$(OBJCOPY) -O binary $(BUILD)/hw_combined_full.elf $(BUILD)/hw_combined_full.bin
	od -An -v -t x4 -w4 $(BUILD)/hw_combined_full.bin | tr -d ' ' > $(BUILD)/hw_combined_full.hex
	$(SIM) +hex=$(BUILD)/hw_combined_full.hex +max_cycles=200000000

unit:
	scripts/run_unit_tb.sh

clean:
	rm -rf $(BUILD)

.PHONY: all run test full unit clean
