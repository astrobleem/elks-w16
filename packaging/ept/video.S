/* Read-only standard BIOS video identification, for real-mode ELKS.
 * Return 2 = VGA, 1 = EGA, 0 = CGA, -1 = no known supported display.
 * The caller checks CPU protected mode before executing BIOS interrupts.
 * SPDX-License-Identifier: MIT
 */
    .code16
    .text
    .global w16_video
w16_video:
    pushw %bx
    pushw %cx
    pushw %dx
    pushw %si
    pushw %di
    pushw %bp
    pushw %ds
    pushw %es
    movw $0x1a00,%ax
    xorw %bx,%bx
    int $0x10
    cmpb $0x1a,%al
    jne 1f
    cmpb $7,%bl
    je 3f
    cmpb $8,%bl
    je 3f
    /* MCGA/other adapters aren't necessarily planar VGA; test EGA separately. */
1:  movw $0x1200,%ax
    movw $0xff10,%bx
    int $0x10
    cmpb $3,%bl
    ja 2f
    cmpb $1,%bh
    ja 2f
    movw $1,%ax
    jmp 5f
2:  int $0x11
    andw $0x0030,%ax
    cmpw $0x0010,%ax
    je 4f
    cmpw $0x0020,%ax
    je 4f
    movw $-1,%ax
    jmp 5f
3:  movw $2,%ax
    jmp 5f
4:  xorw %ax,%ax
5:  popw %es
    popw %ds
    popw %bp
    popw %di
    popw %si
    popw %dx
    popw %cx
    popw %bx
    ret
