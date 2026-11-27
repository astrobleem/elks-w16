#!/usr/bin/env python3
"""Move ReleaseDC after the landing capture in a private Pack 1 Pegged copy."""
import argparse
import struct
from pathlib import Path

START, MIDDLE, END = 0x24C3, 0x24CE, 0x2515
# This branch-free block consists of ReleaseDC, SelectObject, arithmetic,
# and the SRCCOPY which still needs the window DC. Keep the byte size.
EXPECTED = bytes.fromhex("""
 ff 76 0e ff 76 a2 9a ec 21 00 00
 ff 36 26 05 ff 36 f0 04 9a cc 20 00 00
 a1 20 07 f7 26 ba 04 03 06 d6 04 8b f0
 a1 18 07 f7 26 b6 04 03 06 d2 04 8b f8
 ff 36 26 05 57 56 ff 36 b6 04 ff 36 ba 04 ff 76 a2
 57 56 b8 20 00 ba cc 00 52 50 9a 4c 25 00 00
""")
EXPECTED_IMPORTS = {
    0x24CA: ('USER', 68),
    0x24D7: ('GDI', 45),
    0x2511: ('GDI', 34),
}

def require(condition, message):
    if not condition:
        raise ValueError(message)

def u16(buf, off):
    return struct.unpack_from('<H', buf, off)[0]

def moved(off):
    if START <= off < MIDDLE:
        return END - (MIDDLE - START) + (off - START)
    if MIDDLE <= off < END:
        return off - (MIDDLE - START)
    return off

def corrected(data):
    require(len(data) == 27648 and data[:2] == b'MZ', 'not the verified Pack 1 edition')
    ne = struct.unpack_from('<I', data, 0x3c)[0]
    require(ne == 1024 and data[ne:ne+2] == b'NE', 'unexpected executable header')
    require((u16(data, ne+0x14), u16(data, ne+0x16), u16(data, ne+0x1c),
             u16(data, ne+0x1e), u16(data, ne+0x32)) == (14977, 1, 2, 4, 9),
            'unexpected executable layout')
    segments = ne + u16(data, ne+0x22)
    first, length, flags, _ = struct.unpack_from('<4H', data, segments)
    base = first << 9
    require((base, length, flags) == (2048, 16426, 3408), 'unexpected code segment')
    code = data[base:base+length]
    require(code[START:END] == EXPECTED, 'landing instructions differ or are already corrected')
    require(code[0x22D0:0x22DA] == bytes.fromhex('ff760e9a861f00008946'),
            'landing GetDC call differs')
    imports = ne + u16(data, ne+0x2a)
    refs = ne + u16(data, ne+0x28)
    def module(index):
        require(1 <= index <= 4, 'invalid import module')
        n = imports + u16(data, refs + (index-1)*2)
        return data[n+1:n+1+data[n]].decode('ascii')

    out = bytearray(data)
    out[base+START:base+END] = code[MIDDLE:END] + code[START:MIDDLE]
    found = {}
    reloc = base + length
    count = u16(data, reloc)
    require(count == 70, 'unexpected code relocation count')
    for j in range(count):
        rec = reloc + 2 + j*8
        kind, mode, head, target, ordinal = struct.unpack_from('<BBHHH', data, rec)
        require((kind, mode) in ((3, 1), (5, 0), (2, 0)), 'unexpected relocation encoding')
        # No internal code pointer may target the rearranged instructions.
        if mode == 0 and kind != 2 and target == 1:
            require(not START <= ordinal < END, 'internal relocation targets the block')
        seen = set()
        off = head
        while off != 0xffff:
            require(off not in seen and off + (4 if kind == 3 else 2) <= length,
                    'damaged code relocation chain')
            seen.add(off)
            nxt = u16(code, off)
            if moved(off) != off:
                require(kind == 3 and off in EXPECTED_IMPORTS, 'unexpected moved relocation')
                found[off] = (module(target), ordinal)
            struct.pack_into('<H', out, base+moved(off), moved(nxt))
            off = nxt
        struct.pack_into('<H', out, rec+2, moved(head))
    require(found == EXPECTED_IMPORTS, 'landing imports do not match')
    out[ne+8:ne+12] = b'\0'*4       # Modified image: NE checksum not supplied.
    return out

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('original', type=Path)
    p.add_argument('copy', type=Path)
    a = p.parse_args()
    try:
        out = corrected(a.original.read_bytes())
        with a.copy.open('xb') as f:
            f.write(out)
    except (OSError, ValueError, struct.error) as exc:
        p.exit(1, f'{p.prog}: {exc}\n')

if __name__ == '__main__':
    main()
