/* Win16 guest: real RegisterClass/CreateWindow/WM_PAINT, not mocked USER.
 * validate_rect_ne.py converts tagged calls into normal NE USER relocations. */
.code16
.arch i8086
.text
.global _start
.macro imm value
 movw $\value,%ax
 pushw %ax
.endm
.macro addr value
 pushw %ds
 imm \value
.endm
.macro user ordinal
 .byte 0x9a
 .word 0xffff,\ordinal
.endm

_start:
 movw %cs,%ax
 movw %ax,wc+4
 movw %ds,%ax
 movw %ax,wc+10
 movw %ax,wc+24
 addr wc
 user 57                          /* RegisterClass */
 orw %ax,%ax
 jz setup_error

 addr cls
 addr title
 imm 0x00c8
 imm 0
 imm 36
 imm 30
 imm 120
 imm 100
 imm 0
 imm 0
 pushw %ds
 imm 0
 imm 0
 user 41                          /* CreateWindow */
 orw %ax,%ax
 jz setup_error
 movw %ax,hwnd
 pushw %ax
 imm 1
 user 42                          /* ShowWindow */

 /* Clear the whole pending update; call WM_PAINT only through UpdateWindow. */
 pushw hwnd
 imm 0
 imm 0
 user 127
 testw %ax,%ax
 jz whole_error
 pushw hwnd
 user 124
 cmpw $0,count
 jne whole_error

 /* Restore a known dirty rectangle and validate its top six rows. */
 pushw hwnd
 addr dirty
 imm 1
 user 125
 pushw hwnd
 addr top_strip
 user 127
 testw %ax,%ax
 jz strip_error
 pushw hwnd
 user 124
 cmpw $1,count
 jne strip_error
 cmpw $4,ps+4
 jne strip_error
 cmpw $12,ps+6
 jne strip_error
 cmpw $34,ps+8
 jne strip_error
 cmpw $26,ps+10
 jne strip_error

 /* Prove a hole is rejected atomically rather than losing needed painting. */
 pushw hwnd
 addr dirty
 imm 1
 user 125
 pushw hwnd
 addr hole
 user 127
 testw %ax,%ax
 jnz hole_error
 pushw hwnd
 user 124
 cmpw $2,count
 jne hole_error
 cmpw $4,ps+4
 jne hole_error
 cmpw $6,ps+6
 jne hole_error
 cmpw $34,ps+8
 jne hole_error
 cmpw $26,ps+10
 jne hole_error

 pushw hwnd
 user 53                          /* DestroyWindow */
 movw $0x4c00,%ax
 int $0x21

setup_error:
 movw $0x4c31,%ax
 int $0x21
whole_error:
 movw $0x4c32,%ax
 int $0x21
strip_error:
 movw $0x4c33,%ax
 int $0x21
hole_error:
 movw $0x4c34,%ax
 int $0x21

wndproc:
 pushw %bp
 movw %sp,%bp
 cmpw $15,12(%bp)                   /* WM_PAINT */
 jne finish
 incw count
 pushw 14(%bp)
 addr ps
 user 39                           /* BeginPaint */
 pushw 14(%bp)
 addr ps
 user 40                           /* EndPaint */
finish:
 xorw %ax,%ax
 xorw %dx,%dx
 popw %bp
 lret $10

.data
.zero 16                           /* Win16 instance words */
hwnd: .word 0
count: .word 0
wc: .word 0,wndproc,0,0,0,0,0,0,6,0,0,cls,0
ps: .zero 32
dirty: .word 4,6,34,26
top_strip: .word 4,6,34,12
hole: .word 12,9,22,17
cls: .asciz "ValRect"
title: .asciz "ValidateRect native probe"
