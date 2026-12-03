/* Kernel image entry: the GDT enables the 32-bit to 64-bit transition. */
.intel_syntax noprefix
.section .boot,"ax"
/* 32bit */
.code32
.global _start
.extern kernel_main
_start:
    cli
    cld
    /* Clear the ELF .bss section. */
    mov edi, offset __bss_start
    mov ecx, offset __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb
    /* Check CPUID and long mode support. */
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 0x200000
    push eax
    popfd
    pushfd
    pop eax
    xor eax, ecx
    test eax, 0x200000
    jz unsupported
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb unsupported
    mov eax, 0x80000001
    cpuid
    test edx, 0x20000000
    jz unsupported
    mov eax, offset pdpt
    or eax, 3
    mov dword ptr [pml4], eax
    mov eax, offset page_directory
    or eax, 3
    mov dword ptr [pdpt], eax
    xor ecx, ecx
map_pages:
    mov eax, ecx
    shl eax, 21
    or eax, 0x83
    mov dword ptr [page_directory + ecx*8], eax
    inc ecx
    cmp ecx, 512
    jne map_pages
    mov eax, cr4
    and eax, 0xfffaffff /* Disable FSGSBASE and OSXSAVE. SSE2 context is saved with FXSAVE. */
    or eax, 0x620 /* PAE, OSFXSR, OSXMMEXCPT */
    mov cr4, eax
    mov eax, offset pml4
    mov cr3, eax
    mov ecx, 0xc0000080
    rdmsr
    or eax, 0x100
    wrmsr
    mov eax, cr0
    and eax, 0xfffffffb
    or eax, 0x80000003
    mov cr0, eax
    lgdt [gdt64_ptr]
    .byte 0xea
    .long long_mode
    .word 0x08
unsupported:
    mov dword ptr [0xb8000], 0x4f364f58
    cli
1:  hlt
    jmp 1b
.code64
long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    lea rsp, [rip + stack_top]
    xor rbp, rbp
    fninit
    call kernel_main
2:  cli
    hlt
    jmp 2b
.balign 8
gdt64:
    .quad 0
    .quad 0x00af9a000000ffff
    .quad 0x00cf92000000ffff
gdt64_ptr:
    .word 23
    .long gdt64
.section .bss,"aw",@nobits
.balign 4096
pml4: .skip 4096
.global pdpt
pdpt: .skip 4096
.global page_directory
page_directory: .skip 4096
.balign 4096
.global stack_guard, stack_top
stack_guard: .skip 4096
stack_bottom: .skip 65536
stack_top:
.section .note.GNU-stack,"",@progbits
