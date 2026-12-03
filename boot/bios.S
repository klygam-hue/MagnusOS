/* BIOS boot sector: load the kernel and gather the memory map. */
.intel_syntax noprefix
.code16
.section .text
.global _boot
_boot:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7c00
    sti
    cld
    mov [drive], dl
    mov ax, 3
    int 0x10
    /* Use the INT 13h extensions for LBA addressing. */
    mov ah, 0x41
    mov bx, 0x55aa
    int 0x13
    jc disk_error
    cmp bx, 0xaa55
    jne disk_error
    test cx, 1
    jz disk_error
    mov word ptr [remaining], KERNEL_SECTORS
read_sector:
    mov si, offset dap
    mov dl, [drive]
    mov ah, 0x42
    int 0x13
    jc disk_error
    add word ptr [dap + 6], 0x20
    add dword ptr [dap + 8], 1
    dec word ptr [remaining]
    jnz read_sector
    /* Use a linear VBE framebuffer when the BIOS offers a compatible mode. */
#ifdef MAGNUS_HYPERV
    /* Use the VGA text console on Hyper-V Generation 1. */
    mov dword ptr [0x6000], 0
#else
    .byte 0x9a
    .word 0x0400,0x1000
#endif
    /* Store up to 64 E820 entries at 0x5000. */
    xor ebx, ebx
    mov di, 0x5004
    mov dword ptr [0x5000], 0
e820_next:
    mov eax, 0xe820
    mov edx, 0x534d4150
    mov ecx, 24
    mov dword ptr es:[di + 20], 1
    int 0x15
    jc e820_done
    cmp eax, 0x534d4150
    jne e820_done
    cmp ecx, 20
    jb e820_done
    inc dword ptr [0x5000]
    add di, 24
    cmp dword ptr [0x5000], 64
    jae e820_done
    test ebx, ebx
    jnz e820_next
e820_done:
    xor ax, ax
    mov ds, ax
    mov es, ax
    cli
    in al, 0x92
    or al, 2
    and al, 0xfe
    out 0x92, al
    lgdt [gdt_ptr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    .byte 0x66, 0xea
    .long protected_mode
    .word 0x08
disk_error:
    mov si, offset error_text
print_error:
    lodsb
    test al, al
    jz stop
    mov ah, 0x0e
    int 0x10
    jmp print_error
stop:
    cli
    hlt
    jmp stop
.balign 8
gdt:
    .quad 0
    .quad 0x00cf9a000000ffff
    .quad 0x00cf92000000ffff
gdt_ptr:
    .word 23
    .long gdt
drive: .byte 0
remaining: .word 0
.balign 4
dap:
    .byte 16, 0
    .word 1, 0, 0x1000
    .quad 1
error_text: .asciz "MagnusOS: BIOS disk read failed"
.code32
protected_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov esp, 0x90000
    mov eax, 0x10000
    jmp eax
/* Active raw-data partition. Sectors 1 through 32767 are part of the image. */
.org 446
.byte 0x80, 0, 2, 0, 0xda, 0xfe, 0xff, 0xff
.long 1, 32767
.skip 48
.word 0xaa55
