ENTRY(_start)
SECTIONS {
    . = 0x8c001000;
    .text : {
        KEEP(*(.entry)) KEEP(*(.table))
        *(.text.unhide) ASSERT(. <= 0xf0, "no room before the second entry");
        . = 0xf0; KEEP(*(.entry2)) *(.text.track_at .text.g2_unlock .text.valid)
        ASSERT(. <= 0x168, "no room before the fixed entry");
        . = 0x168; KEEP(*(.entry3))
        *(.text .text.* .rodata .rodata.*) *(.data .data.*)
        . = ALIGN(4); *(.cfg)
        . = ALIGN(32);
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        _end = .;
        ASSERT(. <= 0x2b60, "the driver is too big");      /* offset: up to 0x8c003b60 */
    }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
