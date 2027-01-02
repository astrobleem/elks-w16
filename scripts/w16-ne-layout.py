#!/usr/bin/env python3
"""Native NE layout: isolate most bitmap.o and user.o code in the third bank."""
import sys
from pathlib import Path
mode=int(sys.argv[2]) if len(sys.argv)>2 else 0
if mode not in (0,1,2,3,4):raise SystemExit('unsupported native overlay mode')
overlay=mode!=0
s=Path(sys.argv[1]).read_text();needle='\n\t.data 0x30000'
if s.count(needle)!=1:raise SystemExit('unsupported medium linker layout')
head,tail=s.split(needle)
head=head.replace('*(', '*(EXCLUDE_FILE (*bitmap.o *user.o) ')
partition='\n\t.fartext 0x20000'
if head.count(partition)!=1:raise SystemExit('unsupported medium far-text layout')
near,far=head.split(partition)
groups=('editmulti','profile','resource','clip','bitmap_assets','fontquery','keyscan','justify','gdi','metacore','metarec','metaenum')
# Full mode 0 keeps every API resident. Place the small font enumeration
# module with the font query code in the existing read-only/code bank.
if mode==0: groups+=('enumfont',)
def exclusion(objs): return 'EXCLUDE_FILE ('+' '.join('*'+o+'.o' for o in objs)+')'
audio0=('soundext',) if mode==0 else ()
far=far.replace(exclusion(('bitmap','user')),exclusion(('bitmap','user')+groups+audio0+(('metafile',) if overlay else ())))
near=near.replace('\t\t*('+exclusion(('bitmap','user'))+' ','\t\t*('+exclusion(('bitmap','user','ansistr','dib','metafile','windowenum','localheap')+groups+audio0)+' ')
cold={
'bitmap':('g_SetDIBitsToDevice','g_CreateDIBitmap','g_GetObject','bitmap_text','bitmap_justification','bitmap_current_position'),
'user':('u_IsWindow','u_IsWindowVisible','u_IsChild','u_IsWindowEnabled','u_GetWindow','u_GetWindowLong','u_GetWindowRect','u_GetParent','u_SetParent','u_GetNextDlgGroupItem','u_GetWindowText','u_GetWindowTextLength','u_GetActiveWindow','u_IsIconic','u_IsZoomed','u_GetDlgItem','u_GetDlgItemInt','u_GetDlgItemText','frame_press','dialog_bytes','u_DialogBoxIndirect','scroll_window','scroll_redraw','scroll_word','u_SetScrollRange','u_SetScrollPos','u_GetScrollPos','u_GetScrollRange')}
# The modal open handoff is cold UI code; mode 0 has no document
# overlay to free space in the third bank. Keep other profiles unchanged.
if mode==0:
    cold['user']=tuple(n for n in cold['user'] if n!='u_GetWindowLong')
    cold['user']+=('modal_edit_handoff','char_before_input','u_EndDialog','u_DlgDirList')
    cold['user']+=('window_dc','u_GetDC','u_ReleaseDC','u_BeginPaint','u_EndPaint')
    # All resident in mode 0: keep the mapped-copy additions inside the
    # existing legal third code bank by moving two ordinary bitmap helpers.
    cold['bitmap']+=('bitmap_nearest','g_CreateCompatibleBitmap')
