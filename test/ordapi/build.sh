#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=ORDAPI.OBJ ORDAPI.C
wlink system windows name ORDAPI.EXE file ORDAPI.OBJ \
 import TOASCII KEYBOARD.4 \
 option stack=4096,heapsize=1024,packcode=0,map=ORDAPI.MAP,quiet \
 libpath "$WATCOM/lib286:$WATCOM/lib286/win"
