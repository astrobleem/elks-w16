#!/usr/bin/env python3
"""Build an 8086 Win16 NE fixture for display DC clipping. Run as clipprobe.exe."""
from pathlib import Path
from struct import pack_into
import subprocess
import sys
import tempfile

if len(sys.argv) != 2:
    raise SystemExit('usage: python3 tests/clipfixture.py /path/clipprobe.exe')
output = Path(sys.argv[1])
source = Path(__file__).resolve().parent / 'elks/w16clipprobe.S'
with tempfile.TemporaryDirectory() as td:
    obj, raw = Path(td) / 'probe.o', Path(td) / 'probe.bin'
    subprocess.run(['as', '--32', '-o', obj, source], check=True)
    subprocess.run(['objcopy', '-j', '.text', '-O', 'binary', obj, raw], check=True)
    code = raw.read_bytes()

# Inline far-call markers identify individual import fixups.
refs = [(1,66), (1,68), (2,21), (2,77), (2,104), (2,30), (2,29), (2,83), (2,39), (2,87), (2,45), (2,22)]
code = bytearray(code)
fixups = []
for i in range(len(code)-4):
    if code[i:i+3] == b'\x9a\xff\xff' and code[i+4] == 0xb1:
        module, ordinal = refs[code[i+3]]
        code[i+3:i+5] = b'\x00\x00'
        fixups.append((3,1,i+1,module,ordinal))
assert len(fixups) == 31, len(fixups)
ne, start = 64, 176
image = bytearray(start + len(code) + 2 + 8*len(fixups))

def word(off, value):
    pack_into('<H', image, off, value)

image[:2] = b'MZ'
word(0x18, 64)
word(0x3c, ne)
image[ne:ne + 2] = b'NE'
for pos, value in [(4, 86), (6, 2), (0xc, 2), (0xe, 1), (0x12, 256),
                   (0x16, 2), (0x1a, 1), (0x1c, 2), (0x1e, 2),
                   (0x22, 64), (0x24, 80), (0x26, 84), (0x28, 88),
                   (0x2a, 92), (0x32, 4)]:
    word(ne + pos, value)
image[ne + 0x36] = 2
pack_into('<4H', image, ne + 64, 0, 0, 1, 96)
pack_into('<4H', image, ne + 72, start // 16, len(code), 0x100, len(code))
pack_into('<2H', image, ne + 88, 0, 5)
image[ne + 92:ne + 101] = b'\x04USER\x03GDI'
image[start:start + len(code)] = code
off = start + len(code)
word(off, len(fixups))
for i, fixup in enumerate(fixups):
    pack_into('<BBHHH', image, off+2+8*i, *fixup)
output.write_bytes(image)
