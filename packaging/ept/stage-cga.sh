#!/bin/sh
# Host-side staging for a candidate EPT package, from a matched CGA build.
set -eu
if [ "$#" -ne 7 ] && [ "$#" -ne 8 ]; then
    echo 'usage: stage-cga.sh NEW_DIR W16 NANO-X NX-VGA W16RUN W16-LICENSE NANO-X-LICENSE [PINBALL.EXE]' >&2
    exit 2
fi
stage=$1
shift
for f do
    [ -f "$f" ] && [ -s "$f" ] || { echo "Missing input: $f" >&2; exit 2; }
done
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
mkdir -- "$stage"
install -d "$stage/bin" "$stage/lib/w16"
install -m 755 "$here/w16" "$stage/bin/w16"
install -m 755 "$1" "$stage/lib/w16/w16"
install -m 755 "$2" "$stage/lib/w16/nano-x"
install -m 755 "$3" "$stage/lib/w16/nx-vga"
if [ -n "${NX_TANDY:-}" ]; then
    test -s "$NX_TANDY"
    install -m 755 "$NX_TANDY" "$stage/lib/w16/nx-tandy"
fi
install -m 755 "$4" "$stage/lib/w16/w16run"
install -m 644 "$5" "$stage/lib/w16/license-w16.txt"
install -m 644 "$6" "$stage/lib/w16/license-nanox.txt"

if [ "$#" -eq 7 ]; then
    install -m 644 "$7" "$stage/lib/w16/pinball.exe"
    install -m 755 "$here/pinball" "$stage/bin/pinball"
fi
