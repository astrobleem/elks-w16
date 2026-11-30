#!/bin/sh
# Open Watcom: 8086 medium model, Windows 3.0 NE resources.
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export WATCOM PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -fo=PICKER.OBJ PICKER.C
set --
if [ "${PICKER_320:-0}" = 1 ]; then set -- -dPICKER_320; fi
wrc -q -r -30 -bt=windows -fo=PICKER.RES "$@" PICKER.RC
wlink system windows name PICKER.EXE file PICKER.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -30 -bt=windows PICKER.RES PICKER.EXE
