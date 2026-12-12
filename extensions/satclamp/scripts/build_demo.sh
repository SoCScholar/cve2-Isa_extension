#!/bin/sh
# Build the FPGA demo images fpga/demo_hw.hex (uses the new instruction) and fpga/demo_sw.hex (plain C).
set -e
RISCV=${RISCV:-riscv64-unknown-elf-}
mkdir -p build
for v in hw sw; do
  D=""; [ $v = sw ] && D="-DUSE_SW"
  ${RISCV}gcc -march=rv32imc_zicsr_zifencei -mabi=ilp32 -Os -ffreestanding -nostdlib -mno-relax $D \
    -Isw/lib -T fpga/link_fpga.ld -nostartfiles -Wl,--no-warn-rwx-segments \
    -o build/demo_$v.elf sw/lib/crt0.S fpga/demo.c -lgcc
  ${RISCV}objcopy -O binary build/demo_$v.elf build/demo_$v.bin
  od -An -v -t x4 -w4 build/demo_$v.bin | tr -d ' ' > fpga/demo_$v.hex
done
