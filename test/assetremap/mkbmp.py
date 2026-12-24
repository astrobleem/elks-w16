#!/usr/bin/env python3
"""Own small indexed test raster; no imported imagery."""
import struct
from pathlib import Path
w,h=17,4
palette=[(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),
         (192,192,192),(128,128,128),(255,0,0),(0,255,0),(255,255,0),(0,0,255),
         (255,0,255),(0,255,255),(255,255,255)]
stride=(w*4+31)//32*4
pixels=bytearray(stride*h)
for y in range(h):
    for x in range(w):
        v=(0,2,9,15)[(x+3*y)%4]
        pixels[(h-1-y)*stride+x//2]|=v<<(0 if x&1 else 4)
colors=b''.join(bytes((b,g,r,0)) for r,g,b in palette)
header=struct.pack('<IiiHHIIiiII',40,w,h,1,4,0,len(pixels),0,0,16,16)
Path('MASKSRC.BMP').write_bytes(struct.pack('<2sIHHI',b'BM',14+len(header)+len(colors)+len(pixels),0,0,14+len(header)+len(colors))+header+colors+pixels)
