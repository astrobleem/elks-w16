#!/usr/bin/env python3
"""Build the small Win16 ValidateRect runtime probe; requires GNU i386 binutils."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

if len(sys.argv) != 2:
    sys.exit("usage: validate_rect_ne.py OUTPUT.EXE")

asm = Path(__file__).with_suffix(".S")
with tempfile.TemporaryDirectory() as work:
    tmp = Path(work)
    obj, elf = tmp / "probe.o", tmp / "probe.elf"
    subprocess.run(["as", "--32", str(asm), "-o", str(obj)], check=True)
    subprocess.run(["ld", "-m", "elf_i386", "--no-check-sections", "-Ttext=0",
                    "-Tdata=0", str(obj), "-o", str(elf)], check=True)
    for section in ("text", "data"):
        subprocess.run(["objcopy", "-O", "binary", "-j", "." + section,
                        str(elf), str(tmp / section)], check=True)
    code = bytearray((tmp / "text").read_bytes())
    data = (tmp / "data").read_bytes()

# Supply ordinary Win16 far ordinal relocations for the synthetic guest API calls.
fixups = []
tag = b"\x9a\xff\xff"
pos = code.find(tag)
while pos >= 0:
    ordinal = struct.unpack_from("<H", code, pos + 3)[0]
    code[pos + 3:pos + 5] = b"\0\0"
    fixups.append(struct.pack("<BBHHH", 3, 1, pos + 1, 1, ordinal))
    pos = code.find(tag, pos + 5)
assert fixups and len(code) + 2 + 8 * len(fixups) < 0x200

f = bytearray(0x300 + len(data))
w = lambda offset, value: struct.pack_into("<H", f, offset, value)
f[:2] = b"MZ"
w(24, 64)
w(60, 64)
n = 64
f[n:n + 2] = b"NE"
for field, value in (
    (4, 64), (6, 1), (12, 2), (14, 2), (16, 256), (18, 2048), (22, 1),
    (26, 2), (28, 2), (30, 1), (34, 80), (36, 96), (38, 96), (40, 112),
    (42, 116), (50, 4),
):
    w(n + field, value)
f[n + 54] = 2
struct.pack_into("<4H", f, n + 80, 0x10, len(code), 0x0100, len(code))
struct.pack_into("<4H", f, n + 88, 0x30, len(data), 1, len(data))
f[n + 96:n + 107] = b"\x07VALRECT\0\0\0"
f[n + 116:n + 121] = b"\x04USER"
f[0x100:0x100 + len(code)] = code
w(0x100 + len(code), len(fixups))
block = b"".join(fixups)
f[0x102 + len(code):0x102 + len(code) + len(block)] = block
f[0x300:] = data
Path(sys.argv[1]).write_bytes(f)
