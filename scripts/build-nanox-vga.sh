#!/bin/sh
# ELKS_KBD=scancode opts into US set-1 on stock CONFIG_KEYBOARD_SCANCODE kernels; default tty.
# Isolated VGA build, or opt-in Tandy mode 09h with a reservation-capable kernel.
# TOPDIR=built-elks MWDIR=baseline-patched-microwindows sh scripts/build-nanox-vga.sh
# NANOX_REGIONS=1 opts into dynamic clipping regions.
# NANOX_PACKED4=1 enables the optional 16-color indexed row protocol.
# NANOX_DISPLAY=tandy selects 320x200x16. NANOX_PMR_DIR is optional and
# points to the recovered Nano-X PMR adapter's src/drivers directory.
# NANOX_HEAP=0xfff0 selects ELKS's maximum-heap sentinel; default is 32 KiB.
set -eu
: "${TOPDIR:?set TOPDIR to a configured and built ELKS tree}"
: "${MWDIR:?set MWDIR to the checkout with the three baseline patches applied}"
TOPDIR=$(cd "$TOPDIR" && pwd)
MWDIR=$(cd "$MWDIR" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
# NANOX_TARGET is the compact Tandy pilot's name for the same selector.
if test -n "${NANOX_TARGET:-}" && test -n "${NANOX_DISPLAY:-}" && test "$NANOX_TARGET" != "$NANOX_DISPLAY"; then
    printf 'NANOX_TARGET and NANOX_DISPLAY select different outputs\n' >&2; exit 2
fi
case "${NANOX_TARGET:-${NANOX_DISPLAY:-vga}}" in
    vga) DEFAULT_HEAP=0x8000; SCREEN_TANDY=n; LABEL="VGA 640x480"; DEFAULT_OUT="$ROOT/build/nanox-vga";;
    tandy) DEFAULT_HEAP=0x2000; SCREEN_TANDY=y; LABEL="Tandy 320x200"; DEFAULT_OUT="$ROOT/build/nanox-tandy";;
    *) printf 'NANOX_DISPLAY must be vga or tandy\n' >&2; exit 1;;
esac
OUT=${VGA_OUT:-$DEFAULT_OUT}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
export TOPDIR
export PATH="${CROSSDIR:-$TOPDIR/cross}/bin:$TOPDIR/elks/tools/bin:$PATH"
CC=${CC:-ia16-elf-gcc}
AR=${AR:-ia16-elf-ar}
NANOX_HEAP=${NANOX_HEAP:-$DEFAULT_HEAP}
NANOX_REGIONS=${NANOX_REGIONS:-0}
case "$NANOX_REGIONS" in
    0|1) ;;
    *) printf 'NANOX_REGIONS must be 0 or 1\n' >&2; exit 1 ;;
esac
command -v "$CC" >/dev/null
command -v "$AR" >/dev/null
test -f "$TOPDIR/.config"
if test "$SCREEN_TANDY" = y && test "${NANOX_STOCK_TANDY:-0}" = 1; then
    TANDY_FLAGS=-DSCREEN_TANDY=1
    TANDY_LOCAL=
elif test "$SCREEN_TANDY" = y; then
    grep -q 'define MEM_GETTANDY' "$TOPDIR/elks/include/linuxmt/mem.h"
    TANDY_FLAGS='-DSCREEN_TANDY=1 -DMEM_GETPCJR=15'
    TANDY_LOCAL=-DMEM_GETPCJR=15
else
    TANDY_FLAGS=
    TANDY_LOCAL=
fi
if test -n "${NANOX_PMR_DIR:-}" && test "$SCREEN_TANDY" != y; then
    printf 'The PMR adapter is only supported in the Tandy build\n' >&2
    exit 1
fi
test -f "$MWDIR/src/drivers/scr_tandy.c"
grep -q GR_MODE_EXCLUDEENDPOINT "$MWDIR/src/include/nano-X.h"
grep -q rowoff_init "$MWDIR/src/drivers/tandy4.c"
# Build in a new copy: never patch or reuse objects from the caller's live tree.
WORK=$(mktemp -d "$OUT/work.XXXXXX")
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
cp -R "$MWDIR/src" "$WORK/src"
# The preview package must not connect to, or unlink, the system socket.
if test "${W16_PRIVATE_SOCKET:-0}" = 1; then
    grep -Fq '"/tmp/nxsock"' "$WORK/src/include/nano-X.h"
    socket=/tmp/w16pv
    if test "${NANOX_PACKED4:-0}" = 1; then socket=/tmp/w16p4; fi
    sed -i "s@/tmp/nxsock@$socket@" "$WORK/src/include/nano-X.h"
