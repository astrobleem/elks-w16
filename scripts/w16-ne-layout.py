#!/usr/bin/env python3
"""Native NE layout: isolate most bitmap.o and user.o code in the third bank."""
import sys
from pathlib import Path
s=Path(sys.argv[1]).read_text();needle='\n\t.data 0x30000'
if s.count(needle)!=1:raise SystemExit('unsupported medium linker layout')
head,tail=s.split(needle)
head=head.replace('*(', '*(EXCLUDE_FILE (*bitmap.o *user.o) ')
# Keep DIB decoding in bank two. Multiline edit code and ANSI helpers
# use unused space in the existing read-only bank; no sixth segment.
partition='\n\t.fartext 0x20000'
if head.count(partition)!=1:raise SystemExit('unsupported medium far-text layout')
near,far=head.split(partition)
far=far.replace("EXCLUDE_FILE (*bitmap.o *user.o)",
                "EXCLUDE_FILE (*bitmap.o *user.o *editmulti.o *ansistr.o *clip.o)")
near=near.replace('\t\t*(EXCLUDE_FILE (*bitmap.o *user.o) ',
                  '\t\t*(EXCLUDE_FILE (*bitmap.o *user.o *ansistr.o *dib.o *caret.o *editmulti.o *clip.o) ')
# Pick only cold file/transfer calls; packed BitBlt and its local buffers
# stay in the third bank. The compiler selected far calls between sections.
cold = {
    'textlayout': ('g_GetCharWidth',),
    'bitmap': ('g_SetDIBitsToDevice', 'g_CreateDIBitmap', 'g_GetObject', 'g_StretchBlt',
               'bitmap_restoredc', 'g_GetBitmapDimension', 'g_SetBitmapDimension',
               'create_ddb', 'g_CreateBitmapIndirect', 'bitmap_text'),
    'user': ('u_DlgDirList', 'u_DlgDirSelect', 'u_GetDlgItemText',
             'u_SendDlgItemMessage', 'u_GetDlgItemInt', 'u_SetDlgItemInt',
             'window_enum_collect', 'enum_windows', 'u_EnumWindows', 'u_EnumChildWindows',
             'u_GetWindowLong', 'u_SetWindowLong'),
}
for marker,suffix in (('IA-16 segment start markers.', '!'),
                      ('Actual segment contents.', '$'),
                      ('IA-16 segment end markers.', '&')):
    comment='/* '+marker+' */'
    if far.count(comment)!=1:raise SystemExit('unsupported medium linker segment markers')
    far=far.replace(comment, comment+'\n'+''.join(
        '        *%s.o(".fartext.s.%s.*%s")\n' % (obj,name,suffix)
        for obj, names in cold.items() for name in names),1)
head=near+partition+far
print(head+'''
 .bitmap 0x30000 : {
   *bitmap.o(".fartext.*!")
   *user.o(".fartext.*!")
   *bitmap.o(.fartext .fartext$* ".fartext.*[^&]")
   *user.o(.fartext .fartext$* ".fartext.*[^&]")
   *bitmap.o(".fartext.*&")
   *user.o(".fartext.*&")
   . = ALIGN(0x10);
 }
 .sharedconst 0x50000 : {
   *editmulti.o(".fartext!*" ".fartext.*!")
   *ansistr.o(".fartext!*" ".fartext.*!")
   *clip.o(".fartext!*" ".fartext.*!")
   *(".farrodata!*" ".farrodata.*!")
   *editmulti.o(.fartext .fartext$* ".fartext.*[^&]")
   *ansistr.o(.fartext .fartext$* ".fartext.*[^&]")
   *clip.o(.fartext .fartext$* ".fartext.*[^&]")
   *(.farrodata .farrodata$* ".farrodata.*[^&]")
   *editmulti.o(".fartext&*" ".fartext.*&")
   *ansistr.o(".fartext&*" ".fartext.*&")
   *clip.o(".fartext&*" ".fartext.*&")
   *(".farrodata&*" ".farrodata.*&")
   . = ALIGN(0x10);
 }
'''+ '\n\t.data 0x40000'+tail)
print('ASSERT (SIZEOF (.sharedconst) <= 0xfff0, "W16 read-only bank exceeds ELKS limit");')
print('ASSERT (SIZEOF (.bitmap) <= 0xfff0, "W16 third code segment exceeds ELKS limit");')
