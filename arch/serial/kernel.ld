ENTRY(_start)
PHDRS {
    code PT_LOAD FLAGS(5);
    constants PT_LOAD FLAGS(4);
    writable PT_LOAD FLAGS(6);
}
SECTIONS {
    . = LOAD_BASE;
    .text : { KEEP(*(.entry)) *(.text .text.*) } :code
    . = ALIGN(4096);
    .rodata : { *(.rodata .rodata.* .srodata .srodata.*) } :constants
    . = ALIGN(4096);
    .data : {
        PROVIDE(__global_pointer$ = . + 0x800);
        *(.data .data.* .sdata .sdata.* .got .got.*)
    } :writable
    .bss (NOLOAD) : ALIGN(4096) {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(16);
        __bss_end = .;
        . += 65536;
        __stack_top = .;
    } :writable
    /DISCARD/ : { *(.eh_frame* .ARM.exidx* .ARM.extab* .comment .note*) }
}
ASSERT(_start == LOAD_BASE, "bad entry")
ASSERT(__stack_top <= LOAD_BASE + 0x400000, "kernel exceeds 4 MiB")
