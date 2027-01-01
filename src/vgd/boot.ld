ENTRY(_start)
SECTIONS {
    . = 0x8cff0000;
    .text : { KEEP(*(.start)) *(.cfg) *(.index) . = ALIGN(16); _leave_start = .; KEEP(*(.leave)) ASSERT(. - _leave_start <= 0x200, "the exit code is too big"); *(.text .text.* .rodata .rodata.*) *(.data .data.*) . = ALIGN(4); }
    .bss : { *(.bss .bss.* COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
