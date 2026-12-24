#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=REGPOLY.OBJ REGPOLY.C
wlink system windows name REGPOLY.EXE file REGPOLY.OBJ \
  option stack=2048,heapsize=1024,packcode=0,map=REGPOLY.MAP,quiet \
  libpath "$WATCOM/lib286:$WATCOM/lib286/win"