fi
# Normalize already-applied extensions in reverse dependency order, then verify
# and apply all forward. Partial/conflicting patch sets fail rather than guessing.
for name in nanox-checkevent.patch nanox-childclip.patch nanox-capturepixels.patch nanox-screenand.patch nanox-readpixel.patch; do
    patchfile="$ROOT/patches/$name"
    if patch --force --reverse --dry-run -d "$WORK" -p1 < "$patchfile" >/dev/null 2>&1; then
        patch --force --reverse -d "$WORK" -p1 < "$patchfile"
    fi
done
for name in nanox-readpixel.patch nanox-screenand.patch nanox-capturepixels.patch nanox-childclip.patch nanox-checkevent.patch; do
    patchfile="$ROOT/patches/$name"
    if ! patch --batch --forward --dry-run -d "$WORK" -p1 < "$patchfile" >/dev/null 2>&1; then
        printf 'Cannot apply or verify %s; refusing an incompatible checkout\n' "$name" >&2
        exit 1
    fi
    patch --batch --forward -d "$WORK" -p1 < "$patchfile"
done
if test "${NANOX_PALETTE16:-0}" = 1 || test "${NANOX_PACKED4:-0}" = 1; then
    patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-palette16.patch"
fi
if test "${NANOX_PACKED4:-0}" = 1; then
    patch --fuzz=0 --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-packed4.patch"
fi
if test "${NANOX_VGA_WORDMASK:-0}" = 1 && test "$SCREEN_TANDY" = n; then
    patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-vga-wordmask.patch"
fi
ROOT="$ROOT" MWDIR="$WORK" sh "$ROOT/scripts/nanox-autostart.sh"
ROOT="$ROOT" MWDIR="$WORK" ELKS_KBD="${ELKS_KBD:-tty}" sh "$ROOT/scripts/elks-keyboard.sh"
if test "$SCREEN_TANDY" = n && test "${ELKS_KBD:-tty}" = scancode; then
    patchfile="$ROOT/patches/nanox-vga-raw-lock.patch"
    if ! patch --fuzz=0 --force --reverse --dry-run -d "$WORK" -p1 < "$patchfile" >/dev/null 2>&1; then
        patch --fuzz=0 --batch --forward -d "$WORK" -p1 < "$patchfile"
    fi
fi
if test "${W16_OPTIONAL_COM1:-0}" = 1; then
    patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-ept-com1-optional.patch"
fi
if test "${W16_EPT_LOW_RAM:-0}" = 1; then
    ROOT="$ROOT" MWDIR="$WORK" sh "$ROOT/scripts/nanox-startup-fixes.sh"
fi
# Keep the ordinary low-memory path unchanged. Switch both server and
# medium client at once; region requests are compiled out of both by default.
if test "$NANOX_REGIONS" = 1; then
    grep -Eq '^#define DYNAMICREGIONS[[:space:]]+0[[:space:]]' "$WORK/src/include/mwconfig.elks"
    sed -i -E 's/^#define DYNAMICREGIONS[[:space:]]+0/#define DYNAMICREGIONS      1/' "$WORK/src/include/mwconfig.elks"
    sed -i -e 's@engine/devclip1.o@engine/devclip2.o engine/devrgn.o engine/devrgn2.o@' \
        -e 's@nanox/srvclip1.o@nanox/srvclip2.o@' "$WORK/src/Makefile.elks"
    grep -Eq '^#define DYNAMICREGIONS[[:space:]]+1[[:space:]]' "$WORK/src/include/mwconfig.elks"
fi
if test -n "${NANOX_PMR_DIR:-}"; then
    for src in elks_pmr.c elks_pmr.h mou_pmr.c; do
        cp "$NANOX_PMR_DIR/$src" "$WORK/src/drivers/$src"
    done
    grep -q '^DRIVERS += drivers/mou_ser.o drivers/kbd_tty.o$' "$WORK/src/Makefile.elks"
    sed -i 's@drivers/mou_ser.o drivers/kbd_tty.o@drivers/mou_pmr.o drivers/elks_pmr.o drivers/kbd_tty.o@' \
        "$WORK/src/Makefile.elks"
    patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-pmr-poll.patch"
fi
# EPT's stock Tandy variant requires the genuine onboard BIOS and a
# verified live reservation; do not use a legacy ioctl number on stock ELKS.
# Package mode 4 reuses the lossless stock Tandy glyph representation.
if test "$SCREEN_TANDY" = n && test "${NANOX_PACK_FONTS:-0}" = 1; then
    python3 "$ROOT/scripts/pack-nanox-fonts.py" "$WORK/src"
fi
if test "$SCREEN_TANDY" = y && test "${NANOX_STOCK_TANDY:-0}" = 1; then
    cp "$ROOT/drivers/tandy-stock-check.c" "$WORK/src/drivers/tandycheck.c"
    cp "$ROOT/packaging/ept/mode.S" "$WORK/src/drivers/tandy-mode.S"
    cp "$ROOT/packaging/ept/video.S" "$WORK/src/drivers/tandy-video.S"
    python3 "$ROOT/scripts/pack-nanox-fonts.py" "$WORK/src"
    python3 - "$WORK/src" <<'PYTANDY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
