#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
python3 mkbmp.py
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=ASREMAP.OBJ ASREMAP.C
wrc -q -r -30 -bt=windows -fo=ASREMAP.RES ASREMAP.RC
wlink system windows name ASREMAP.EXE file ASREMAP.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -30 -bt=windows ASREMAP.RES ASREMAP.EXE
