.code16
.arch i8086
.text
.set dc,0x20
.set probe,0x22
.set rect,0x28
.macro arg value
  movw $\value,%ax
  pushw %ax
.endm
.macro win ref
  .byte 0x9a
  .word 0xffff,0xb100+\ref
.endm
.macro need value, error
  cmpw $\value,%ax
  je 1f
  movw $(0x4c00+\error),%ax
  int $0x21
1:
.endm
.macro fill rop
  pushw dc
  arg 100
  arg 100
  arg 50
  arg 50
  arg \rop
  arg 0
  win 6
.endm
.macro color x,y,expected,error
  pushw probe
  arg \x
  arg \y
  win 7
  need \expected,\error
  movw %dx,%ax
  .if \expected == 0xffff
    need 0x00ff,\error
  .else
    need 0,\error
  .endif
.endm
.macro rectarg
  pushw dc
  pushw %ds
  arg rect
.endm

  arg 0
  win 0  /* USER.GetDC */
  orw %ax,%ax
  jnz 1f
  movw $0x4c01,%ax
  int $0x21
1:
  movw %ax,dc
  arg 0
  win 0
  movw %ax,probe
  fill 0x00f0  /* PATCOPY with the default white brush */
  need 1,2
  color 110,110,0xffff,3
  color 125,125,0xffff,4
  pushw dc
  arg 120
  arg 120
  arg 135
  arg 135
  win 2 /* ExcludeClipRect */
  need 3,5
  rectarg
  win 3 /* GetClipBox */
  need 3,6
  movw rect,%ax
  need 0,21
  movw rect+2,%ax
  need 0,22
  movw rect+4,%ax
  need 640,23
  movw rect+6,%ax
  need 480,24
  movw $120,rect
  movw $120,rect+2
  movw $135,rect+4
  movw $135,rect+6
  rectarg
  win 4 /* RectVisible */
  need 0,7
  movw $119,rect
  rectarg
  win 4
  need 1,8
  pushw dc
  win 5 /* SaveDC */
  need 1,9
  pushw dc
  arg 0
  arg 0
  arg 640
  arg 480
  win 2 /* fully empty clip B */
  need 1,10
  rectarg
  win 3
  need 1,11
  movw rect,%ax
  orw rect+2,%ax
  orw rect+4,%ax
  orw rect+6,%ax
  need 0,25
  call black_brush
  fill 0x00f0 /* empty clip cannot change anything */
  color 110,110,0xffff,12
  color 125,125,0xffff,13
  pushw dc
  arg -1
  win 8 /* RestoreDC */
  need 1,14
  call black_brush
  fill 0x00f0
  color 110,110,0,15
  color 125,125,0xffff,16
  /* Intersect the complex clip with half of the excluded square.
     Its bounding box changes but the exclusion still applies. */
  pushw dc
  arg 118
  arg 118
  arg 132
  arg 132
  win 11 /* IntersectClipRect */
  need 3,26
  rectarg
  win 3
  need 3,27
  movw rect,%ax
  need 118,28
  movw rect+4,%ax
  need 132,29
  pushw dc
  arg 120
  arg 120
  arg 130
  arg 130
  win 11 /* completely inside the previously excluded square */
  need 1,30
  rectarg
  win 3
  need 1,31
  arg 0
  pushw dc
  win 1 /* ReleaseDC */
  need 1,17
  arg 0
  win 0
  movw %ax,dc
  call black_brush
  fill 0x00f0
  color 125,125,0,18
  arg 0
  pushw dc
  win 1
  need 1,19
  arg 0
  pushw probe
  win 1
  need 1,20
  movw $0x4c00,%ax
  int $0x21
black_brush:
  arg 4
  win 9 /* GetStockObject(BLACK_BRUSH) */
  pushw dc
  pushw %ax
  win 10 /* SelectObject */
  ret
