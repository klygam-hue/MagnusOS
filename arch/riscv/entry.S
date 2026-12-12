/* OpenSBI entry in S-mode, one hart, a0 = hart ID, a1 = DTB, satp = 0. */
.section .entry,"ax"
.global _start
_start:
    csrci sstatus, 2
    csrw sie, zero
    .option push
    .option norelax
    la gp, __global_pointer$
    .option pop
    la sp, __stack_top
    la t0, __bss_start
    la t1, __bss_end
1:  bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:  mv a0, a1
    call serial_kernel
    j board_halt
