#!/usr/bin/env python3
"""Independently compare the emitted nonresident bank to actual ELF code/relocations."""
import struct as s
import sys
import zlib
from pathlib import Path

def inspect(elf, ne, profile="full"):
    assert profile in ("full","small","lean")
    b=elf.read_bytes();a=ne.read_bytes()
    assert b[:7]==b'\x7fELF\x01\x01\x01' and a[:2]==b'MZ'
    shoff=s.unpack_from('<I',b,32)[0];esz,n,st=s.unpack_from('<HHH',b,46)
    assert esz==40
    sh=[s.unpack_from('<10I',b,shoff+i*40) for i in range(n)]
    def data(h):return b[h[4]:h[4]+h[5]]
    names=data(sh[st]);sects={names[h[0]:names.index(0,h[0])].decode():h for h in sh}
    syms={}
    for h in sh:
        if h[1]!=2:continue
        strings=data(sh[h[6]])
        for off in range(h[4],h[4]+h[5],16):
            nm,value,size,_,_,_=s.unpack_from('<IIIBBH',b,off)
            syms[strings[nm:strings.index(0,nm)].decode()]=(value,size)
    order=('.text','.fartext','.bitmap','.data','.sharedconst','.nativeovl')
    if '.nativeasset' in sects:order+=('.nativeasset',)
    if '.nativedoc' in sects:order+=('.nativedoc',)
    if '.nativeedit' in sects:order+=('.nativeedit',)
    if '.nativedlg' in sects:order+=('.nativedlg',)
    banks=[sects[k] for k in order];bases=[h[3] for h in banks]
    assert bases==[i*0x10000 for i in range(1,len(order)+1)]
    codes=[bytearray(data(h)) for h in banks[5:]];fixes=[[] for _ in codes];seen=set()
    for off in range(sects['.rel.dyn'][4],sects['.rel.dyn'][4]+sects['.rel.dyn'][5],8):
        address,kind=s.unpack_from('<II',b,off);assert kind==48
        places=[i for i,h in enumerate(banks) if h[3]<=address and address+2<=h[3]+h[5]]
        assert len(places)==1 and address not in seen;seen.add(address)
        i=places[0];p=address-bases[i]
        target=s.unpack_from('<H',data(banks[i]),p)[0]*16
        assert target in bases
        if i<5:
            assert bases.index(target)<5
            continue
        assert bases.index(target)<5 or bases.index(target)==i
        fixes[i-5].append(s.pack('<HBB',p,bases.index(target)+1,0))
        s.pack_into('<H',codes[i-5],p,0xffff)
    no=s.unpack_from('<I',a,0x3c)[0];assert a[no:no+2]==b'NE'
    count=s.unpack_from('<H',a,no+0x1c)[0];table=s.unpack_from('<H',a,no+0x22)[0]
    align=s.unpack_from('<H',a,no+0x32)[0];assert count==5 and align==4
    ends=[];starts=[];resident=0
    for i in range(count):
        pos,length,flags,minimum=s.unpack_from('<HHHH',a,no+table+8*i)
        start=pos<<align;end=start+length;assert start and length
        starts.append(start);resident+=minimum
        if flags&0x100:
            nrel=s.unpack_from('<H',a,end)[0];end+=2
            for j in range(nrel):
                typ,fl,place,target,unused,toff=s.unpack_from('<BBHBBH',a,end+8*j)
                assert typ==2 and fl==0 and unused==0 and toff==0 and 1<=target<=5
                assert place+2<=length
            end+=8*nrel
        ends.append(end)
    nextoff=max(ends);result=[]
    routed=profile=="lean" and len(banks)==10
    route_entries={}
    def group(index,headerfile,prefix,metasym):
        import re
        code=codes[index];records=fixes[index]
        header=''
        for h in headerfile.split():
            # Independently select the C-side profile declarations.
            condition=None
            for line in (Path(__file__).resolve().parents[1]/'src'/h).read_text().splitlines(keepends=True):
                if line.strip() in ('#if !W16_SMALL', '#if W16_LEAN'):
                    assert condition is None
                    condition=line.strip()
                elif line.strip()=='#endif':
                    assert condition is not None
                    condition=None
                elif condition is None or (condition=='#if !W16_SMALL' and profile!='small') or (condition=='#if W16_LEAN' and profile=='lean'):
                    assert not line.strip().startswith('#')
                    header+=line
            assert condition is None
        pairs=re.findall(r'^OVL_(ENTRY|TYPED)\(([A-Za-z0-9_]+), ('+prefix+r'[A-Za-z0-9_]+)(?:, ([0-9]+))?\)$',header,re.M)
        assert pairs and len(pairs)==len(set(pairs))
        meta,size=syms[metasym];assert size==12+2*len(pairs)
        at=starts[3]+meta-bases[3]
        payload_off,banklen,nfix=s.unpack_from('<IHH',a,at)
        encoded=a[at+8:at+size-4];entries=s.unpack('<'+'H'*len(pairs),encoded)
        crc=s.unpack_from('<I',a,at+size-4)[0]
        assert len(set(entries))==len(entries)
        for ident,(offset,(kind,api,entry,fail)) in enumerate(zip(entries,pairs)):
            if routed and kind=='ENTRY':
                assert api not in syms and api not in route_entries and fail in ('0','65535')
                route_entries[api]=(index+1)|(ident<<3)|((fail=='65535')<<10)
            else:
                address,z=syms[api]; assert z and any(h[3]<=address and address+z<=h[3]+h[5] for i,h in enumerate(banks[:5]) if i!=3)
            addr,z=syms[entry];assert z and addr==bases[5+index]+offset and offset+z<=len(code)
        records.sort(key=lambda r:s.unpack_from('<H',r)[0]); places=[s.unpack_from('<H',r)[0] for r in records]
        assert all(y>=x+2 for x,y in zip(places,places[1:]))
        assert payload_off==nextoff and nfix==len(records) and banklen==len(code)
        payload_end=payload_off+banklen+nfix*4
        assert a[payload_off:payload_end]==bytes(code)+b''.join(records)
        assert zlib.crc32(encoded+a[payload_off:payload_end])==crc
        print('Exact native bank',6+index,'entry offsets:',len(pairs))
        return payload_off,banklen,nfix,at
    if 'w16_native_group' in syms:
        result.append(group(0,'nativeovl-entries.h' if len(banks)==10 else 'nativeovl-entries.h nativeovl-dialog-entries.h','w16_overlay_','w16_native_group'))
        nextoff+=result[-1][1]+4*result[-1][2]
        if len(banks)>=7:
            result.append(group(1,'nativeovl-asset-entries.h','w16_asset_','w16_native_assets'))
            nextoff+=result[-1][1]+4*result[-1][2]
        if len(banks)>=8:
            result.append(group(2,'nativeovl-doc-entries.h','w16_doc_','w16_native_doc'))
            nextoff+=result[-1][1]+4*result[-1][2]
        if len(banks)>=9:
            result.append(group(3,'nativeovl-edit-entries.h','w16_edit_','w16_native_edit'))
            nextoff+=result[-1][1]+4*result[-1][2]
        if len(banks)==10:
            result.append(group(4,'nativeovl-dialog-entries.h','w16_overlay_','w16_native_dialog'))
            nextoff+=result[-1][1]+4*result[-1][2]
    else:
        assert len(banks)==6
        code=codes[0];records=fixes[0]
        meta,size=syms['w16_native_meta'];assert size==14
        payload_off,banklen,entry,nfix,crc=s.unpack_from('<IHHHI',a,starts[3]+meta-bases[3])
        assert payload_off==nextoff and nfix==len(records) and banklen==len(code)
        assert entry==syms['w16_overlay_metafile'][0]-bases[5]
        assert a[payload_off:]==bytes(code)+b''.join(records)
        assert zlib.crc32(a[payload_off:])==crc
        result.append((payload_off,banklen,nfix,starts[3]+meta-bases[3]))
        nextoff+=banklen+4*nfix
    if routed:
        # The ordinary scan-band upload must not force admission of the
        # complete asset bank after an editor already owns its destination.
        assert 'g_SetDIBits' not in route_entries
        addr,size=syms['g_SetDIBits']
        assert size and any(h[3]<=addr and addr+size<=h[3]+h[5]
                            for i,h in enumerate(banks[:3]))
        assert 'g_GetDIBits' in route_entries
        assert 'g_CreateDIBitmap' in route_entries
        # Independently compare the actual C table rows, compiled RO route
        # table and emitted NE bytes; no generator import/derived manifest.
        import re
        routeaddr,routesize=syms['map_api_route'];apiaddr,apisize=syms['api_table']
        assert apisize%16==0 and routesize==apisize//8
        assert bases[4]<=routeaddr and routeaddr+routesize<=bases[4]+banks[4][5]
        assert bases[4]<=apiaddr and apiaddr+apisize<=bases[4]+banks[4][5]
        source=(Path(__file__).resolve().parents[1]/'src'/'api.c').read_text().split('const struct api W16_RO_FAR api_table[] = {\n',1)[1].split('\n};',1)[0]
        found=[]
        for clip,sfx in ((c,x) for c in (False,True) for x in (False,True)):
            rows=[];state=[];active=True
            for line in source.splitlines():
                tag=line.strip()
                if tag in ('#if !W16_SMALL','#if W16_RM_CLIP','#if !W16_RM_CLIP','#if W16_SFX_BROKER'):
                    yes={'#if !W16_SMALL':True,'#if W16_RM_CLIP':clip,'#if !W16_RM_CLIP':not clip,'#if W16_SFX_BROKER':sfx}[tag]
                    state.append((active,yes));active=active and yes
                elif tag=='#else':
                    prev,yes=state[-1];active=prev and not yes
                elif tag=='#endif':active=state.pop()[0]
                elif tag.startswith('#'):raise AssertionError(tag)
                elif active and tag.startswith('{'):
                    match=re.match(r'^\{\s*([KUGPSLBX]),\s*(\d+),',tag);assert match
                    mod,ord=match.groups();fn=re.search(r'\bH\((\w+)\)',tag)
                    rows.append(('KUGPSLBX'.index(mod),int(ord),fn.group(1) if fn else None))
            assert not state
            if len(rows)*16==apisize:found.append(rows)
        assert len(found)==1
        expected=[];source_names=set();raw_ro=data(banks[4]);raw_api=apiaddr-bases[4];raw_route=routeaddr-bases[4]
        for i,(mod,ord,api) in enumerate(found[0]):
            at=raw_api+i*16;assert raw_ro[at]==mod and s.unpack_from('<H',raw_ro,at+2)[0]==ord
            expected.append(route_entries.get(api,0));source_names.add(api)
            if api in route_entries:assert not(raw_ro[at+9]&11) and raw_ro[at+10:at+14]==bytes(4)
        assert set(route_entries).issubset(source_names)
        wanted=s.pack('<'+'H'*len(expected),*expected)
        assert raw_ro[raw_route:raw_route+routesize]==wanted
        assert a[starts[4]+raw_route:starts[4]+raw_route+routesize]==wanted
        print('Exact mapped native API routes:',len(route_entries),'from',len(expected),'slots')
    assert nextoff==len(a)
    heap,stack=s.unpack_from('<HH',a,no+0x10)
    for index,(_,banklen,nfix,_) in enumerate(result):
        print('Exact nonresident IA16 bank',index+6,':',banklen,'bytes,',nfix,'fixups')
    print('Five resident NE banks:',resident+heap+stack,'resident bytes')
    return result[0] if len(result)==1 else result

if __name__=='__main__':
    if len(sys.argv) not in (3,4,5):raise SystemExit('usage: nativeovltest.py W16-RO.ELF W16 [EXPECTED_BANKS] [full|small|lean]')
    result=inspect(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[4] if len(sys.argv)==5 else 'full')
    if len(sys.argv)>=4:
        assert (len(result) if isinstance(result,list) else 1)==int(sys.argv[3]), 'unexpected number of native banks'
