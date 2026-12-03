#!/bin/sh
# Build the separate small-model selector for a W16 package. Use the nxselect
# source with --ext support; don't alter the supplied Nano-X source tree.
set -eu
: "${NXSELECT_MWDIR:?Set NXSELECT_MWDIR to the compatible MicroWindows checkout}"
src=$(CDPATH= cd -- "$NXSELECT_MWDIR/src" && pwd)
cc=${CC:-ia16-elf-gcc}
case "${1:-cga}" in
    cga) socket=/tmp/nxsock; server=/lib/w16/nano-x; name=nxselect ;;
    vga) socket=/tmp/w16pv; server=/lib/w16pv/nano-x; name=nxselect-vga ;;
    *) echo "usage: $0 [cga|vga]" >&2; exit 2 ;;
esac
here=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
mkdir -p "$here/build"
tmp=$(mktemp -d "$here/build/.nxselect.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
grep -Fq -- '"--ext"' "$src/demos/nanox/nxselect.c" || {
    echo "Build nxselect from a checkout with --ext support." >&2
    exit 1
}
sed "s@/tmp/nxsock@$socket@g" "$src/include/nano-X.h" > "$tmp/nano-X.h"
python3 - "$src/nanox/client.c" "$tmp/client.c" "$server" <<'PY'
import sys
from pathlib import Path
source, target = map(Path, sys.argv[1:3])
s = source.read_text()
old = "access(GR_NAMED_SOCKET, F_OK)"
if s.count(old) != 1 or "execl(BIN_NANOX, BIN_NANOX, NULL)" not in s:
    raise SystemExit("Unrecognized Nano-X client autostart; build against the matching existing client.")
target.write_text(s.replace(old, "access(sockname, F_OK)")
                  .replace("BIN_NANOX", '"' + sys.argv[3] + '"'))
PY
for file in "$src/demos/nanox/nxselect.c" "$tmp/client.c" \
            "$src/nanox/nxproto.c" "$src/nanox/nxutil.c" "$src/drivers/osdep.c"; do
    obj=$(basename "${file%.c}")
    "$cc" -march=i8086 -mtune=i8086 -mcmodel=small -melks-libc -Os \
        -ffunction-sections -fdata-sections -DELKS=1 -DUNIX=1 -DNDEBUG=1 -DNONETWORK=0 \
        '-DMWCONFIG_FILE="mwconfig.elks"' -DMWPIXEL_FORMAT=MWPF_PALETTE \
        -DSCREEN_PIXTYPE=MWPF_PALETTE -I"$tmp" -I"$src/include" \
        -I"$src/elksdrivers" -I"$src/nanox" -c "$file" -o "$tmp/$obj.o"
done
"$cc" -march=i8086 -mtune=i8086 -mcmodel=small -melks-libc -Wl,--gc-sections \
    -maout-heap=2048 -maout-stack=2048 "$tmp"/*.o -o "$tmp/$name"
mv "$tmp/$name" "$here/build/$name"
printf '%s\n' "$here/build/$name"
