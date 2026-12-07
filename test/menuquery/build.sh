#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=MENUQ.OBJ MENUQ.C
wlink system windows name MENUQ.EXE file MENUQ.OBJ \
    option stack=4096,heapsize=2048,packcode=0,quiet \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -30 -s0 -bt=windows -fo=MENUQ.RES MENUQ.RC MENUQ.EXE
