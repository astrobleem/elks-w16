#!/bin/sh
# Build the opt-in VGA pair using ept-build's toolchains; touch no guest files.
set -eu
: "${TOPDIR:?Set TOPDIR to the configured ELKS checkout}"
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
OUT="$ROOT/build/ept"
mkdir -p "$OUT"
# The default input is the precise upstream tree described in docs/build.md.
# For offline builder validation, MWDIR may select the same baseline patched tree.
MW_REV=ac1063aec73d341db04d5f08aa8eb601215a69bc
if test -z "${MWDIR:-}"; then
    MWDIR="$OUT/microwin"
    if ! test -d "$MWDIR/.git"; then
        mkdir -p "$MWDIR"
        git -C "$MWDIR" init -q
    fi
    if ! git -C "$MWDIR" cat-file -e "$MW_REV^{commit}"; then
        git -C "$MWDIR" fetch -q --depth 1 https://github.com/ghaerr/microwindows.git "$MW_REV"
    fi
    git -C "$MWDIR" checkout -qf --detach "$MW_REV"
    patch --batch --forward -d "$MWDIR" -p1 < "$ROOT/dependencies/microwindows-tandy-pcjr.patch"
    patch --batch --forward -d "$MWDIR" -p1 < "$ROOT/nanox-w16.patch"
    patch --batch --forward -d "$MWDIR" -p1 < "$ROOT/nanox-tandyfast.patch"
fi
export TOPDIR MWDIR
export PATH="${CROSSDIR:-$TOPDIR/cross}/bin:$TOPDIR/elks/tools/bin:$PATH"
VGA_OUT="$OUT/vga" W16_PRIVATE_SOCKET=1 ELKS_KBD=tty NANOX_HEAP=0x2000 NANOX_REGIONS=1 \
    sh scripts/build-nanox-vga.sh
make -C src clean
make -j"${JOBS:-2}" MWDIR="$OUT/vga" W16_RM_CLIP=1
make samples
sh test/browse/build.sh
make browse-helper
DEST="$OUT/files"
"${CC:-ia16-elf-gcc}" -march=i8086 -mtune=i8086 -mcmodel=small -melks-libc -Os -maout-heap=4096 -maout-stack=4096 \
    packaging/ept/launch.c packaging/ept/mode.S -o "$OUT/w16vga"
install -D -m755 "$OUT/w16vga" "$DEST/bin/w16vga"
install -D -m755 build/w16-browse "$DEST/lib/w16pv/w16-browse"
install -D -m755 src/w16 "$DEST/lib/w16pv/w16-ne"
install -D -m755 "$OUT/vga/nano-x" "$DEST/lib/w16pv/nano-x"
install -D -m644 test/hello16/HELLO16.EXE "$DEST/lib/w16pv/hello16.exe"
install -D -m644 test/dlgtest/DLGTEST.EXE "$DEST/lib/w16pv/dlgtest.exe"
install -D -m644 test/mbtest/MBTEST.EXE "$DEST/lib/w16pv/mbtest.exe"
install -D -m644 LICENSE "$DEST/lib/w16pv/W16-LIC"
install -D -m644 dependencies/Microwindows-LICENSE "$DEST/lib/w16pv/NX-LIC"
install -D -m644 packaging/ept/README.txt "$DEST/lib/w16pv/README"
install -D -m644 test/browse/PICKER.EXE "$DEST/lib/w16pv/picker.exe"
python3 test/browse/sample.py "$DEST/lib/w16pv/sample.bmp"
