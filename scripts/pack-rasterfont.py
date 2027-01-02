#!/usr/bin/env python3
"""Losslessly pack Nano-X's original proportional system font for near storage."""
import re
import sys
from pathlib import Path
source = Path(sys.argv[1]).read_text(encoding='latin1')
source = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
def array(name):
    match = re.search(r'\b' + name + r'\[\]\s*=\s*\{([^}]+)\}', source)
    if not match:
        raise SystemExit('Unsupported Nano-X system font array: ' + name)
    return [int(v.strip(), 0) for v in match[1].split(',') if v.strip()]
rows = array('winFreeSansSerif11x13_bits')
widths = array('winFreeSansSerif11x13_width')
if len(widths) != 224 or len(rows) != 224 * 13 or not all(0 < w <= 16 for w in widths):
    raise SystemExit('Unsupported Nano-X system font dimensions')
# Each glyph is a contiguous bit string. Exact duplicates and contained
# strings can share their offsets, and adjacent glyphs can overlap their
# identical tail/head bits. Runtime row decoding remains unchanged.
glyphs = []
for ch, width in enumerate(widths):
    glyph = []
    for row in rows[ch * 13:(ch + 1) * 13]:
        if row & ((1 << (16 - width)) - 1):
            raise SystemExit('Font ink extends beyond glyph width')
        glyph.extend(str((row >> (15 - x)) & 1) for x in range(width))
    glyphs.append(''.join(glyph))

unique = list(dict.fromkeys(glyphs))
strings = [g for g in unique if not any(g != h and g in h for h in unique)]

def overlap(a, b):
    return next((n for n in range(min(len(a), len(b)), 0, -1)
                 if a.endswith(b[:n])), 0)

# Choose strongest suffix/prefix edges first, without forming cycles.
# The original glyph order breaks ties, so repeated generation is exact.
edges = sorted((-overlap(a, b), i, j)
               for i, a in enumerate(strings)
               for j, b in enumerate(strings) if i != j)
paths = {i: [i] for i in range(len(strings))}
owner = list(range(len(strings)))
starts = set(paths)
ends = set(paths)
for negative, i, j in edges:
    if not negative:
        break
    if i not in ends or j not in starts or owner[i] == owner[j]:
        continue
    x, y = owner[i], owner[j]
    replaced = paths.pop(y)
    paths[x].extend(replaced)
    ends.remove(i)
    starts.remove(j)
    for h in replaced:
        owner[h] = x

stream = ''
for path in paths.values():
    part = strings[path[0]]
    for i, j in zip(path, path[1:]):
        part += strings[j][overlap(strings[i], strings[j]):]
    stream += part
offsets = [stream.index(glyph) for glyph in glyphs]
bits = [int(bit) for bit in stream]
packed = bytearray((len(bits) + 7) // 8 + 2)
for pos, bit in enumerate(bits):
    packed[pos // 8] |= bit << (7 - pos % 8)
# Verify the exact runtime decoding formula against every original font row.
for ch, width in enumerate(widths):
    for y in range(13):
        pos = offsets[ch] + width * y
        at = pos // 8
        value = ((packed[at] << 16) | (packed[at+1] << 8) | packed[at+2]) >> (8-pos%8)
        assert (value & (0xffff << (16-width)) & 0xffff) == rows[ch*13+y]
def emit(typ, name, values):
    print('static const ' + typ + ' W16_RO_FAR ' + name + '[] = {')
    for i in range(0, len(values), 16):
        print(' ' + ','.join(str(v) for v in values[i:i+16]) + ',')
    print('};')
print('/* Generated from Nano-X winFreeSansSerif11x13, MPL (c) 1999 darran@rimron.co.uk. */')
emit('unsigned char', 'font_width', widths)
emit('unsigned short', 'font_offset', offsets)
emit('unsigned char', 'font_packed', packed)
