// C part of the trap handler (called from crt0.S with all registers saved).
#include "soc.h"

volatile uint32_t trap_count;      // synchronous exceptions seen
volatile uint32_t last_mcause;
volatile uint32_t last_mepc;
volatile uint32_t last_mtval;
volatile uint32_t irq_count;       // interrupts seen
volatile uint32_t irq_mepc;        // mepc at the last interrupt
volatile int      expect_illegal;  // 1: an illegal-instruction trap is expected, skip the 4-byte insn

// Returns the mepc to resume at.
uint32_t trap_handler(uint32_t mcause, uint32_t mepc, uint32_t mtval) {
  if (mcause & 0x80000000u) {      // interrupt: acknowledge at the testbench, resume same insn
    irq_count++;
    irq_mepc = mepc;
    return mepc;
  }
  trap_count++;
  last_mcause = mcause;
  last_mepc   = mepc;
  last_mtval  = mtval;
  if (mcause == 2 && expect_illegal) return mepc + 4;
  if (mcause == 2) printf("\nFATAL: illegal instruction at pc=0x%08x (insn 0x%08x)\n", mepc, mtval);
  else             printf("\nFATAL: exception mcause=%u at pc=0x%08x mtval=0x%08x\n", mcause, mepc, mtval);
  exit(1);
}
