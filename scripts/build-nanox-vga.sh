#!/bin/sh
# ELKS_KBD=scancode opts into US set-1 on stock CONFIG_KEYBOARD_SCANCODE kernels; default tty.
# Optional isolated VGA build. NANOX_TARGET=tandy selects the compact Tandy pilot.
# TOPDIR=built-elks MWDIR=baseline-patched-microwindows sh scripts/build-nanox-vga.sh
# NANOX_HEAP=0xfff0 selects ELKS's maximum-heap sentinel; default is 32 KiB.
# NANOX_REGIONS=1 builds the real dynamic clip engine for W16_PM_SCREEN_REGION=1.
# NANOX_CLIP_QUERY=1 adds read-only queries of that engine's effective clip.
# NANOX_PM_DIRECT=y selects the direct PM backend in a checkout that supports it.
set -eu
: "${TOPDIR:?set TOPDIR to a configured and built ELKS tree}"
: "${MWDIR:?set MWDIR to the checkout with the three baseline patches applied}"
TOPDIR=$(cd "$TOPDIR" && pwd)
MWDIR=$(cd "$MWDIR" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
case "${NANOX_TARGET:-vga}" in
    vga) tandy=n; tandy_cflags=; screen='VGA 640x480'; dir=nanox-vga; heap=0x8000 ;;
    tandy) tandy=y; tandy_cflags=-DSCREEN_TANDY=1; screen='Tandy 320x200'; dir=nanox-tandy; heap=0x2000 ;;
    *) printf 'NANOX_TARGET must be vga or tandy\n' >&2; exit 2 ;;
esac
OUT=${VGA_OUT:-$ROOT/build/$dir}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
export TOPDIR
export PATH="${CROSSDIR:-$TOPDIR/cross}/bin:$TOPDIR/elks/tools/bin:$PATH"
CC=${CC:-ia16-elf-gcc}
AR=${AR:-ia16-elf-ar}
NANOX_HEAP=${NANOX_HEAP:-$heap}
NANOX_REGIONS=${NANOX_REGIONS:-0}
NANOX_CLIP_QUERY=${NANOX_CLIP_QUERY:-0}
NANOX_PM_DIRECT=${NANOX_PM_DIRECT:-n}
case "$NANOX_REGIONS" in 0|1) ;; *) echo 'NANOX_REGIONS must be 0 or 1' >&2; exit 1 ;; esac
case "$NANOX_CLIP_QUERY:$NANOX_REGIONS" in 0:*|1:1) ;; *) echo 'NANOX_CLIP_QUERY=1 requires NANOX_REGIONS=1' >&2; exit 1 ;; esac
case "$NANOX_PM_DIRECT" in
    n) ;;
    y) test "$tandy" = n && grep -q VGA_PM_DIRECT "$MWDIR/src/Makefile.elks" &&
       grep -q SEL_GRAPHICS "$TOPDIR/elks/include/arch/segment.h" || {
           echo 'NANOX_PM_DIRECT requires the VGA target, direct VGA driver and matching ELKS PM headers' >&2; exit 1;
       } ;;
    *) echo 'NANOX_PM_DIRECT must be n or y' >&2; exit 1 ;;
esac
command -v "$CC" >/dev/null
command -v "$AR" >/dev/null
test -f "$TOPDIR/.config"
test -f "$MWDIR/src/drivers/scr_tandy.c"
grep -q GR_MODE_EXCLUDEENDPOINT "$MWDIR/src/include/nano-X.h"
grep -q rowoff_init "$MWDIR/src/drivers/tandy4.c"
# Build in a new copy: never patch or reuse objects from the caller's live tree.
WORK=$(mktemp -d "$OUT/work.XXXXXX")
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
cp -R "$MWDIR/src" "$WORK/src"
# Normalize already-applied extensions in reverse dependency order, then verify
# and apply all forward. Partial/conflicting patch sets fail rather than guessing.
for name in nanox-childclip.patch nanox-capturepixels.patch nanox-screenand.patch nanox-readpixel.patch; do
    patchfile="$ROOT/patches/$name"
    if patch --force --reverse --dry-run -d "$WORK" -p1 < "$patchfile" >/dev/null 2>&1; then
        patch --force --reverse -d "$WORK" -p1 < "$patchfile"
    fi