bitmap_menu_helpers=('bitmap_menu_size','bitmap_menu_draw') if mode==0 else ()
for marker,suffix in (('IA-16 segment start markers.','!'),('Actual segment contents.','$'),('IA-16 segment end markers.','&')):
    comment='/* '+marker+' */'
    if far.count(comment)!=1 or near.count(comment)!=1:raise SystemExit('unsupported medium linker segment markers')
    near=near.replace(comment,comment+'\n'+''.join('        *bitmap.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in ('g_CreateBitmapIndirect','g_GetBitmapDimension','bitmap_rect_visible','bitmap_get_brushorg','bitmap_get_textalign','bitmap_focus_edge','bitmap_focus_rect','bitmap_opaque_rect','memory_stretch_identity','g_StretchBlt','display_scaled_copy','display_scale_rows','stretch_index')+bitmap_menu_helpers)+'        *metafile.o(".fartext.s.g_PlayMetaFile.*%s")\n'%suffix,1)
    near=near.replace(comment,comment+'\n'+''.join('        *menu.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
        ('popup_index','menu_popup_handle','menu_of','menu_descendant','menu_position','close_menu_edit','insert_menu','append_menu','delete_menu','u_InsertMenu','u_DeleteMenu')),1)
    near=near.replace(comment,comment+'\n'+''.join('        *clip.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
        ('region_poly_bands','g_CreatePolygonRgn')),1)
    near=near.replace(comment,comment+'\n        *bitmap.o(".fartext.s.memory_copy_region.*%s")\n'%suffix,1)
    if mode==0:
        # Audio frames are resident; place the larger typed parser in the
        # existing shared read-only/code bank and the tiny lifecycle and
        # name helpers in the first bank. Keep all Full0 APIs resident.
        near=near.replace(comment,comment+'\n'+''.join('        *soundext.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
            ('x_SoundAcquire','x_SoundRelease','w16_sound_shutdown'))+
            '        *kernel.o(".fartext.s.is_builtin_module.*%s")\n'%suffix,1)
        # The ordinary directory resolver grew to validate path kind;
        # retain every existing group limit by placing this one helper
        # in the first resident bank (no overlay or handler changes).
        near=near.replace(comment,comment+'\n        *user.o(".fartext.s.list_directory.*%s")\n'%suffix,1)
        # Filtered PeekMessage adds resident queue/timer helpers. In mode 0
        # keep them in the first ordinary code bank, not the already full third.
        near=near.replace(comment,comment+'\n'+''.join('        *user.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in ('peek_match','peek_filtered')),1)
        # The expanded window data query fits in the first resident bank.
        near=near.replace(comment,comment+'\n        *user.o(".fartext.s.u_GetWindowLong.*%s")\n'%suffix,1)
        # The combined class/window-data contract adds resident class
        # helpers. Keep the unchanged group limits with all three class
        # query functions in the first resident bank only in mode zero.
        near=near.replace(comment,comment+'\n'+''.join('        *user.o(".fartext.s.%s.*%s")\n'%(n,suffix) for n in
            ('owned_class','class_extra_word','u_GetClassWord')),1)
    # Present only in the opt-in compact export build; default layout unchanged.
    near=near.replace(comment,comment+'\n        *ne.o(".fartext.s.collect_exports.*%s")\n'%suffix,1)
    far=far.replace(comment,comment+'\n'+''.join('        *%s.o(".fartext.s.%s.*%s")\n'%(obj,n,suffix) for obj,names in cold.items() for n in names),1)
if overlay:
    near='\n'.join(line for line in near.split('\n') if '*metafile.o(".fartext.s.g_PlayMetaFile.' not in line)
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
for o in groups+audio0: shared+='   *%s.o(".fartext!*" ".fartext.*!")\n'%o
shared+='   *(".farrodata!*" ".farrodata.*!")\n'
for o in groups+audio0: shared+='   *%s.o(.fartext .fartext$* ".fartext.*[^&]")\n'%o
shared+='   *(.farrodata .farrodata$* ".farrodata.*[^&]")\n'
for o in groups+audio0: shared+='   *%s.o(".fartext&*" ".fartext.*&")\n'%o
shared+='   *(".farrodata&*" ".farrodata.*&")\n   . = ALIGN(0x10);\n }\n'
if mode==1:
    shared=shared.replace('*(".farrodata', '*(EXCLUDE_FILE (*metafile.o) ".farrodata').replace('*(.farrodata', '*(EXCLUDE_FILE (*metafile.o) .farrodata')
    shared+="""
 .nativeovl 0x60000 : {
   KEEP(*metafile.o(".fartext!*" ".fartext.*!"))
   KEEP(*metafile.o(.fartext .fartext$* ".fartext.*[^&]"))
   KEEP(*metafile.o(".fartext&*" ".fartext.*&"))
   KEEP(*metafile.o(".farrodata!*" ".farrodata.*!"))
   KEEP(*metafile.o(.farrodata .farrodata$* ".farrodata.*[^&]"))
   KEEP(*metafile.o(".farrodata&*" ".farrodata.*&"))
   . = ALIGN(0x10);
 }
"""
if mode in (2,3,4):
    # The compiler's original section marker symbols and fixups survive the
    # optional input-section namespace change; normal wildcards cannot claim
    # these cold sections. The ordinary linker address order is unchanged.
    shared+="""
 .nativeovl 0x60000 : {
   KEEP(*(".nativecold.*!"))
   KEEP(*(".nativecold.*$" ".nativecold.*[^&]"))
   KEEP(*(".nativecold.*&"))
   . = ALIGN(0x10);
 }
"""

if mode>=3:
    shared+="""
 .nativeasset 0x70000 : {
   KEEP(*(".nativeasset.*!"))
   KEEP(*(".nativeasset.*$" ".nativeasset.*[^&]"))
   KEEP(*(".nativeasset.*&"))
   . = ALIGN(0x10);
 }
"""

if mode==4:
    shared+="""
 .nativedoc 0x80000 : {
   KEEP(*(".nativedoc.*!"))
   KEEP(*(".nativedoc.*$" ".nativedoc.*[^&]"))
   KEEP(*(".nativedoc.*&"))
   . = ALIGN(0x10);
 }
 .nativeedit 0x90000 : {
   KEEP(*(".nativeedit.*!"))
   KEEP(*(".nativeedit.*$" ".nativeedit.*[^&]"))
   KEEP(*(".nativeedit.*&"))
   . = ALIGN(0x10);
 }
 .nativedlg 0xa0000 : {
   KEEP(*(".nativedlg.*!"))
   KEEP(*(".nativedlg.*$" ".nativedlg.*[^&]"))
   KEEP(*(".nativedlg.*&"))
   . = ALIGN(0x10);
 }
"""
anchor='\n\t.rel.dyn :'
if tail.count(anchor)!=1:raise SystemExit('unexpected relocation section')
print(before+'\n\t.data 0x40000'+tail.replace(anchor,'\n'+shared+anchor,1))
print('ASSERT (SIZEOF (.sharedconst) <= 0xfff0, "W16 read-only bank exceeds ELKS limit");')
print('ASSERT (SIZEOF (.bitmap) <= 0xfff0, "W16 third code segment exceeds ELKS limit");')

if overlay: print('ASSERT (SIZEOF (.nativeovl) <= 0xfff0, "W16 native overlay exceeds ELKS limit");')

if mode>=3: print('ASSERT (SIZEOF (.nativeasset) <= 0xfff0, "W16 native asset overlay exceeds ELKS limit");')

if mode==4: print('ASSERT (SIZEOF (.nativedoc) <= 0xfff0, "W16 native document overlay exceeds ELKS limit");')

if mode==4: print('ASSERT (SIZEOF (.nativeedit) <= 0xfff0, "W16 native editor overlay exceeds ELKS limit");')

if mode==4: print('ASSERT (SIZEOF (.nativedlg) <= 0xfff0, "W16 native dialog overlay exceeds ELKS limit");')
