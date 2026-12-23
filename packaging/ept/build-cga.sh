#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
    echo 'usage: build-cga.sh PINNED_MICROWINDOWS_TARBALL' >&2
    exit 2
fi
case "$1" in
    /*) MW_ARCHIVE=$1 ;;
    *) MW_ARCHIVE=$PWD/$1 ;;
esac

: "${TOPDIR:=${ELKS:?set ELKS or TOPDIR to the configured ELKS source tree}}"
: "${WATCOM:?set WATCOM to the Open Watcom v2 directory}"
export TOPDIR WATCOM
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
make -C src clean
make -C src -j"${JOBS:-2}" TOPDIR="$TOPDIR" MWDIR="$WORK/nanox" \
    W16_RM_CLIP=0 W16_RM_LARGE_WINDOWS=0 W16_RM_PATTERN_BRUSH=0 \
    W16_RM_RESOURCE_BITMAPS=0 W16_RM_RLE4=0
sh test/dlgtest/build.sh
sh packaging/ept/stage-cga.sh "$WORK/files" src/w16 "$WORK/nanox/nano-x" \
    test/dlgtest/DLGTEST.EXE LICENSE dependencies/Microwindows-LICENSE
rm -rf -- "$OUT/files"
mv -- "$WORK/files" "$OUT/files"
