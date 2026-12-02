"""Compare bounded RLE4 rows to the existing decoder, including optional NE art."""
import ctypes as c
import os
from pathlib import Path
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
U8, U16, U32 = c.c_uint8, c.c_uint16, c.c_uint32

class DIB(c.Structure):
    _fields_ = [(n,U16) for n in ('width','height','colors','bpp')] + [
        (n,U32) for n in ('stride','pixels','length')] + [('palette', U8*48)]

read_sig = c.CFUNCTYPE(c.c_int, c.c_void_p, U32, c.c_void_p, U16)
pixel_sig = c.CFUNCTYPE(None, c.c_void_p, U16, U16, U8)

def resources(path):
    image = Path(path).read_bytes()
    ne, = struct.unpack_from('<I', image, 0x3c)
    assert image[ne:ne+2] == b'NE'
    offset = ne + struct.unpack_from('<H', image, ne+0x24)[0]
    shift, = struct.unpack_from('<H', image, offset)
    offset += 2
    while True:
        typ, count = struct.unpack_from('<HH', image, offset)
        if not typ:
            break
        offset += 8
        for _ in range(count):
            off, size, _, ident = struct.unpack_from('<4H', image, offset)
            offset += 12
            if typ != 0x8002:
                continue
            off, size = off << shift, size << shift
            candidate = image[off:off+size]
            if (len(candidate) >= 40 and struct.unpack_from('<I',candidate)[0] == 40
                    and struct.unpack_from('<I',candidate,16)[0] == 2):
                yield f'{Path(path).name}/{ident & 0x7fff}', candidate

def bitmap(w, h, commands, colors=16):
    return (struct.pack('<IiiHHIIiiII',40,w,h,1,4,2,len(commands),0,0,colors,0)
            + bytes(colors*4) + bytes(commands))

def examine(lib, raw, label, expected=1, legacy=1):
    reads = [0]
    @read_sig
    def read(_, start, dst, count):
        assert start + count <= len(raw)
        reads[0] += 1
        c.memmove(dst, raw[start:start+count], count)
        return 1
    d = DIB()
    assert lib.dib_rle4_open(c.byref(d),read,None,len(raw)), label
    expected_bitmap = [[0]*d.width for _ in range(d.height)]
    @pixel_sig
    def pixel(_, x, y, value):
        expected_bitmap[y][x] = value
    assert lib.dib_rle4_decode(c.byref(d),read,None,pixel,None) == legacy, label
    eagerly = reads[0]
    starts = (U16*(d.height+1))()
    assert not lib.dib_rle4_index_rows(c.byref(d),read,None,starts,d.height), label
    before = reads[0]
    assert lib.dib_rle4_index_rows(c.byref(d),read,None,starts,len(starts)) == expected, label
    indexed = reads[0]-before
    if not expected:
        return
    assert list(starts) == sorted(set(starts))
    assert all(d.pixels <= off < d.length for off in starts)
    @read_sig
    def broken(*_):
        return 0
    for y in range(d.height-1,-1,-1):
        row = (U8*d.stride)(*([0xff]*d.stride))
        i = d.height-1-y
        assert not lib.dib_rle4_read_row(c.byref(d),read,None,starts[i],starts[i+1],row,d.stride-1)
        assert not lib.dib_rle4_read_row(c.byref(d),read,None,starts[i],starts[i+1]-1,row,d.stride)
        assert not lib.dib_rle4_read_row(c.byref(d),broken,None,starts[i],starts[i+1],row,d.stride)
        assert lib.dib_rle4_read_row(c.byref(d),read,None,starts[i],starts[i+1],row,d.stride), label
        padded = expected_bitmap[y]+[0]*(d.stride*2-d.width)
        assert bytes(row) == bytes((a<<4)|b for a,b in zip(padded[::2],padded[1::2])), (label,y)
    print(f'{label}: {d.width}x{d.height}, {d.stride*d.height} packed bytes exact; '
          f'{len(starts)*2} index bytes, {indexed} index reads (eager parse {eagerly})', flush=True)

with tempfile.TemporaryDirectory() as tmp:
    shared = Path(tmp)/'dib.so'
    subprocess.run(['cc','-fPIC','-shared','-O2','-Wall','-Wextra','-Werror',
                    '-DW16_HOST','-DW16_RM_RLE4=1',str(root/'src/dib.c'),'-o',str(shared)],check=True)
    lib = c.CDLL(str(shared))
    lib.dib_rle4_open.argtypes = [c.POINTER(DIB),read_sig,c.c_void_p,U32]
    lib.dib_rle4_decode.argtypes = [c.POINTER(DIB),read_sig,c.c_void_p,pixel_sig,c.c_void_p]
    lib.dib_rle4_index_rows.argtypes = [c.POINTER(DIB),read_sig,c.c_void_p,c.POINTER(U16),U16]
    lib.dib_rle4_read_row.argtypes = [c.POINTER(DIB),read_sig,c.c_void_p,U16,U16,c.POINTER(U8),U16]
    examine(lib,bitmap(9,3,[3,0x12,0,5,0x34,0x56,0x70,0,0,0,0,0,9,0xef,0,0,0,1]),'odd width/skip/absolute/pad')
    examine(lib,bitmap(5,2,[0,2,2,1,3,0x12,0,1]),'valid delta uses fallback',expected=0)
    examine(lib,bitmap(5,1,[5,0x21,0,1]),'valid EOB without EOL uses fallback',expected=0)
    examine(lib,bitmap(5,1,[6,0x21,0,0,0,1]),'invalid overflowing run',expected=0,legacy=0)
    examine(lib,bitmap(5,1,[0,5,0x12,0x34,0x50]),'invalid truncated literal',expected=0,legacy=0)
    examine(lib,bitmap(5,1,[0,0,0,0]),'missing EOB',expected=0,legacy=0)
    for name in ('TETRAVEX_EXE','WEPUTIL_DLL'):
        if name in os.environ:
            assets=list(resources(os.environ[name]))
            assert assets
            for label, raw in assets:
                examine(lib,raw,label)
