#!/usr/bin/env python3
"""Build an 8086 Win16 NE fixture for KERNEL.131. Run as envprobe.exe."""
from pathlib import Path
from struct import pack_into
import subprocess
import sys
import tempfile

if len(sys.argv) != 2:
    raise SystemExit('usage: python3 tests/dosenvfixture.py /path/envprobe.exe')
output = Path(sys.argv[1])
source = Path(__file__).resolve().parent / 'elks/dosenvprobe.S'
with tempfile.TemporaryDirectory() as td:
    obj, raw = Path(td) / 'probe.o', Path(td) / 'probe.bin'
    subprocess.run(['as', '--32', '-o', obj, source], check=True)
    subprocess.run(['objcopy', '-j', '.text', '-O', 'binary', obj, raw], check=True)
    code = raw.read_bytes()

# The operand of the first far call is a single ordinal relocation.
assert code[:6] == bytes.fromhex('069affff0000')
ne, start = 64, 176
image = bytearray(start + len(code) + 10)

def word(off, value):
    pack_into('<H', image, off, value)

image[:2] = b'MZ'
word(0x18, 64)
word(0x3c, ne)
image[ne:ne + 2] = b'NE'
for pos, value in [(4, 86), (6, 2), (0xc, 2), (0xe, 1), (0x12, 256),
                   (0x16, 2), (0x1a, 1), (0x1c, 2), (0x1e, 1),
                   (0x22, 64), (0x24, 80), (0x26, 84), (0x28, 88),
                   (0x2a, 90), (0x32, 4)]:
    word(ne + pos, value)
image[ne + 0x36] = 2  # Windows GUI
pack_into('<4H', image, ne + 64, 0, 0, 1, 16)
pack_into('<4H', image, ne + 72, start // 16, len(code), 0x100, len(code))
image[ne + 90:ne + 97] = b'\x06KERNEL'
image[start:start + len(code)] = code
pack_into('<HBBHHH', image, start + len(code), 1, 3, 1, 2, 1, 131)
output.write_bytes(image)
