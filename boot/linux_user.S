.intel_syntax noprefix
.text
.global lx_x86_switch,lx_x86_reset_fp,lx_x86_leave,lx_x86_syscall_entry
lx_x86_switch:
    pushfq
    cli
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rip+saved_kernel_rsp],rsp
    mov [rip+user_cr3],rdi
    mov cr3,rdi
    /* RSI points to the saved frame in supervisor memory. */
    mov rsp,rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp,16
    iretq
lx_x86_reset_fp:
    fninit
    .rept 8
    fldz
    .endr
    fninit
    ldmxcsr [rip+initial_mxcsr]
    pxor xmm0,xmm0
    pxor xmm1,xmm1
    pxor xmm2,xmm2
    pxor xmm3,xmm3
    pxor xmm4,xmm4
    pxor xmm5,xmm5
    pxor xmm6,xmm6
    pxor xmm7,xmm7
    pxor xmm8,xmm8
    pxor xmm9,xmm9
    pxor xmm10,xmm10
    pxor xmm11,xmm11
    pxor xmm12,xmm12
    pxor xmm13,xmm13
    pxor xmm14,xmm14
    pxor xmm15,xmm15
    ret
lx_x86_syscall_entry:
    mov [rip+saved_user_rsp],rsp
    mov rsp,[rip+lx_trap_top]
    sub rsp,16
    push qword ptr [rip+saved_user_rsp]
    push r11
    push rcx
    push rax
    push rbx
    push rcx
    push rdx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rax,[rip+lx_kernel_cr3]
    mov cr3,rax
    cld
    mov rdi,rsp
    sti
    call lx_x86_dispatch
    cli
    /*The return frame contains only the RIP, RFLAGS, and RSP saved by the CPU. */
    mov rax,[rsp+120]
    mov rcx,[rsp+128]
    mov rdx,[rsp+136]
    mov [rsp+120],rax
    mov qword ptr [rsp+128],0x1b
    mov [rsp+136],rcx
    mov [rsp+144],rdx
    mov qword ptr [rsp+152],0x23
    mov rax,[rip+user_cr3]
    mov cr3,rax
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq
lx_x86_leave:
    cli
    mov eax,edi
    mov rcx,[rip+lx_kernel_cr3]
    mov cr3,rcx
    mov rsp,[rip+saved_kernel_rsp]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    popfq
    ret
.bss
.balign 8
.global lx_kernel_cr3,lx_trap_top
lx_kernel_cr3: .quad 0
lx_trap_top: .quad 0
saved_kernel_rsp: .quad 0
saved_user_rsp: .quad 0
user_cr3: .quad 0
.section .rodata
initial_mxcsr: .long 0x1f80
.section .note.GNU-stack,"",@progbits
