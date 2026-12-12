/* Raspberry Pi 2 firmware entry in 32-bit ARM state with MMU off. */
.syntax unified
.arm
.section .entry,"ax"
.global _start
_start:
    cpsid if
    mrc p15, 0, r0, c0, c0, 5
    tst r0, #3
    bne board_halt
    ldr sp, =__stack_top
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    mov r3, #0
1:  cmp r0, r1
    strlo r3, [r0], #4
    blo 1b
    mov r0, r2
    bl serial_kernel
    b board_halt
