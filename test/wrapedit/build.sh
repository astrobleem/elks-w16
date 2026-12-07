#!/bin/sh
# Open Watcom v2, 8086 instructions, native Win16 NE.
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
for name in WRAPEDIT ZEROEDIT; do
    wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we "-fo=$name.OBJ" "$name.C"
    wlink system windows name "$name.EXE" file "$name.OBJ" \
        option stack=4096,heapsize=1024,packcode=0,quiet \
        libpath "$WATCOM/lib286:$WATCOM/lib286/win"
done
