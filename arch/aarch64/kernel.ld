ENTRY(_start)
SECTIONS
{
    . = 0;
    __text_start = .;
    .boot : { KEEP(*(.boot)) }
    .text : { *(.text .text.*) }
    . = ALIGN(16384); __text_end = .;
    __ro_start = .;
    .rodata : { *(.rodata .rodata.*) }
    /* Relocate constant pointers before enabling the MMU, then mark the pages read-only. */
    .relro : { *(.data.rel.ro .data.rel.ro.*) *(.got .got.*) }
    .rela.dyn : { __rela_start = .; *(.rela.dyn) __rela_end = .; }
    .dynsym : { *(.dynsym) }
    .dynstr : { *(.dynstr) }
    .hash : { *(.hash) }
    .gnu.hash : { *(.gnu.hash) }
    . = ALIGN(16384); __ro_end = .;
    __data_start = .;
    .data : { *(.data .data.*) }
    .dynamic : { *(.dynamic) }
    . = ALIGN(16384);
    .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(16); __bss_end = .; }
    . = ALIGN(16384); __image_end = .;
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) }
    ASSERT(__image_end < 0x1000000, "ARM64 kernel exceeds 16 MiB")
}
