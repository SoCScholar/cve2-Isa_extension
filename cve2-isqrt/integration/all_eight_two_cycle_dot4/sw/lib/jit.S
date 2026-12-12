/* Helper to run a small instruction sequence that C code has written into RAM.
 * jit_run(buf): executes the code at buf with arbitrary register usage (it may clobber any
 * register, incl. ra and sp). The sequence must end with "jal x0, jit_return" and leave its result
 * in a0. All callee-saved registers, ra, sp, gp and tp are restored.
 */
    .section .text
    .global jit_run
    .global jit_return
jit_run:
    fence.i                     /* instruction memory was just written: flush the prefetcher */
    la t0, jit_save
    sw ra,  0(t0)
    sw sp,  4(t0)
    sw gp,  8(t0)
    sw tp, 12(t0)
    sw s0, 16(t0)
    sw s1, 20(t0)
    sw s2, 24(t0)
    sw s3, 28(t0)
    sw s4, 32(t0)
    sw s5, 36(t0)
    sw s6, 40(t0)
    sw s7, 44(t0)
    sw s8, 48(t0)
    sw s9, 52(t0)
    sw s10, 56(t0)
    sw s11, 60(t0)
    jr a0
jit_return:
    la t0, jit_save
    lw ra,  0(t0)
    lw sp,  4(t0)
    lw gp,  8(t0)
    lw tp, 12(t0)
    lw s0, 16(t0)
    lw s1, 20(t0)
    lw s2, 24(t0)
    lw s3, 28(t0)
    lw s4, 32(t0)
    lw s5, 36(t0)
    lw s6, 40(t0)
    lw s7, 44(t0)
    lw s8, 48(t0)
    lw s9, 52(t0)
    lw s10, 56(t0)
    lw s11, 60(t0)
    ret

    .section .bss
    .balign 16
jit_save: .space 64
