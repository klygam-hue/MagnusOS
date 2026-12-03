ENTRY(_start)
SECTIONS
{
    . = 0x10000;
    __text_start = .;
    .boot : { KEEP(*(.boot)) }
    ASSERT(. <= 0x10400, "BIOS entry exceeds video helper offset")
    .video16 0x10400 : { KEEP(*(.video16)) }
    ASSERT(. <= 0x11000, "VBE helper overlaps kernel text")
    .text ALIGN(4096) : { *(.text .text.*) }
    . = ALIGN(4096);
    __text_end = .;
    __ro_start = .;
    .rodata : { *(.rodata .rodata.*) }
    .got : { *(.got .got.*) }
    . = ALIGN(4096);
    __ro_end = .;
    .data ALIGN(4096) : { *(.data .data.*) }
    /* Static data and isolation*/
    . = MAX(ALIGN(4096), 0x100000);
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.*) *(COMMON)
        __bss_end = .;
    }
    __kernel_end = .;
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) }
    ASSERT(__ro_end < 0x80000, "Code and constants exceed the BIOS load area")
    ASSERT(__bss_start >= 0x100000 && __kernel_end < 0x200000, "BSS extends beyond the protected 4 KiB page range")
}

