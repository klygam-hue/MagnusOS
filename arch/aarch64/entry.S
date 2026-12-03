/* ARM64 Linux Image protocol: x0 = FDT, EL1/EL2, MMU off */
.section .boot,"ax"
.global _start
_start:
    b arm_entry
    .long 0
    .quad 0x80000
    .quad __image_end - _start
    .quad 8 /* Little-endian image. The bootloader may choose the page size. */
    .quad 0,0,0
    .long 0x644d5241
    .long 0
arm_entry:
    msr daifset, #15
    mov x21,x0
    adr x20,_start
    mrs x1,CurrentEL
    cmp x1,#8
    b.eq from_el2
    cmp x1,#4
    b.ne stopped
    mrs x2,sctlr_el1
    tbnz x2,#0,stopped
    b at_el1
from_el2:
    mrs x2,sctlr_el2
    tbnz x2,#0,stopped
    mov x2,#0x80000000
    msr hcr_el2,x2
    mov x2,#0x33ff
    msr cptr_el2,x2
    mov x2,#3
    msr cnthctl_el2,x2
    msr cntvoff_el2,xzr
    /* Initial EL1 state with MMU, caches, and FP disabled. */
    mov x2,#0x0800
    movk x2,#0x30d0,lsl #16
    msr sctlr_el1,x2
    mov x2,#0x3c5
    msr spsr_el2,x2
    adr x2,at_el1
    msr elr_el2,x2
    eret
at_el1:
    msr spsel,#1
    mov x2,#0x0800
    movk x2,#0x30d0,lsl #16
    msr sctlr_el1,x2
    isb
    adrp x1,__bss_start
    add x1,x1,:lo12:__bss_start
    adrp x2,__bss_end
    add x2,x2,:lo12:__bss_end
1:  cmp x1,x2
    b.hs 2f
    str xzr,[x1],#8
    b 1b
2:  adrp x1,stack_top
    add x1,x1,:lo12:stack_top
    mov sp,x1
    /* PIE*/
    adrp x1,__rela_start
    add x1,x1,:lo12:__rela_start
    adrp x2,__rela_end
    add x2,x2,:lo12:__rela_end
3:  cmp x1,x2
    b.hs 4f
    ldp x3,x4,[x1],#16
    ldr x5,[x1],#8
    cmp x4,#1027
    b.ne stopped
    add x3,x3,x20
    add x5,x5,x20
    str x5,[x3]
    b 3b
4:  adrp x1,arm_vectors
    add x1,x1,:lo12:arm_vectors
    msr vbar_el1,x1
    isb
    mov x0,x21
    bl arm_kernel_main
stopped:
    msr daifset,#15
5:  wfe
    b 5b
.text
.balign 2048
.global arm_vectors
arm_vectors:
.rept 16
    b arm_exception
    .balign 128
.endr
arm_exception:
    /*Dedicated exception stack*/
    adrp x4,exception_stack_top
    add x4,x4,:lo12:exception_stack_top
    mov sp,x4
    mrs x0,esr_el1
    mrs x1,elr_el1
    mrs x2,far_el1
    bl arm_exception_report
    b stopped
.section .bss,"aw",@nobits
.balign 16384
.global stack_guard,stack_top,exception_stack_top
stack_guard: .skip 16384
stack_bottom: .skip 65536
stack_top:
exception_stack: .skip 16384
exception_stack_top:
.section .note.GNU-stack,"",@progbits
