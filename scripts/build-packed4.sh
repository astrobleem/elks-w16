#!/bin/sh
# Build an isolated preview with a private socket. Inputs match build-nanox-vga.sh.
set -eu
: "${TOPDIR:?set TOPDIR to a built real-mode ELKS source tree}"
: "${MWDIR:?set MWDIR to Microwindows with the three baseline patches applied}"
TOPDIR=$(cd "$TOPDIR" && pwd)
MWDIR=$(cd "$MWDIR" && pwd)
export TOPDIR MWDIR
# Small leaves space for a large game plus the on-demand document bank.
# Lean enables the wider API set, including SetDIBitsToDevice.
profile=${W16_PROFILE:-small}
case "$profile" in
    small|lean) ;;
    *) echo "Select W16_PROFILE=small or lean" >&2; exit 2 ;;
esac
export PATH="${CROSSDIR:-$TOPDIR/cross}/bin:$TOPDIR/elks/tools/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$ROOT"
OUT="$ROOT/build/packed4"
mkdir -p "$OUT"
WORK=$(mktemp -d "$OUT/work.XXXXXX")
trap 'rm -rf -- "$WORK"' EXIT
trap 'exit 1' HUP INT TERM
export W16_EPT_LOW_RAM=1 NANOX_PACKED4=1 W16_PRIVATE_SOCKET=1
export ELKS_KBD=scancode NANOX_HEAP=0x2000 NANOX_REGIONS=0
VGA_OUT="$WORK/vga" NANOX_DISPLAY=vga NANOX_PACK_FONTS=1 sh scripts/build-nanox-vga.sh
VGA_OUT="$WORK/tandy" NANOX_DISPLAY=tandy NANOX_STOCK_TANDY=1 ELKS_KBD_LAYOUT=tandy \
    sh scripts/build-nanox-vga.sh

# Never link an older client or disturb the user's other W16 builds.
cp -R src scripts "$WORK/"
make -C "$WORK/src" W16_PROFILE="$profile" W16_NATIVE_OVL=4 clean
make -C "$WORK/src" -j"${JOBS:-2}" TOPDIR="$TOPDIR" MWDIR="$WORK/vga" \
    W16_RM_CLIP=0 W16_RM_LARGE_WINDOWS=0 W16_RM_PATTERN_BRUSH=0 \
    W16_RM_RESOURCE_BITMAPS=0 W16_RM_RLE4=0 W16_PROFILE="$profile" W16_NATIVE_OVL=4 W16_NE_HEAP=0x2000
python3 tests/nativeovltest.py "$WORK/src/w16-ro.elf" "$WORK/src/w16" 5 "$profile"
ia16-elf-gcc -mcmodel=small -melks-libc -march=i8086 -Os -Wall -Wextra -Werror \
    -mno-segment-relocation-stuff -ffunction-sections -fdata-sections \
    -maout-heap=4096 -maout-stack=1024 \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    packaging/ept/packed4.c drivers/tandy-stock-check.c packaging/ept/video.S \
    packaging/ept/mode.S -Wl,--gc-sections -o "$WORK/w16p4"

DEST="$WORK/files"
install -D -m755 "$WORK/w16p4" "$DEST/bin/w16p4"
install -D -m755 "$WORK/src/w16" "$DEST/lib/w16p4/w16"
install -D -m755 "$WORK/vga/nano-x" "$DEST/lib/w16p4/nx-vga"
install -D -m755 "$WORK/tandy/nano-x" "$DEST/lib/w16p4/nx-tandy"
install -D -m644 LICENSE "$DEST/lib/w16p4/W16-LIC"
install -D -m644 dependencies/Microwindows-LICENSE "$DEST/lib/w16p4/NX-LIC"
install -D -m644 docs/packed4.md "$DEST/lib/w16p4/readme.txt"
printf '\nThis archive uses the %s profile.\n' "$profile" >> "$DEST/lib/w16p4/readme.txt"
tar --format=ustar --owner=0 --group=0 -cf "$WORK/W16P4.TAR" -C "$DEST" bin/w16p4 lib/w16p4
mv "$WORK/W16P4.TAR" "$OUT/W16P4.TAR"
printf 'Preview in %s/W16P4.TAR\n' "$OUT"