done
for name in nanox-readpixel.patch nanox-screenand.patch nanox-capturepixels.patch nanox-childclip.patch; do
    patchfile="$ROOT/patches/$name"
    if ! patch --batch --forward --dry-run -d "$WORK" -p1 < "$patchfile" >/dev/null 2>&1; then
        printf 'Cannot apply or verify %s; refusing an incompatible checkout\n' "$name" >&2
        exit 1
    fi
    patch --batch --forward -d "$WORK" -p1 < "$patchfile"
done
ROOT="$ROOT" MWDIR="$WORK" sh "$ROOT/scripts/nanox-autostart.sh"
ROOT="$ROOT" MWDIR="$WORK" ELKS_KBD="${ELKS_KBD:-tty}" sh "$ROOT/scripts/elks-keyboard.sh"
# Baseline hardcodes 8 KiB; change only our disposable copy to accept an override.
sed 's/-maout-heap=0x2000/-maout-heap=$(NANOX_HEAP)/g' "$WORK/src/Makefile.elks" > "$WORK/src/Makefile.vga"
if [ "$NANOX_REGIONS" = 1 ]; then
    patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-screen-region.patch"
    if [ "$NANOX_CLIP_QUERY" = 1 ]; then
        patch --batch --forward -d "$WORK" -p1 < "$ROOT/patches/nanox-clip-query.patch"
    fi
    sed -i -E 's/(#define[[:space:]]+DYNAMICREGIONS[[:space:]]+)0/\1 1/' "$WORK/src/include/mwconfig.elks"
    sed -i -e 's@nanox/srvclip1\.o@nanox/srvclip2.o@g' \
           -e 's@engine/devclip1\.o@engine/devclip2.o engine/devrgn.o@g' "$WORK/src/Makefile.vga"
    grep -q '^#define[[:space:]]\+DYNAMICREGIONS[[:space:]]\+1' "$WORK/src/include/mwconfig.elks"
    grep -q 'nanox/srvclip2\.o' "$WORK/src/Makefile.vga"
    grep -q 'engine/devrgn\.o' "$WORK/src/Makefile.vga"
fi
# Empty PC98 is essential: upstream uses ifdef, so even CONFIG_ARCH_PC98=n selects it.
make -C "$WORK/src" -f Makefile.vga CONFIG_ARCH_PC98= SCREEN_TANDY="$tandy" SCREEN_CGA=n clean
make -C "$WORK/src" -f Makefile.vga CONFIG_ARCH_PC98= SCREEN_TANDY="$tandy" SCREEN_CGA=n \
    VGA_PM_DIRECT="$NANOX_PM_DIRECT" ELKS_KBD="${ELKS_KBD:-tty}" NANOX_HEAP="$NANOX_HEAP" bin/nano-x
mkdir -p "$WORK/medium"
for source in nanox/client.c nanox/nxproto.c nanox/nxutil.c drivers/osdep.c; do
    object="$WORK/medium/$(basename "$source" .c).o"
    "$CC" -mcmodel=medium -melks-libc -mregparmcall -march=i8086 -Os \
        -ffunction-sections -fdata-sections \
        -DELKS=1 -DUNIX=1 -DNDEBUG=1 -DNONETWORK=0 $tandy_cflags \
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
cp "$WORK/src/fonts/compiled/winFreeSansSerif11x13.c" "$OUT/src/fonts/compiled/"
printf '\n%s server: %s/nano-x\nMedium client: %s/libnano-X-medium.a\n' "$screen" "$OUT" "$OUT"
printf 'Build w16 with MWDIR=%s (matching headers and medium archive).\n' "$OUT"