f=p/'drivers/scr_tandy.c'
s=f.read_text()
a=s.index('/* Require kernel evidence, never an environment-variable assertion. */')
b=s.index('/* The text console shares TANDY video RAM.',a)
s=s[:a]+'''/* Stock Tandy: require the live allocator exclusion before touching VRAM. */
    extern int tandy_stock_reserved(void);
    if (!tandy_stock_reserved()) {
        (void)write(2, "Tandy: verified 32K video reservation required (boot mem=608)\\n",
                    sizeof("Tandy: verified 32K video reservation required (boot mem=608)\\n") - 1);
        return NULL;
    }
    tandy_screen_segment = 0x9800;

    '''+s[b:]
# Native Nano-X already writes diagnostics directly; keep both literal
# error messages and every hardware/console condition, without stdio state.
old='fprintf(stderr, "Tandy: BIOS did not enter mode 09h\\n");'
assert s.count(old)==1
s=s.replace(old,'(void)write(2, "Tandy: BIOS did not enter mode 09h\\n", sizeof("Tandy: BIOS did not enter mode 09h\\n") - 1);')
f.write_text(s)
f=p/'Makefile.elks'
s=f.read_text()
old='DRIVERS += drivers/scr_tandy.o drivers/tandy4.o'
assert s.count(old)==1
f.write_text(s.replace(old,old+' drivers/tandycheck.o drivers/tandy-mode.o drivers/tandy-video.o'))
PYTANDY
fi
# Baseline hardcodes 8 KiB; change only our disposable copy to accept an override.
sed 's/-maout-heap=0x2000/-maout-heap=$(NANOX_HEAP)/g' "$WORK/src/Makefile.elks" > "$WORK/src/Makefile.vga"
# Empty PC98 is essential: upstream uses ifdef, so even CONFIG_ARCH_PC98=n selects it.
make -C "$WORK/src" -f Makefile.vga CONFIG_ARCH_PC98= SCREEN_TANDY="$SCREEN_TANDY" SCREEN_CGA=n LOCALFLAGS="$TANDY_LOCAL" clean
make -C "$WORK/src" -f Makefile.vga CONFIG_ARCH_PC98= SCREEN_TANDY="$SCREEN_TANDY" SCREEN_CGA=n LOCALFLAGS="$TANDY_LOCAL" \
    ELKS_KBD="${ELKS_KBD:-tty}" NANOX_HEAP="$NANOX_HEAP" bin/nano-x
mkdir -p "$WORK/medium"
for source in nanox/client.c nanox/nxproto.c nanox/nxutil.c drivers/osdep.c; do
    object="$WORK/medium/$(basename "$source" .c).o"
    "$CC" -mcmodel=medium -melks-libc -mregparmcall -march=i8086 -Os \
        -ffunction-sections -fdata-sections \
        -DELKS=1 -DUNIX=1 -DNDEBUG=1 -DNONETWORK=0 $TANDY_FLAGS \
        '-DMWCONFIG_FILE="mwconfig.elks"' -DMWPIXEL_FORMAT=MWPF_PALETTE \
        -DSCREEN_PIXTYPE=MWPF_PALETTE \
        -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
        -I"$WORK/src/include" -I"$WORK/src/elksdrivers" -c -o "$object" "$WORK/src/$source"
done
"$CC" -mcmodel=medium -melks-libc -mregparmcall -march=i8086 -Os \
    -c -o "$WORK/medium/nanoxabi.o" "$ROOT/src/nanoxabi.c"
"$AR" rcs "$WORK/medium/libnano-X-medium.a" "$WORK/medium/client.o" \
    "$WORK/medium/nxproto.o" "$WORK/medium/nxutil.o" "$WORK/medium/osdep.o" "$WORK/medium/nanoxabi.o"
cp "$WORK/src/bin/nano-x" "$OUT/nano-x"
cp "$WORK/medium/libnano-X-medium.a" "$OUT/libnano-X-medium.a"
# The caller can compile w16 against these negotiated API declarations.
mkdir -p "$OUT/src/include" "$OUT/src/lib"
cp -R "$WORK/src/include/." "$OUT/src/include/"
cp "$OUT/libnano-X-medium.a" "$OUT/src/lib/libnano-X-medium.a"
mkdir -p "$OUT/src/fonts/compiled"
# The W16 raster packer consumes the original glyph table. The optional
# server packer has already replaced this file in its disposable copy.
cp "$MWDIR/src/fonts/compiled/winFreeSansSerif11x13.c" "$OUT/src/fonts/compiled/"
printf '\n%s server: %s/nano-x\nMedium client: %s/libnano-X-medium.a\n' "$LABEL" "$OUT" "$OUT"
printf 'Build w16 with MWDIR=%s (matching headers and medium archive).\n' "$OUT"
