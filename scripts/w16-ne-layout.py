#!/usr/bin/env python3
"""Native NE layout: isolate most bitmap.o and user.o code in the third bank."""
import sys
from pathlib import Path
s=Path(sys.argv[1]).read_text();needle='\n\t.data 0x30000'
if s.count(needle)!=1:raise SystemExit('unsupported medium linker layout')
head,tail=s.split(needle)
head=head.replace('*(', '*(EXCLUDE_FILE (*bitmap.o *user.o) ')
partition='\n\t.fartext 0x20000'
if head.count(partition)!=1:raise SystemExit('unsupported medium far-text layout')
near,far=head.split(partition)
groups=('editmulti','profile','resource','clip','bitmap_assets','fontquery','keyscan','justify','gdi')
def exclusion(objs): return 'EXCLUDE_FILE ('+' '.join('*'+o+'.o' for o in objs)+')'
far=far.replace(exclusion(('bitmap','user')),exclusion(('bitmap','user')+groups))
near=near.replace('\t\t*('+exclusion(('bitmap','user'))+' ','\t\t*('+exclusion(('bitmap','user','ansistr','dib','metafile','windowenum','localheap')+groups)+' ')
cold={
'bitmap':('g_SetDIBitsToDevice','g_CreateDIBitmap','g_GetObject','bitmap_text','bitmap_justification','bitmap_current_position'),
'user':('u_IsWindow','u_IsWindowVisible','u_IsChild','u_IsWindowEnabled','u_GetWindow','u_GetWindowLong','u_GetWindowRect','u_GetParent','u_GetWindowText','u_GetWindowTextLength','u_GetActiveWindow','u_IsIconic','u_IsZoomed','u_GetDlgItem','u_GetDlgItemInt','u_GetDlgItemText','frame_press','dialog_bytes','u_DialogBoxIndirect','scroll_window','scroll_redraw','scroll_word','u_SetScrollRange','u_SetScrollPos','u_GetScrollPos','u_GetScrollRange')}
for marker,suffix in (('IA-16 segment start markers.','!'),('Actual segment contents.','$'),('IA-16 segment end markers.','&')):
    comment='/* '+marker+' */'
    if far.count(comment)!=1 or near.count(comment)!=1:raise SystemExit('unsupported medium linker segment markers')
    near=near.replace(comment,comment+'\n'+''.join('        *bitmap.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in ('g_CreateBitmapIndirect','g_GetBitmapDimension','bitmap_rect_visible','bitmap_get_brushorg','bitmap_get_textalign','bitmap_focus_edge','bitmap_focus_rect','bitmap_opaque_rect','memory_stretch_identity','g_StretchBlt'))+'        *metafile.o(".fartext.s.g_PlayMetaFile.*%s")\n'%suffix,1)
    near=near.replace(comment,comment+'\n'+''.join('        *menu.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
        ('popup_index','menu_popup_handle','menu_of','menu_descendant','menu_position','close_menu_edit','insert_menu','append_menu','delete_menu','u_InsertMenu','u_DeleteMenu')),1)
    near=near.replace(comment,comment+'\n'+''.join('        *clip.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
        ('region_poly_bands','g_CreatePolygonRgn')),1)
    near=near.replace(comment,comment+'\n        *bitmap.o(".fartext.s.memory_copy_region.*%s")\n'%suffix,1)
    # Present only in the opt-in compact export build; default layout unchanged.
    near=near.replace(comment,comment+'\n        *ne.o(".fartext.s.collect_exports.*%s")\n'%suffix,1)
    far=far.replace(comment,comment+'\n'+''.join('        *%s.o(".fartext.s.%s.*%s")\n'%(obj,n,suffix) for obj,names in cold.items() for n in names),1)
head=near+partition+far
before=head+"""
 .bitmap 0x30000 : {
   *bitmap.o(".fartext.*!")
   *user.o(".fartext.*!")
   *bitmap.o(.fartext .fartext$* ".fartext.*[^&]")
   *user.o(.fartext .fartext$* ".fartext.*[^&]")
   *bitmap.o(".fartext.*&")
   *user.o(".fartext.*&")
   . = ALIGN(0x10);
 }
"""
shared=' .sharedconst 0x50000 : {\n'
for o in groups: shared+='   *%s.o(".fartext!*" ".fartext.*!")\n'%o
shared+='   *(".farrodata!*" ".farrodata.*!")\n'
for o in groups: shared+='   *%s.o(.fartext .fartext$* ".fartext.*[^&]")\n'%o
shared+='   *(.farrodata .farrodata$* ".farrodata.*[^&]")\n'
for o in groups: shared+='   *%s.o(".fartext&*" ".fartext.*&")\n'%o
shared+='   *(".farrodata&*" ".farrodata.*&")\n   . = ALIGN(0x10);\n }\n'
anchor='\n\t.rel.dyn :'
if tail.count(anchor)!=1:raise SystemExit('unexpected relocation section')
print(before+'\n\t.data 0x40000'+tail.replace(anchor,'\n'+shared+anchor,1))
print('ASSERT (SIZEOF (.sharedconst) <= 0xfff0, "W16 read-only bank exceeds ELKS limit");')
print('ASSERT (SIZEOF (.bitmap) <= 0xfff0, "W16 third code segment exceeds ELKS limit");')
