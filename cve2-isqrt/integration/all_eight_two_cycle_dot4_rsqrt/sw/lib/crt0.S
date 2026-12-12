/* Start-up code and trap handler.
 *
 * Vector table at 0x0 (mtvec = vectored): entry 0 = synchronous exceptions, entry 3 = software
 * IRQ, entry 7 = timer IRQ. The testbench boots the core at 0x80 (= _start, first code).
 *
 * The trap handler saves ALL registers x1..x31 to a static area (using mscratch to obtain a
 * free register), so tests may clobber any register - including sp - around a trapping or
 * interrupted instruction.
 */
    .section .vectors, "ax"
    .option norvc
    .global _vectors
_vectors:
    j trap_entry            /* 0: exceptions            */
    j trap_entry            /* 1                        */
    j trap_entry            /* 2                        */
    j trap_entry            /* 3: machine software irq */
    j trap_entry            /* 4                        */
    j trap_entry            /* 5                        */
    j trap_entry            /* 6                        */
    j trap_entry            /* 7: machine timer irq    */
    .rept 24
    j trap_entry
    .endr
    .section .text.start, "ax"
    .global _start
_start:
    la sp, __stack_top
    /* mscratch -> trap save area */
    la t0, trap_save
    csrw mscratch, t0
    /* vectored mtvec (base = 0) */
    la t0, _vectors
    ori t0, t0, 1
    csrw mtvec, t0
    /* enable performance counters (mcycle, minstret) */
    csrw mcountinhibit, zero
    /* clear .bss */
    la t0, __bss_start
    la t1, __bss_end
1:  bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:  call main
    /* main returned: a0 = exit code */
    call exit

    .global exit
exit:
    li t0, 0x10000004
    sw a0, 0(t0)
3:  j 3b

    /* ---------------------------------------------------------------- */
    .balign 4
trap_entry:
    csrrw t6, mscratch, t6      /* t6 <-> save-area pointer */
    sw x1,   4(t6)
    sw x2,   8(t6)
    sw x3,  12(t6)
    sw x4,  16(t6)
    sw x5,  20(t6)
    sw x6,  24(t6)
    sw x7,  28(t6)
    sw x8,  32(t6)
    sw x9,  36(t6)
    sw x10, 40(t6)
    sw x11, 44(t6)
    sw x12, 48(t6)
    sw x13, 52(t6)
    sw x14, 56(t6)
    sw x15, 60(t6)
    sw x16, 64(t6)
    sw x17, 68(t6)
    sw x18, 72(t6)
    sw x19, 76(t6)
    sw x20, 80(t6)
    sw x21, 84(t6)
    sw x22, 88(t6)
    sw x23, 92(t6)
    sw x24, 96(t6)
    sw x25, 100(t6)
    sw x26, 104(t6)
    sw x27, 108(t6)
    sw x28, 112(t6)
    sw x29, 116(t6)
    sw x30, 120(t6)
    csrrw t0, mscratch, t6      /* t0 = original t6, mscratch = pointer again */
    sw t0, 124(t6)
    la sp, trap_stack_top       /* private stack for the C handler */
    csrr a0, mcause
    csrr a1, mepc
    csrr a2, mtval
    call trap_handler           /* returns new mepc in a0 */
    csrw mepc, a0
    la t6, trap_save
    lw x1,   4(t6)
    lw x2,   8(t6)
    lw x3,  12(t6)
    lw x4,  16(t6)
    lw x5,  20(t6)
    lw x6,  24(t6)
    lw x7,  28(t6)
    lw x8,  32(t6)
    lw x9,  36(t6)
    lw x10, 40(t6)
    lw x11, 44(t6)
    lw x12, 48(t6)
    lw x13, 52(t6)
    lw x14, 56(t6)
    lw x15, 60(t6)
    lw x16, 64(t6)
    lw x17, 68(t6)
    lw x18, 72(t6)
    lw x19, 76(t6)
    lw x20, 80(t6)
    lw x21, 84(t6)
    lw x22, 88(t6)
    lw x23, 92(t6)
    lw x24, 96(t6)
    lw x25, 100(t6)
    lw x26, 104(t6)
    lw x27, 108(t6)
    lw x28, 112(t6)
    lw x29, 116(t6)
    lw x30, 120(t6)
    lw x31, 124(t6)
    mret

    .section .bss
    .balign 16
trap_save:  .space 128
    .balign 16
trap_stack: .space 1024
trap_stack_top:
