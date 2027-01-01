! entry points at the same addresses as in the BIOS: 0x8c001000 (vector bc) and 0x8c0010f0 (vector c0)
    .section .entry,"ax"
    .align 2
    .globl _start
_start:                         ! r6: 0 = gd-rom, 1-7 = other handlers, -1 = vectors. r7: function
    mov     #-1, r1
    cmp/eq  r1, r6
    bt      1f
    mov     #8, r1
    cmp/hs  r1, r6
    bt      9f
    mov.l   vectors, r0
    shll2   r6
    mov.l   @(r0, r6), r0
    jmp     @r0
    nop
1:  tst     r7, r7
    bt      2f
    mov     r7, r0
    cmp/eq  #1, r0
    bf      9f
    mov     #7, r1              ! set handler r4 to r5, if it is free or to remove it
    cmp/hi  r1, r4
    bt      9f
    mov.l   vectors, r0
    shll2   r4
    add     r4, r0
    tst     r5, r5
    bt      3f
    mov.l   @r0, r1
    tst     r1, r1
    bf      9f
3:  mov.l   r5, @r0
    rts
    mov     #0, r0
2:  mov.l   vectors, r0         ! default handlers
    mov.l   gdc, r1
    mov.l   r1, @r0
    rts
    mov     #0, r0
9:  rts
    mov     #-1, r0
    .align 2
vectors: .long 0x8c0000c0
gdc:     .long 0x8c0010f0

    .section .entry2,"ax"
    .align 2
    mov     #16, r1
    cmp/hs  r1, r7
    bt      1f
    mov.l   table, r0
    shll2   r7
    mov.l   @(r0, r7), r0
    jmp     @r0
    nop
1:  rts
    nop
    .align 2
table: .long _functions

    ! the disc check of the BIOS (function 2 of vector e0) sets the vector c0 to this address while it uses the drive, for
    ! the calls made by the interrupts of the game: "no request", "busy"
    .section .entry3,"ax"
    .align 2
    mov     r7, r0
    tst     r0, r0
    bt/s    1f
    mov     #0, r1
    cmp/eq  #1, r0
    bt/s    1f
    mov     #4, r1
    cmp/eq  #4, r0
    bt      1f
    mov     #-1, r1
1:  rts
    mov     r1, r0
