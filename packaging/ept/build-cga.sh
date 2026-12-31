#!/bin/sh
set -eu

# Lean with native overlay mode 4 is the sole distributed EPT runtime.
# Explicit Full and Small builds remain available for developers.
W16_PROFILE=${W16_PROFILE:-lean}
if [ "$W16_PROFILE" = full ]; then
    W16_NATIVE_OVL=${W16_NATIVE_OVL:-0}
else
    W16_NATIVE_OVL=${W16_NATIVE_OVL:-4}
fi
case "$W16_PROFILE:$W16_NATIVE_OVL" in
    full:0) W16_EPT_LOW_RAM=0; PROFILE_CFLAGS= ;;
    full:4|lean:4|small:4) W16_EPT_LOW_RAM=1; PROFILE_CFLAGS=-DW16_EPT_LOW_RAM ;;
    *) echo 'EPT supports lean:4 (default) or explicit developer full:0/full:4/small:4.' >&2; exit 2 ;;
esac
export W16_EPT_LOW_RAM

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
    # EPT's existing legacy recipe supplies the original immutable Pinball.
    # The low-memory release can also use the independently pinned new game.
    # Never replace the supplied bytes or silently change the EPT profile.
    LEGACY_PINBALL_SHA256=0c7f2b328be91bc729870d1a5a312290dc87e56dacd1d37e26fa8aa22ad450f7
    RELEASE_PINBALL_SHA256=3c1bc5a61ccd24b84e0ea0a1ba5cbc740cacb2f41780ccbe3fe47230d100c466
    LEAN_PINBALL_SHA256=09d249a81270caa00373adb5dcadaa112cb3eec6367d8fe0622bd16b4e7a2864
    test -s "$PINBALL_EXE"
    PINBALL_SHA256=$(sha256sum "$PINBALL_EXE")
    PINBALL_SHA256=${PINBALL_SHA256%% *}
    case "$W16_PROFILE:$W16_NATIVE_OVL:$PINBALL_SHA256" in
        full:0:$LEGACY_PINBALL_SHA256|*:4:$LEGACY_PINBALL_SHA256|*:4:$RELEASE_PINBALL_SHA256|lean:4:$LEAN_PINBALL_SHA256) ;;
        *) echo 'EPT: Pinball input does not match the selected verified package profile.' >&2; exit 2 ;;
    esac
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
# The distributed Lean runtime uses the negotiated packed 4-bit client.
# Keep developer Full/Small builds on their historical client and server
# configuration, particularly the fixed Full:0 native segment layout.
# CGA and external older servers retain compatible drawing fallbacks.
if [ "$W16_PROFILE" = lean ]; then
    PACKED4=1
    CLIENT="$WORK/vga"
else
    PACKED4=0
    CLIENT="$WORK/nanox"
fi
W16_PRIVATE_SOCKET=0 NANOX_PACKED4="$PACKED4" VGA_OUT="$WORK/vga" MWDIR="$MWDIR" ELKS_KBD=scancode NANOX_HEAP=0x2000 NANOX_REGIONS=0 NANOX_PACK_FONTS="$W16_EPT_LOW_RAM" sh scripts/build-nanox-vga.sh
W16_PRIVATE_SOCKET=0 NANOX_PACKED4="$PACKED4" NANOX_DISPLAY=tandy NANOX_STOCK_TANDY=1 VGA_OUT="$WORK/tandy" MWDIR="$MWDIR" ELKS_KBD=scancode ELKS_KBD_LAYOUT=tandy NANOX_HEAP=0x2000 NANOX_REGIONS=0 sh scripts/build-nanox-vga.sh
make -C src clean
make -C src -j"${JOBS:-2}" TOPDIR="$TOPDIR" MWDIR="$CLIENT" \
    W16_RM_CLIP=0 W16_RM_LARGE_WINDOWS=0 W16_RM_PATTERN_BRUSH=0 \
    W16_RM_RESOURCE_BITMAPS=0 W16_RM_RLE4=0 \
    W16_PROFILE="$W16_PROFILE" W16_NATIVE_OVL="$W16_NATIVE_OVL"
if test "$W16_NATIVE_OVL" = 4; then
    python3 tests/nativeovltest.py src/w16-ro.elf src/w16 5 "$W16_PROFILE"
fi
ia16-elf-gcc -mcmodel=small -melks-libc -march=i8086 -Os -Wall -Wextra -Werror \
    -mno-segment-relocation-stuff -ffunction-sections -fdata-sections -DELKS=1 -DUNIX=1 -DNDEBUG=1 \
    '-DMWCONFIG_FILE="mwconfig.elks"' -DMWPIXEL_FORMAT=MWPF_PALETTE \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    -I"$WORK/nanox/src/include" packaging/ept/w16run.c drivers/tandy-stock-check.c packaging/ept/video.S packaging/ept/mode.S "$WORK/nanox/libnano-X.a" \
    -Wl,--gc-sections -o "$WORK/w16run"
ia16-elf-gcc -mcmodel=small -melks-libc -march=i8086 -Os -Wall -Wextra -Werror \
    -mno-segment-relocation-stuff -ffunction-sections -fdata-sections -maout-heap=4096 -maout-stack=1024 \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    $PROFILE_CFLAGS packaging/ept/w16sel.c drivers/tandy-stock-check.c packaging/ept/video.S packaging/ept/mode.S \
    -Wl,--gc-sections -o "$WORK/w16sel"
set -- "$WORK/files" src/w16 "$WORK/nanox/nano-x" "$WORK/vga/nano-x" "$WORK/w16run" "$WORK/w16sel" \
    LICENSE dependencies/Microwindows-LICENSE
if [ -n "$PINBALL_EXE" ]; then
    set -- "$@" "$PINBALL_EXE"
fi
NX_TANDY="$WORK/tandy/nano-x" sh packaging/ept/stage-cga.sh "$@"
rm -rf -- "$OUT/files"
mv -- "$WORK/files" "$OUT/files"
