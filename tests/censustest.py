#!/usr/bin/env python3
"""Check the host census against named, ordinal, and conditional NE fixups."""
import pathlib
import runpy
import struct
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
exe = bytearray(0x130)
exe[:2] = b'MZ'
struct.pack_into('<I', exe, 0x3c, 0x40)
exe[0x40:0x42] = b'NE'
struct.pack_into('<HH', exe, 0x40 + 0x1c, 1, 3)
struct.pack_into('<HHHHH', exe, 0x40 + 0x22, 0x40, 0x48, 0x48, 0x48, 0x4e)
struct.pack_into('<H', exe, 0x40 + 0x32, 4)
struct.pack_into('<HHHH', exe, 0x80, 0x10, 8, 0x100, 8)
names = b'\x04USER\x03GDI\x04DEMO\x0eCallWindowProc\x07RunDemo'
struct.pack_into('<HHH', exe, 0x88, 0, 5, 9)
exe[0x8e:0x8e+len(names)] = names
fixups = [(2, 1, 14), (1, 2, 22), (1, 3, 4), (2, 3, 29)]
struct.pack_into('<H', exe, 0x108, len(fixups))
for i, (kind, mod, target) in enumerate(fixups):
    struct.pack_into('<BBHHH', exe, 0x10a+i*8, 3, kind, 0, mod, target)

with tempfile.TemporaryDirectory() as directory:
    directory = pathlib.Path(directory)
    fixture = directory / 'census.exe'
    fixture.write_bytes(exe)
    argv = [sys.executable, str(root/'tools/w16census.py'), '--api',
            str(root/'src/api.c'), '--exports', str(directory), '--detail']
    default = subprocess.check_output(argv+[str(fixture)], text=True)
    clipped = subprocess.check_output(argv+['--rm-clip', str(fixture)], text=True)
    # The compact reader also needs a resident module name.
    read = runpy.run_path(str(root/'tools/w16compact.py'))['ne_imports']
    struct.pack_into('<H', exe, 0x40 + 0x26, 0x90)
    exe[0xd0:0xd5] = b'\x04TEST'
    for target in (0, 2):
        exe[0x40 + 0x36] = target
        fixture.write_bytes(exe)
        assert read(fixture) == ('TEST', False, {('USER', 'CALLWINDOWPROC'),
            ('GDI', 22), ('DEMO', 4), ('DEMO', 'RUNDEMO')})
    for target, flags in ((1, 0), (3, 0), (0, 8)):
        exe[0x40 + 0x36] = target
        struct.pack_into('<H', exe, 0x40 + 0x0c, flags)
        fixture.write_bytes(exe)
        try:
            read(fixture)
        except ValueError as error:
            assert 'not a supported real-mode' in str(error)
        else:
            raise AssertionError((target, flags))
assert 'not built in (3 of 4)' in default and 'DEMO.4, DEMO.RunDemo, GDI.22' in default, default
assert 'not built in (2 of 4)' in clipped and 'DEMO.4, DEMO.RunDemo' in clipped, clipped
print('W16 census: named and ordinal fixups, external DLL, and clip profiles passed')
