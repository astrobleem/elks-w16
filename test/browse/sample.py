"""Generate the preview's own 16x16 uncompressed four-colour BMP."""
import struct
import sys

width = height = 16
palette = bytes.fromhex("ffffff00 0055aa00 00880000 0000aa00")
rows = bytearray()
for y in range(height - 1, -1, -1):
    pixels = [1 + (x // 5) if 1 < x < 15 and 2 < y < 13 else 0
              for x in range(width)]
    rows.extend((a << 4) | b for a, b in zip(pixels[::2], pixels[1::2]))
offset = 14 + 40 + len(palette)
file_header = struct.pack("<2sIHHI", b"BM", offset + len(rows), 0, 0, offset)
dib_header = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 4, 0, len(rows),
                         2835, 2835, 4, 4)
with open(sys.argv[1], "wb") as out:
    out.write(file_header + dib_header + palette + rows)
