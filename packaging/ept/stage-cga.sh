#!/bin/sh
# Host-side staging for a candidate EPT package, from a matched CGA build.
set -eu
if [ "$#" -ne 6 ] && [ "$#" -ne 7 ]; then
    echo 'usage: stage-cga.sh NEW_DIR W16 NANO-X W16RUN W16-LICENSE NANO-X-LICENSE [PINBALL.EXE]' >&2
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
install -m 755 "$3" "$stage/lib/w16/w16run"
install -m 644 "$4" "$stage/lib/w16/license-w16.txt"
install -m 644 "$5" "$stage/lib/w16/license-nanox.txt"

if [ "$#" -eq 6 ]; then
    install -m 644 "$6" "$stage/lib/w16/pinball.exe"
    install -m 755 "$here/pinball" "$stage/bin/pinball"
fi
