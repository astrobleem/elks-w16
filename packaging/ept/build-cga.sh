#!/bin/sh
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo 'usage: build-cga.sh PINNED_MICROWINDOWS_TARBALL [PINNED_PINBALL_EXE]' >&2
    exit 2
fi
case "$1" in
    /*) MW_ARCHIVE=$1 ;;
    *) MW_ARCHIVE=$PWD/$1 ;;
esac
PINBALL_EXE=
if [ "$#" -eq 2 ]; then
    case "$2" in
        /*) PINBALL_EXE=$2 ;;
        *) PINBALL_EXE=$PWD/$2 ;;
    esac
    # The Wonderland Royal Pinball build, supplied separately by the EPT FETCH step.
    PINBALL_SHA256=0c7f2b328be91bc729870d1a5a312290dc87e56dacd1d37e26fa8aa22ad450f7
    test -s "$PINBALL_EXE"
    printf '%s  %s\n' "$PINBALL_SHA256" "$PINBALL_EXE" | sha256sum --check --status
fi

: "${TOPDIR:=${ELKS:?set ELKS or TOPDIR to the configured ELKS source tree}}"
export TOPDIR
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
OUT=$ROOT/build/ept-cga
mkdir -p "$OUT"
WORK=$(mktemp -d "$OUT/work.XXXXXX")
trap 'rm -rf -- "$WORK"' EXIT
trap 'exit 1' HUP INT TERM
MWDIR=$WORK/microwindows
MW_REV=ac1063aec73d341db04d5f08aa8eb601215a69bc
MW_SHA256=742d02b64d089e57548e237f9093a641df6e85108d527cf19f4d688806d7a27a
test -f "$MW_ARCHIVE"
printf '%s  %s\n' "$MW_SHA256" "$MW_ARCHIVE" | sha256sum --check --status
mkdir -p "$MWDIR"
tar -xzf "$MW_ARCHIVE" -C "$MWDIR" --strip-components=1 \
    --no-same-owner --no-same-permissions "microwindows-$MW_REV"
for name in dependencies/microwindows-tandy-pcjr.patch nanox-w16.patch nanox-tandyfast.patch; do
    patch --batch --forward -d "$MWDIR" -p1 < "$name"
done
CGA_MODE=mono CGA_PAN=0 CGA_VWIDTH=640 CGA_VHEIGHT=300 ELKS_KBD=scancode \
    NANOX_HEAP=0x2000 NANOX_STARTUP_TRACE=0 W16_OPTIONAL_COM1=0 CGA_OUT="$WORK/nanox" MWDIR="$MWDIR" \
    sh scripts/build-nanox-cga.sh
VGA_OUT="$WORK/vga" MWDIR="$MWDIR" ELKS_KBD=scancode NANOX_HEAP=0x2000 NANOX_REGIONS=0     sh scripts/build-nanox-vga.sh
NANOX_DISPLAY=tandy NANOX_STOCK_TANDY=1 VGA_OUT="$WORK/tandy" MWDIR="$MWDIR" ELKS_KBD=scancode ELKS_KBD_LAYOUT=tandy NANOX_HEAP=0x2000 NANOX_REGIONS=0 sh scripts/build-nanox-vga.sh
make -C src clean
make -C src -j"${JOBS:-2}" TOPDIR="$TOPDIR" MWDIR="$WORK/nanox" \
    W16_RM_CLIP=0 W16_RM_LARGE_WINDOWS=0 W16_RM_PATTERN_BRUSH=0 \
    W16_RM_RESOURCE_BITMAPS=0 W16_RM_RLE4=0
ia16-elf-gcc -mcmodel=small -melks-libc -march=i8086 -Os -Wall -Wextra -Werror \
    -mno-segment-relocation-stuff -ffunction-sections -fdata-sections -DELKS=1 -DUNIX=1 -DNDEBUG=1 \
    '-DMWCONFIG_FILE="mwconfig.elks"' -DMWPIXEL_FORMAT=MWPF_PALETTE \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    -I"$WORK/nanox/src/include" packaging/ept/w16run.c drivers/tandy-stock-check.c packaging/ept/video.S packaging/ept/mode.S "$WORK/nanox/libnano-X.a" \
    -Wl,--gc-sections -o "$WORK/w16run"
ia16-elf-gcc -mcmodel=small -melks-libc -march=i8086 -Os -Wall -Wextra -Werror \
    -mno-segment-relocation-stuff -ffunction-sections -fdata-sections -maout-heap=4096 -maout-stack=1024 \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    packaging/ept/w16sel.c drivers/tandy-stock-check.c packaging/ept/video.S packaging/ept/mode.S \
    -Wl,--gc-sections -o "$WORK/w16sel"
set -- "$WORK/files" src/w16 "$WORK/nanox/nano-x" "$WORK/vga/nano-x" "$WORK/w16run" "$WORK/w16sel" \
    LICENSE dependencies/Microwindows-LICENSE
if [ -n "$PINBALL_EXE" ]; then
    set -- "$@" "$PINBALL_EXE"
fi
NX_TANDY="$WORK/tandy/nano-x" sh packaging/ept/stage-cga.sh "$@"
rm -rf -- "$OUT/files"
mv -- "$WORK/files" "$OUT/files"
