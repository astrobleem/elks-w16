# Packed 4-bit graphics for W16

The standard Lean W16 release includes indexed scanline acceleration on
the matching 16-color Nano-X servers. The runtime negotiates the display
capability automatically. This is part of the ordinary `w16` command,
not a separate runtime, launcher, socket or download.

## Run

Install the current [W16 release archive](../README.md#install) or the
updated EPT package. Run compatible Win16 applications as usual:

```sh
w16 revw16.exe
```

The launcher detects VGA, EGA, CGA or onboard Tandy graphics. VGA, EGA
and supported Tandy 16-color servers can advertise the packed protocol.
CGA and older compatible Nano-X servers do not advertise it; ordinary
GDI bitmap operations continue through their existing paths. Audio uses
the same normal W16 services. There is no separate silent graphics build.

Tandy EX/SX/HX still requires the [live 32 KiB video-memory
reservation](technical.md#tandy-exsxhx). The matching server refuses an
unsafe reservation or incompatible BIOS; do not bypass the guard. A mode
override cannot substitute for that reservation. Physical Tandy
performance for this integrated path has not yet been verified.

## Build from source

Use the ordinary Lean release build described in the
[build guide](build.md). The packaged VGA and Tandy servers enable
`NANOX_PACKED4=1`; the ordinary medium-model client is linked with the
matching protocol. The bundled CGA server remains unchanged.

The older isolated private-socket builder is retained only as a source
development fixture. It is not needed for the release or for application
testing; use the standard package and the standard launcher.

## Using the ordinary bitmap APIs

Large opaque 4-bit SRCCOPY operations to a window can use the indexed
path automatically. BitBlt and equal-size StretchBlt use the live
16-color device palette. The Lean profile also includes SetDIBitsToDevice.
The current size threshold is 64 by 4 pixels. The mapper preserves the
first match on an RGB-distance tie. Other raster operations, small
copies, other depths and displays lacking the capability keep their
existing paths. There is no new requirement for ordinary programs.

## Using pre-indexed pixels

An application that already knows the device indices can send a strip
through the existing Win16 GDI Escape entry point. Query support on a
window DC in MM_TEXT first. Repaint through ordinary GDI if the query or
a later transfer fails. The following example uses a 16-bit compiler
with 16-bit shorts and four-byte far pointers.

```c
#include <windows.h>
#define W16_PACKED4 0x5744
typedef struct {
    short left, top;
    WORD width, rows, pitch;
    unsigned char sx, sy;
    const unsigned char FAR *bits;
} Packed4;
typedef char check_size[sizeof(Packed4) == 16 ? 1 : -1];

static int supports_rows(HDC dc)
{
    WORD code = W16_PACKED4;
    return Escape(dc, QUERYESCSUPPORT, 2, (LPCSTR)&code, NULL) > 0;
}

/* Show a 320-pixel row from the top of a packed surface. */
static int show_row(HDC dc, const unsigned char FAR *bits)
{
    Packed4 b;
    b.left = b.top = 0;
    b.width = 320;
    b.rows = 1;
    b.pitch = 160;
    b.sx = b.sy = 1;
    b.bits = bits;
    return Escape(dc, W16_PACKED4, sizeof(b), (LPCSTR)&b, NULL) > 0;
}
```

The descriptor is little-endian. Supply a high nibble first, top-down
device-indexed source. For odd widths the last low nibble is ignored.
Pitch is the byte distance between source rows and must cover a row.
Keep the descriptor and the complete source span each inside one
real-mode segment. A span is at most 65,535 bytes. Horizontal scale is
1 or 2, vertical scale is 1 through 4, and the scaled rectangle must
fit within 640 by 480 before clipping. Only opaque COPY is supported.
Colors are physical indices into the current palette, independent of
logical palettes. A successful Escape means the rows were submitted.
Delivery is asynchronous and makes no guarantee that covered pixels
are visible.

The server advertises GR_MODE_HAVE_PACKED4 (0x8000) only on matching
16-color displays. Request 128 carries a 16-byte header and at most
320 bytes of pixels. A fully visible aligned row goes to the active
driver. The server handles clipping, occlusion and cursor restoration.
Tandy rows use the verified interleaved banks. EGA and VGA rows use the
four color planes and restore write enables afterward.

## Verification

From the source root run the following host checks:

```sh
python3 tests/packed4test.py
python3 tests/bitmaptest.py
```

These compile the actual drawing code against memory-backed displays.
They cover descriptor sizes, bounds, packet lengths, clipping, all
16 indices, row repeats, plane and bank addresses, odd source offsets,
palette changes and the fallback. To exercise the native copy loop, set
WATCOM to the Open Watcom v2 root and build the sample:

```sh
sh test/packed4/build.sh
make host
./src/w16host -I test/packed4/P4CHECK.EXE
```

Copy P4CHECK.EXE to ELKS and use `w16 p4check.exe` on a matching
16-color display. The guest checks pixels after Escape, BitBlt,
equal-size StretchBlt and an odd clipped copy. Press Alt+F4.
Success returns code zero. A return of 10 means the server did not
advertise the extension, as expected on an older or CGA server;
ordinary programs still use the compatible fallback.

The integrated Lean build was exercised on real-mode QEMU with the
ordinary automatically selected VGA server and with an older VGA
server at the same path. Both rendered every checked pixel of a dense
319×56 bitmap identically. In a fixed guest instruction-clock run,
32 copies were about 2.9 times faster on the packed server than the
fallback. This is an emulated relative measurement, not timing on a
physical 8088. The current Wonderland Royal Pinball also passed gameplay
and clean exit on both the normal and reduced-memory VGA fixtures.
