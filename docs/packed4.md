# Packed 4-bit graphics for W16

This optional real-mode ELKS build sends indexed scanlines to a matching
Nano-X server. It can run alongside the regular W16 installation. The
Win16 application has no access to the framebuffer or display ports.

## Try it

Use a local IBM PC console with a compatible display. Stop other Nano-X
sessions first. Copy W16P4.TAR to ELKS. As root, extract the archive
from the root directory using the actual path of the file.

```sh
cd /
tar xf /path/W16P4.TAR
```

The two installation paths are /bin/w16p4 and /lib/w16p4/. Keep both
from the same build. If either already exists, back up that preview
before replacing it. This archive leaves /bin/w16 and /lib/w16/ alone.
It contains a runtime, two servers, this guide and licenses. Supply
your own Win16 program. From a writable directory containing REVW16.EXE
run the following command.

```sh
w16p4 revw16.exe
```

In REV/88 select F4 then 4 for the Blown Big Block. Press T then F7.
Watch for idle puffs, then hold S and W together. Press G to try
traction control. F7 returns to the controls. Alt+F4 quits. The
graphics preview runs silently. It does not install W16SFX.

* The launcher detects VGA (640x480), EGA (640x350) and compatible
  onboard Tandy graphics (320x200). You can override detection with
  `export MODE=EGA`, `export MODE=VGA` or `export MODE=TANDY`.
  Choose only a mode the hardware and monitor support.
* For an onboard Tandy EX, SX or HX, follow the W16 display and memory
  guide first. Stock ELKS needs an actual 32 KiB reservation with
  `mem=608`, `xms=off` and no conflicting allocations. The server
  verifies both BIOS and live memory layout before using mode 9.
  Setting MODE cannot substitute for this reservation. Verify the live
  memory map. Some PC kernels ignore the mem setting in /bootopts.
  If the server refuses to run, keep the guard in place and use a
  kernel that reserves the display memory.
* Use ordinary W16 for CGA. This package does not target PCjr, PC-98,
  286 protected mode or a remote display. It uses the local US set-1
  scancode input path and the private socket /tmp/w16p4. The launcher
  refuses a busy W16 display. Close the other session before retrying.
* Check `meminfo -mf` if a program or a cold API bank cannot load.
  Close other programs. On a fresh login you can free the shell with
  `exec w16p4 revw16.exe`. This ends the login when the program exits.
  Use the ordinary w16 command to return to the existing installation.
  See "Low conventional memory" in README.md before changing boot options.

## Build from source

Use the IBM PC real-mode ELKS 0.9.2 toolchain and libc described in
docs/build.md. Start with Microwindows at commit
`ac1063aec73d341db04d5f08aa8eb601215a69bc`. Set TOPDIR and MWDIR to
absolute paths. Starting at the W16 source root, apply the three base
patches once to a fresh Microwindows checkout.

```sh
set -e
for name in dependencies/microwindows-tandy-pcjr.patch nanox-w16.patch nanox-tandyfast.patch
do
    patch --batch --forward -d "$MWDIR" -p1 < "$name"
done
sh scripts/build-packed4.sh
```

The script builds a matching medium-model client, checks the five
nonresident native banks and writes build/packed4/W16P4.TAR. It works
in a temporary directory. The default Small profile reserves an 8 KiB
native heap and leaves more conventional memory for the application.
For the wider API catalog build with
`W16_PROFILE=lean sh scripts/build-packed4.sh`. This replaces the preview
archive and needs more conventional memory at run time. The optional
display protocol is enabled with NANOX_PACKED4=1 and includes the
compact live-palette query. Normal builds are unchanged.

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

From the source root run the following host checks.

```sh
python3 tests/packed4test.py
python3 tests/bitmaptest.py
```

These compile the actual drawing code against memory-backed displays.
They check descriptor sizes, bounds, packet lengths, clipping, all
16 indices, row repeats, plane and bank addresses, odd source offsets,
palette changes and the fallback. To exercise the native copy loop, set
WATCOM to the Open Watcom v2 root and run the following commands.

```sh
sh test/packed4/build.sh
make host
./src/w16host -I test/packed4/P4CHECK.EXE
```

Copy P4CHECK.EXE to ELKS and run `w16p4 p4check.exe`. Expect four
striped bands at the top left. The guest checks pixels after Escape,
BitBlt, equal-size StretchBlt and an odd clipped copy. Press Alt+F4.
Success returns code zero. A return of 10 means the server did not
advertise the extension. See the REV/88 w16/README.md guest tests for
the ELKS disk setup.

On a disposable ELKS 0.9.2 disk, QEMU ran the Small build with REV/88
under VGA and EGA. The idle image matched every checked pixel outside
the animated vapor and instruments. P4CHECK returned zero on VGA.
Wonderland Royal Pinball from the W16 v0.1.3 package displayed the
table, accepted keys and closed cleanly. These are smoke tests.

For a separate memory check, the REV/88 test harness limited the PC
BIOS to 608 KiB, then 600 KiB. The guest memory map confirmed the cap.
Both runs used the VGA server, no XMS buffers, the minimal settings
from that disk's boot file and an exec launch. F7, garage save, recall,
preferences and return to login passed. This does not test Tandy BIOS,
its video RAM reservation, sound or real hardware speed. Physical
Tandy and CompuADD testing is pending.
