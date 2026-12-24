"""Synthetic mixed fixups plus the actual built benign movable NE program."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
def fixture():
    b=bytearray(900); n=64
    def w(at,v):struct.pack_into('<H',b,at,v)
    b[:2]=b'MZ';w(24,64);w(60,n);b[n:n+2]=b'NE';b[n+54]=2
    def movable(s,o,exp=1):return bytes([exp,0xcd,0x3f,s,o&255,o>>8])
    entries=bytes([1,1,1,1,0,3,255])+movable(2,2)+movable(3,3)+movable(4,4,0)+bytes([1,0,1,255])+movable(2,2)+b'\0\0'
    names=b'\x06STABLE\0\0\x04MOV1\x02\0\x05ALIAS\x06\0\x05FIXED\x01\0\x06DPOINT\x04\0\x04HOLE\x05\0\0'
    for off,val in ((4,64),(6,len(entries)),(12,2),(14,4),(16,32),(18,64),(22,1),(26,4),(28,4),(34,128),(36,160),(38,160),(40,160+len(names)),(42,160+len(names)),(48,4),(50,4)):
        w(n+off,val)
    b[n+64:n+64+len(entries)]=entries
    b[n+160:n+160+len(names)]=names
    for i,row in enumerate(((32,48,0x100,48),(48,16,0x1010,16),(50,16,0x1010,16),(0,0,0x11,32))):
        struct.pack_into('<4H',b,n+128+8*i,*row)
    p=512
    recs=[(3,0,0,255,2),(2,4,4,255,3),(5,0,7,255,3),(3,0,10,1,32),(3,0,14,255,1),
          (3,0,18,255,4),(3,0,22,255,6),(3,4,26,255,3),(3,0,30,255,2),(5,4,38,255,2)]
    for at in (0,7,10,14,18,22,34):w(p+at,0xffff)
    w(p+30,34)
    w(p+48,len(recs))
    for i,r in enumerate(recs):struct.pack_into('<BB3H',b,p+50+8*i,*r)
    b[768:784]=b'\x90\x90\xcb'+bytes(13)
    b[800:816]=b'\x90\x90\x90\xcb'+bytes(12)
    return b
with tempfile.TemporaryDirectory() as td:
    d=Path(td); b=fixture(); (d/'pair.exe').write_bytes(b)
    variants=[]
    # Independent entry metadata and relocation refusals.
    for name,at,value in [('badseg',64+64+10,9),('badentry',64+64+11,16),
                          ('badstub',64+64+8,0x90),('badflag',64+128+8+4,0),
                          ('badaddseg',512+4,1),('badaddfar',512+26,1),('badaddfarseg',512+28,1),
                          ('badlowbyte',512+50,0),('badchain',512+30,47)]:
        q=bytearray(b);q[at]=value;(d/(name+'.exe')).write_bytes(q);variants.append(d/(name+'.exe'))
    for compact in (0,1):
        target=d/f'check{compact}'
        subprocess.run(['cc','-DW16_HOST','-DW16_STABLE_ENTRIES=1',f'-DW16_COMPACT_EXPORTS={compact}',
                        '-O1','-g','-Wall','-Wextra','-Wno-unused-parameter','-Wno-missing-field-initializers',
                        '-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-fsanitize=address,undefined',
                        '-fno-pie','-no-pie','-I'+str(root/'src'),str(root/'tests/stableentry_test.c'),
                        *[str(root/'src'/f) for f in ('ne.c','mem.c','api.c','dlgtmpl.c','kernel.c','localheap.c','files.c')],
                        '-o',str(target)],check=True)
        subprocess.run([str(target),str(root/'test/movtest/MOVTEST.EXE'),str(d/'pair.exe'),*[str(p) for p in variants]],
                       check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
