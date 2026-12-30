#!/bin/sh
# Optional real-mode native sound helper; not part of the default W16 package.
set -eu
: "${TOPDIR:?set TOPDIR to the configured ELKS tree}"
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
TOPDIR=$(cd "$TOPDIR" && pwd)
OUT=${1:-"$ROOT/build/w16snd"}
mkdir -p "$(dirname "$OUT")"
export PATH="${CROSSDIR:-$TOPDIR/cross}/bin:$PATH"
${CC:-ia16-elf-gcc} -mcmodel=small -melks-libc -march=i8086 -Os -mno-segment-relocation-stuff \
    -I"$TOPDIR/include" -I"$TOPDIR/libc/include" -I"$TOPDIR/elks/include" \
    "$ROOT/helpers/w16snd/sfxguard.c" -o "$OUT"
