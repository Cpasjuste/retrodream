! boot stage: runs at the end of the RAM, started by the launcher with the interrupts disabled
    .section .start,"ax"
    .align 2
    .globl _start
_start:
    mov.l   stack, r15
    mov.l   main, r0
    jmp     @r0
    nop
    .align 2
stack:  .long 0x8cfffff0
main:   .long _boot

    .text
    .align 2
    .globl _enter, _first
_enter:                         ! last stage of the boot code of the disc, from uncached memory
    mov.l   1f, r0
    mov.l   2f, r1
    mov.l   r1, @r0             ! caches: enabled, invalidated
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    mov.l   3f, r0
    ldc     r0, gbr
    mov.l   4f, r0
    ldc     r0, dbr
    mov.l   5f, r0
    ldc     r0, vbr
    mov.l   6f, r0
    jmp     @r0
    nop
    .align 2
1:  .long 0xff00001c
2:  .long 0x0000092b
3:  .long 0x8c000000
4:  .long 0x8c000010
5:  .long 0x8c000000
_first:
6:  .long 0xac00e000

    .data
    .align 5
    .globl _drv, _drv_end
_drv: .incbin "drv.bin"
    .align 2
_drv_end:
