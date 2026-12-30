#!/usr/bin/env python3
"""Convert the linked W16 ELF layout to fixed native ELKS OS/2 NE."""
import struct as s,sys,zlib
from pathlib import Path
from nativeovl_profile import read_entries
profile=sys.argv[4] if len(sys.argv)>4 else "full"
def need(ok,msg):
 if not ok:raise SystemExit(msg)
b=Path(sys.argv[1]).read_bytes();need(b[:7]==b'\x7fELF\x01\x01\x01','not ELF32 little endian')
need(s.unpack_from('<HH',b,16)==(2,3),'expected linked i386 ELF')
entry=s.unpack_from('<I',b,24)[0];off=s.unpack_from('<I',b,32)[0];esz,n,strings=s.unpack_from('<HHH',b,46);need(esz==40,'bad section table')
sections=[s.unpack_from('<10I',b,off+i*40) for i in range(n)];strh=sections[strings];names=b[strh[4]:strh[4]+strh[5]]
def name(h):return names[h[0]:names.index(0,h[0])].decode()
def contents(h):
 need(h[4]+h[5]<=len(b),'section exceeds ELF file')
 return bytes(h[5]) if h[1]==8 else b[h[4]:h[4]+h[5]]
sec={name(h):h for h in sections};required={'.text','.fartext','.bitmap','.data','.bss','.rel.dyn'};allowed=required|{'.sharedconst','.nativeovl','.nativeasset','.nativedoc','.nativeedit','.nativedlg'}
for h in sections:
 need(not(h[2]&2 and h[5]) or name(h) in allowed,'unhandled allocated section '+name(h))
for nm in required:need(sum(name(h)==nm for h in sections)==1,'missing or duplicate '+nm)
need(sum(name(h)=='.sharedconst' for h in sections)<=1,'duplicate shared constant section')
need(all(sum(name(h)==nm for h in sections)<=1 for nm in ('.nativeovl','.nativeasset','.nativedoc','.nativeedit','.nativedlg')),'duplicate native cold section')
for h in sections:need(h[1] not in (4,9) or not h[5] or name(h)=='.rel.dyn','unhandled relocation section '+name(h))
code=[sec[x] for x in ['.text','.fartext','.bitmap']];d=sec['.data'];z=sec['.bss']
need(d[3]+d[5]==z[3],'non-contiguous near data/BSS')
need(not any(contents(z)),'nonzero BSS requires explicit handling')
ro=sec.get('.sharedconst');groups=code+[d]+([ro] if ro and ro[5] else [])
need(len(groups)<=5,'ELKS native segment limit exceeded')
if ro:need(not(ro[2]&1),'shared constants must not be writable')
resident_count=len(groups);ov=sec.get('.nativeovl');overlay=bool(ov and ov[5])
if ov:need(overlay,'empty native overlay')
if overlay:
 need(resident_count==5 and not(ov[2]&1),'native overlay requires five resident banks and read-only code')
 groups.append(ov)
asset_section=sec.get('.nativeasset');asset=bool(asset_section and asset_section[5])
if asset_section:need(asset,'empty native asset bank')
if asset:
 need(overlay and not(asset_section[2]&1) and ov[3]==0x60000 and asset_section[3]==0x70000,'invalid second native bank')
 groups.append(asset_section)
doc_section=sec.get('.nativedoc');doc=bool(doc_section and doc_section[5])
if doc_section:need(doc,'empty native document bank')
if doc:
 need(asset and not(doc_section[2]&1) and doc_section[3]==0x80000,'invalid third native bank')
 groups.append(doc_section)
edit_section=sec.get('.nativeedit');edit=bool(edit_section and edit_section[5])
if edit_section:need(edit,'empty native editor bank')
if edit:
 need(doc and not(edit_section[2]&1) and edit_section[3]==0x90000,'invalid fourth native bank')
 groups.append(edit_section)
dlg_section=sec.get('.nativedlg');dlg=bool(dlg_section and dlg_section[5])
if dlg_section:need(dlg,'empty native dialog bank')
if dlg:
 need(edit and not(dlg_section[2]&1) and dlg_section[3]==0xa0000,'invalid fifth native bank')
 groups.append(dlg_section)
blobs=[bytearray(contents(h)) for h in groups];bases=[h[3] for h in groups]
minimum=[len(x) for x in blobs];minimum[3]+=z[5];heap=int(sys.argv[3],0) if len(sys.argv)>3 else 0x2800;stack=0x1800
need(0<heap<=0xfff0 and heap%16==0,'invalid near heap size')
for i,m in enumerate(minimum):need(0<m<=0xfff0 and bases[i]%16==0,'invalid segment extent')
for i in range(len(groups)):
 for j in range(i):need(bases[i]+minimum[i]<=bases[j] or bases[j]+minimum[j]<=bases[i],'overlapping segment extents')
need(minimum[3]+heap+stack+1024<=0xfff0,'near data/heap/stack/argv budget exceeded')
need(code[0][3]<=entry<code[0][3]+code[0][5],'entry outside first code group')
data_segment_references=0
fix=[[] for _ in blobs];seen=set();ovfix=[];assetfix=[];docfix=[];editfix=[];dlgfix=[];r=sec['.rel.dyn'];need(r[1]==9 and r[9]==8 and r[5]%8==0,'bad relocation section')
for at in range(r[4],r[4]+r[5],8):
 address,info=s.unpack_from('<II',b,at);need(info==48,'unsupported dynamic relocation '+str(info))
 places=[i for i,base in enumerate(bases) if base<=address and address+2<=base+len(blobs[i])]
 need(len(places)==1 and address not in seen,'stray or duplicate relocation');seen.add(address)
 i=places[0];place=address-bases[i];target=s.unpack_from('<H',blobs[i],place)[0]*16
 need(target in bases,'segment relocation has unknown target base')
 if i<resident_count:
  need(bases.index(target)<resident_count,'resident relocation directly references unloaded overlay')
  if target==bases[3]:data_segment_references+=1
  fix[i].append(s.pack('<BBHBBH',2,0,place,bases.index(target)+1,0,0))
 else:
  need((overlay and i==resident_count) or (asset and i==resident_count+1) or (doc and i==resident_count+2) or (edit and i==resident_count+3) or (dlg and i==resident_count+4),'unexpected nonresident relocation')
  need(bases.index(target)<resident_count or bases.index(target)==i,'cold bank relocation directly references another unloaded bank')
  (ovfix if i==resident_count else assetfix if i==resident_count+1 else docfix if i==resident_count+2 else editfix if i==resident_count+3 else dlgfix).append(s.pack('<HBB',place,bases.index(target)+1,0))
 s.pack_into('<H',blobs[i],place,0xffff)
# Sharing native text is enabled only when no absolute DS selector occurs.
# Keep every normal relocation above; incompatible images still run privately.
symbols={}
for sym in sections:
 if sym[1]!=2:continue
 strings=sections[sym[6]];pool=contents(strings)
 need(sym[9]==16 and sym[5]%16==0,'bad symbol table')
 for pos in range(sym[4],sym[4]+sym[5],16):
  nm,value,size,info,other,index=s.unpack_from('<IIIBBH',b,pos)
  need(nm<len(pool),'bad symbol name')
  symbol=pool[nm:pool.index(0,nm)]
  symbols[symbol]=(value,size)
  if symbol!=b'w16_shared_safe':continue
  need(size==2 and d[3]<=value and value+2<=d[3]+d[5],'shared capability outside initialized data')
  s.pack_into('<H',blobs[3],value-d[3],int(data_segment_references==0))
image=bytearray(256);image[:2]=b'MZ';s.pack_into('<H',image,8,4);s.pack_into('<H',image,16,256);s.pack_into('<H',image,24,64);s.pack_into('<I',image,60,128);image[64:69]=b'\xb8\x01\x4c\xcd\x21'
count=resident_count;resource=64+8*count;resident=resource+4;imports=resident+10
h=bytearray(64);h[:4]=b'NE\x01\x00';s.pack_into('<HH',h,4,imports+2,2);h[12]=2
s.pack_into('<HHHHHHHH',h,14,4,heap,stack,entry-bases[0],1,minimum[3]+heap+stack,4,count)
s.pack_into('<HHHHH',h,34,64,resource,resident,imports,imports);s.pack_into('<H',h,50,4);h[54]=1;image[128:192]=h;image[128+resident:128+resident+10]=b'\x06W16NE3\x00\x00\x00'
data_fileoff=0
for i,(blob,rs) in enumerate(zip(blobs[:count],fix[:count])):
 while len(image)%16:image.append(0)
 if i==3:data_fileoff=len(image)
 need(len(image)//16<=65535 and len(rs)<=65535,'NE file/relocation extent exceeded')
 s.pack_into('<HHHH',image,192+8*i,len(image)//16,len(blob),0x40|(i==3)|(0x100 if rs else 0),minimum[i])
 image+=blob
 if rs:image+=s.pack('<H',len(rs))+b''.join(rs)
if overlay:
 routed=profile=="lean" and dlg
 route_entries={}
 grouped=b'w16_native_group' in symbols
 need(len(ovfix)<=(768 if grouped else 256) and len(blobs[count])+len(ovfix)*4<=0xfff0,'native overlay payload too large')
 for name_,group in ((b'w16_thunk_init',0),(b'main',1),(b'g_BitBlt',2),(b'api_table',4)):
  need(name_ in symbols,'native overlay missing resident bank anchor')
  v,_=symbols[name_];need(bases[group]<=v<bases[group]+len(blobs[group]),'native overlay resident bank anchor moved')
 places=sorted(s.unpack_from('<H',record)[0] for record in ovfix)
 need(all(y>=x+2 for x,y in zip(places,places[1:])),'overlapping overlay relocation words')
 def group_payload(index,records,headername,prefix,metaname):
  import re
  header=''.join(read_entries(Path(__file__).resolve().parents[1]/'src'/h,profile) for h in headername.split())
  pairs=re.findall(r'^OVL_(ENTRY|TYPED)\(([A-Za-z0-9_]+), ('+prefix+r'[A-Za-z0-9_]+)(?:, ([0-9]+))?\)$',header,re.M)
  need(0<len(pairs)<=128 and len(pairs)==len(set(pairs)),'cold API entry definitions invalid')
  entries=[]
  for ident,(kind,api,bankentry,fail) in enumerate(pairs):
   need(bankentry.encode() in symbols,'missing cold API entry '+api)
   ev,esz=symbols[bankentry.encode()]
   if routed and kind=='ENTRY':
    need(api.encode() not in symbols and api not in route_entries and fail in ('0','65535'),'invalid mapped cold API '+api)
    route_entries[api]=(index-count+1)|(ident<<3)|((fail=='65535')<<10)
   else:
    need(api.encode() in symbols,'missing cold API wrapper/entry '+api)
    rv,rs=symbols[api.encode()]
    need(rs and any(base<=rv and rv+rs<=base+len(blobs[i]) for i,base in enumerate(bases[:count]) if i!=3),'cold guest wrapper not resident '+api)
   need(esz and bases[index]<=ev and ev+esz<=bases[index]+len(blobs[index]),'native overlay entry outside bank '+api)
   entries.append(ev-bases[index])
  need(len(set(entries))==len(entries),'duplicate cold API entry offsets')
  es=s.pack('<'+'H'*len(entries),*entries);mv,ms=symbols[metaname]
  need(ms==12+len(es) and d[3]<=mv and mv+ms<=d[3]+d[5],'cold API metadata outside initialized data')
  meta_at=data_fileoff+mv-d[3];sentinel=s.pack('<IHH',0xfeedface,0xffff,0xffff)+b'\xff'*len(es)+s.pack('<I',0xdeadbeef)
  need(image[meta_at:meta_at+ms]==sentinel,'native cold metadata sentinel mismatch')
  payload=bytes(blobs[index])+b''.join(sorted(records,key=lambda record:s.unpack_from('<H',record)[0]))
  image[meta_at:meta_at+ms]=s.pack('<IHH',len(image),len(blobs[index]),len(records))+es+s.pack('<I',zlib.crc32(es+payload))
  print('Native cold API entries:',len(entries))
  return payload
 if grouped:
  payload=group_payload(count,ovfix,'nativeovl-entries.h' if dlg else 'nativeovl-entries.h nativeovl-dialog-entries.h','w16_overlay_',b'w16_native_group')
 else:
  need(b'w16_overlay_metafile' in symbols and b'w16_native_meta' in symbols,'native overlay symbols absent')
  ev,esz=symbols[b'w16_overlay_metafile'];mv,ms=symbols[b'w16_native_meta']
  need(esz and bases[count]<=ev and ev+esz<=bases[count]+len(blobs[count]),'native overlay entry outside bank')
  need(ms==14 and d[3]<=mv and mv+ms<=d[3]+d[5],'native overlay metadata outside initialized data')
  meta_at=data_fileoff+mv-d[3]
  need(image[meta_at:meta_at+14]==s.pack('<IHHHI',0xfeedface,0xffff,0xffff,0xffff,0xdeadbeef),'native overlay metadata sentinel mismatch')
  payload=bytes(blobs[count])+b''.join(ovfix)
  s.pack_into('<IHHHI',image,meta_at,len(image),len(blobs[count]),ev-bases[count],len(ovfix),zlib.crc32(payload))
 image+=payload
 print('Native overlay:',len(blobs[count]),'bytes,',len(ovfix),'relocations, stored outside resident NE segments')
 if asset:
  need(grouped and b'w16_native_assets' in symbols and len(assetfix)<=768 and len(blobs[count+1])+len(assetfix)*4<=0xfff0,'invalid native asset bank metadata or extent')
  places2=sorted(s.unpack_from('<H',record)[0] for record in assetfix)
  need(all(y>=x+2 for x,y in zip(places2,places2[1:])),'overlapping asset relocation words')
  payload=group_payload(count+1,assetfix,'nativeovl-asset-entries.h','w16_asset_',b'w16_native_assets')
  image+=payload
  print('Native asset bank:',len(blobs[count+1]),'bytes,',len(assetfix),'relocations, stored outside resident NE segments')
 if doc:
  need(grouped and b'w16_native_doc' in symbols and len(docfix)<=768 and len(blobs[count+2])+len(docfix)*4<=0xfff0,'invalid native document bank metadata or extent')
  places3=sorted(s.unpack_from('<H',record)[0] for record in docfix)
  need(all(y>=x+2 for x,y in zip(places3,places3[1:])),'overlapping document relocation words')
  payload=group_payload(count+2,docfix,'nativeovl-doc-entries.h','w16_doc_',b'w16_native_doc')
  image+=payload
  print('Native document bank:',len(blobs[count+2]),'bytes,',len(docfix),'relocations, stored outside resident NE segments')
 if edit:
  need(grouped and b'w16_native_edit' in symbols and len(editfix)<=768 and len(blobs[count+3])+len(editfix)*4<=0xfff0,'invalid native editor bank metadata or extent')
  places4=sorted(s.unpack_from('<H',record)[0] for record in editfix)
  need(all(y>=x+2 for x,y in zip(places4,places4[1:])),'overlapping editor relocation words')
  payload=group_payload(count+3,editfix,'nativeovl-edit-entries.h','w16_edit_',b'w16_native_edit')
  image+=payload
  print('Native editor bank:',len(blobs[count+3]),'bytes,',len(editfix),'relocations, stored outside resident NE segments')
 if dlg:
  need(grouped and b'w16_native_dialog' in symbols and len(dlgfix)<=768 and len(blobs[count+4])+len(dlgfix)*4<=0xfff0,'invalid native dialog bank metadata or extent')
  places5=sorted(s.unpack_from('<H',record)[0] for record in dlgfix)
  need(all(y>=x+2 for x,y in zip(places5,places5[1:])),'overlapping dialog relocation words')
  payload=group_payload(count+4,dlgfix,'nativeovl-dialog-entries.h','w16_overlay_',b'w16_native_dialog')
  image+=payload
  print('Native dialog bank:',len(blobs[count+4]),'bytes,',len(dlgfix),'relocations, stored outside resident NE segments')
if overlay and routed:
 from nativeovl_api_map import api_rows
 need(b'map_api_route' in symbols and b'nativeovl_api_call' in symbols,'mapped cold API routing missing')
 routebase,routesize=symbols[b'map_api_route'];apibase,apisize=symbols[b'api_table']
 need(apisize%16==0 and routesize==apisize//8,'mapped API table size mismatch')
 need(bases[4]<=routebase and routebase+routesize<=bases[4]+len(blobs[4]),'mapped API route not resident read-only')
 need(bases[4]<=apibase and apibase+apisize<=bases[4]+len(blobs[4]),'mapped API table not resident read-only')
 matches=[list(api_rows(clip,sfx)) for clip in (False,True) for sfx in (False,True)]
 rows=[r for r in matches if len(r)*16==apisize]
 need(len(rows)==1,'mapped API profile row count mismatch')
 rows=rows[0];actual=blobs[4][routebase-bases[4]:routebase-bases[4]+routesize]
 expected=s.pack('<'+'H'*len(rows),*(route_entries.get(fn,0) for mod,ord,fn in rows))
 need(actual==expected and set(route_entries).issubset(fn for _,_,fn in rows),'mapped API routes differ from native bank declarations')
 for i,(mod,ord,fn) in enumerate(rows):
  row=apibase-bases[4]+i*16
  need(blobs[4][row]==mod and s.unpack_from('<H',blobs[4],row+2)[0]==ord,'mapped API table order mismatch')
  if fn in route_entries:
   need(not (blobs[4][row+9]&11) and blobs[4][row+10:row+14]==bytes(4),'mapped API has unexpected resident thunk or flags')
 print('Exact mapped native guest APIs:',len(route_entries),'routes,',len(rows),'API slots')
s.pack_into('<HH',image,2,len(image)%512,(len(image)+511)//512)
out=Path(sys.argv[2]);out.write_bytes(image);out.chmod(0o755)
print('NE code:',minimum[:3],'data/BSS:',len(blobs[3]),z[5],'fixups:',[len(x) for x in fix[:count]],'heap/stack:',heap,stack,'shared constants:',minimum[4:count])
