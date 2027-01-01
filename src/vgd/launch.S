    .text
    .align 2
    .globl _vgd_launch
_vgd_launch:                    ! r4: image, r5: destination, r6: words. replaces the running program
    mov     r5, r8              ! the other registers are in the bank selected by sr
    mov.l   1f, r0
    or      r5, r0
    mov     r0, r1
2:  mov.l   @r4+, r2
    mov.l   r2, @r0
    dt      r6
    bf/s    2b
    add     #4, r0
    mova    3f, r0              ! the rest runs uncached
    mov.l   1f, r2
    or      r2, r0
    jmp     @r0
    nop
    .align 2
3:  mov.l   4f, r0
    mov.l   5f, r2
    mov.l   r2, @r0             ! caches off, invalidated
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    mov.l   6f, r0
    ldc     r0, sr
    nop
    jmp     @r8
    nop
    .align 2
1:  .long 0x20000000
4:  .long 0xff00001c
5:  .long 0x00000808
6:  .long 0x700000f0
    .data
    .align 5
    .globl _vgd_boot, _vgd_boot_end
_vgd_boot: .incbin "boot.bin"
    .align 2
_vgd_boot_end:
    .align 5
    .globl _vgd_boot_cd, _vgd_boot_cd_end
_vgd_boot_cd: .incbin "cd/boot.bin"
    .align 2
_vgd_boot_cd_end:
    .align 5
    .globl _vgd_boot_chd, _vgd_boot_chd_end
_vgd_boot_chd: .incbin "chd/boot.bin"
    .align 2
_vgd_boot_chd_end:
