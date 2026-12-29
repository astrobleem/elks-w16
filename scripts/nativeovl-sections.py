#!/usr/bin/env python3
"""Place selected IA16 function/constant sections in a cold bank.

Preserve each function's start/end marker symbols and relocations: only the
input section namespace changes, never code bytes or relocation targets.
The native converter rejects every resident reference into the cold bank.
"""
from pathlib import Path
import re
import struct as s
import subprocess
import sys
from nativeovl_profile import read_entries

WHOLE={'metafile','linedda','shell','enumfont','enumobj'}
HELPERS={'mapping':('points',),
         'menu':('insert_menu','append_menu','modify_menu','delete_menu','close_menu_edit'),
         'dlgtmpl':('dlg_alloc','dlg_header','dlg_next'),
         'user':('message_box','run_dialog','dialog_message','dialog_slots_available',
                 'ctl_create','wep_dialog_frame','resource_dialog','dialog_bytes','private_dialog_class')}

ASSET_HELPERS={
 'bitmap':('read_bitmap','put_rle4_pixel','bitmap_bits','bitmap_flood','flood_bit',
           'flood_row_data','flood_read_row','stretch_color_row',
           'stretch_mono_colors','stretch_color_pair','stretch_pair_bitmap',
           'memory_stretch_identity','dib_wlong','dib_dimensions','dib_device_bitmap'),
 'dib':('dib_open',),
 'icon':('image_copy',),
}

def rename(path,mode=2,profile="full"):
    b=path.read_bytes()
    if b[:7]!=b'\x7fELF\x01\x01\x01' or s.unpack_from('<HH',b,16)!=(1,3):
        raise ValueError('expected IA16 ELF32 relocatable')
    off=s.unpack_from('<I',b,32)[0];esz,n,st=s.unpack_from('<HHH',b,46)
    if esz!=40 or not 0<st<n or off+n*esz>len(b):raise ValueError('bad section table')
    sections=[s.unpack_from('<10I',b,off+i*esz) for i in range(n)]
    h=sections[st];pool=b[h[4]:h[4]+h[5]]
    src=Path(__file__).resolve().parents[1]/'src'
    defs=read_entries(src/'nativeovl-entries.h',profile);dialog_defs=read_entries(src/'nativeovl-dialog-entries.h',profile)
    entry=r'^OVL_ENTRY\([A-Za-z_0-9]+, (w16_overlay_[A-Za-z_0-9]+), [0-9]+\)$'
    names=set(re.findall(entry,defs,re.M));dialogs=set(re.findall(entry,dialog_defs,re.M))
    if not dialogs:raise ValueError('dialog entry definitions missing')
    if path.stem in ('menu','dlgtmpl','user'):dialogs|=set(HELPERS[path.stem])
    else:names|=set(HELPERS.get(path.stem,()))
    if not names:raise ValueError('cold entry definitions missing')
    assets=set()
    if mode>=3:
        defs=read_entries(src/'nativeovl-asset-entries.h',profile)
        assets=set(re.findall(r'^OVL_ENTRY\([A-Za-z_0-9]+, (w16_asset_[A-Za-z_0-9]+), [0-9]+\)$',defs,re.M))
        if not assets:raise ValueError('asset entry definitions missing')
    docs=set()
    if mode==4:
        defs=read_entries(src/'nativeovl-doc-entries.h',profile)
        docs=set(re.findall(r'^OVL_(?:ENTRY|TYPED)\([A-Za-z_0-9]+, (w16_doc_[A-Za-z_0-9]+)(?:, [0-9]+)?\)$',defs,re.M))
        if not docs:raise ValueError('document entry definitions missing')
    edits=set()
    if mode==4:
        defs=read_entries(src/'nativeovl-edit-entries.h',profile)
        edits=set(re.findall(r'^OVL_(?:ENTRY|TYPED)\([A-Za-z_0-9]+, (w16_edit_[A-Za-z_0-9]+)(?:, [0-9]+)?\)$',defs,re.M))
        if not edits:raise ValueError('editor entry definitions missing')
    doc_helpers={'kernel':('profile_int','profile_string','private_ini','write_settings'),
                 'ansistr':('case30','case_string30','case_buffer30','alpha30','codepage_string'),
                 'files':('new_handle','access_mode','transfer')}
    doc_whole={'profile'};edit_whole={'editmulti','drag','windowenum','textlayout'}
    if profile=='small':edit_whole.remove('drag')
    asset_helpers=ASSET_HELPERS.get(path.stem,())
    # All callers of these DIB-only helpers are now in the asset bank
    # in Lean. Keep the ordinary Full and Small layouts unchanged.
    if profile=="lean" and path.stem=="bitmap":
        asset_helpers+=('bitmap_dib_transfer','dib_target','dib_layout')
    if profile=="small" and path.stem=="bitmap":
        omitted=('bitmap_flood','flood_bit','flood_row_data','flood_read_row',
                 'dib_wlong','dib_dimensions','dib_device_bitmap')
        asset_helpers=tuple(fn for fn in asset_helpers if fn not in omitted)
    whole=WHOLE | ({'metacore','metaenum'} if profile=='lean' else set())
    selected=[];piece={}
    for h in sections:
        name=pool[h[0]:pool.index(0,h[0])].decode()
        if name.startswith(('.nativecold.','.nativeasset.','.nativedoc.','.nativeedit.','.nativedlg.')):
            raise ValueError('already transformed input: '+str(path))
        if path.stem in whole and (name.startswith('.fartext.') or name.startswith('.farrodata.') or name in ('.fartext','.farrodata')):
            match=True
        else:
            match=any(name.startswith('.fartext.s.'+fn+'.') for fn in names|dialogs)
        asset=mode>=3 and any(name.startswith('.fartext.s.'+fn+'.') for fn in assets|set(asset_helpers))
        doc=mode==4 and (
            (path.stem in doc_whole and (name.startswith(('.fartext.','.farrodata.')) or name in ('.fartext','.farrodata'))) or
            any(name.startswith('.fartext.s.'+fn+'.') for fn in docs|set(doc_helpers.get(path.stem,()))))
        edit=mode==4 and not doc and (
            (path.stem in edit_whole and (name.startswith(('.fartext.','.farrodata.')) or name in ('.fartext','.farrodata'))) or
            any(name.startswith('.fartext.s.'+fn+'.') for fn in edits))
        if sum((bool(match),bool(asset),bool(doc),bool(edit)))>1:raise ValueError('multiply selected cold section: '+name)
        if not(match or asset or doc or edit):continue
        if h[1]!=1 or h[2]&1 or not h[2]&2:raise ValueError('unexpected cold section flags: '+name)
        dlg=mode==4 and (path.stem=='shell' or any(name.startswith('.fartext.s.'+fn+'.') for fn in dialogs))
        namespace='.nativeedit' if edit else '.nativedoc' if doc else '.nativeasset' if asset else '.nativedlg' if dlg else '.nativecold'
        if name.endswith(('!','$','&')):piece.setdefault((namespace,name[:-1]),set()).add(name[-1])
        selected.append((name,namespace))
    if any(edges!={'!','$','&'} for edges in piece.values()):raise ValueError('incomplete IA16 section markers in '+str(path))
    if not selected:return
    cmd=['ia16-elf-objcopy']
    for name,namespace in selected:
        cmd.extend(['--rename-section',name+'='+namespace+name])
    subprocess.run(cmd+[str(path)],check=True)

if __name__=='__main__':
    if len(sys.argv) not in (2,3,4):raise SystemExit('usage: nativeovl-sections.py OBJECT [2|3|4] [full|small|lean]')
    mode=int(sys.argv[2]) if len(sys.argv)>=3 else 2
    if mode not in (2,3,4):raise SystemExit('bad native bank mode')
    rename(Path(sys.argv[1]),mode,sys.argv[3] if len(sys.argv)==4 else 'full')
