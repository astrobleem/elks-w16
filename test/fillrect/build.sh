#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=FILLQA.OBJ FILLQA.C
wlink system windows name FILLQA.EXE file FILLQA.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"

wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -dFILL_REGION -fo=FILLREG.OBJ FILLQA.C
wlink system windows name FILLREG.EXE file FILLREG.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
