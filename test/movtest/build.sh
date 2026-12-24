#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=MAINCODE -fo=MOVTEST.OBJ MOVTEST.C
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=OUTCODE -fo=OUTER.OBJ OUTER.C
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=INCODE -fo=INNER.OBJ INNER.C
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=IDLECODE -fo=IDLE.OBJ IDLE.C
wlink system windows name MOVTEST.EXE file MOVTEST.OBJ,OUTER.OBJ,INNER.OBJ,IDLE.OBJ \
option stack=4096, heapsize=1024,packcode=0,quiet,map \
segment OUTCODE moveable discardable loadoncall, INCODE moveable discardable loadoncall, IDLECODE moveable discardable loadoncall \
libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=ENUMMAIN -fo=MOVENUM.OBJ MOVENUM.C
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -nt=ENUMCODE -fo=ENUMCB.OBJ ENUMCB.C
wlink system windows name MOVENUM.EXE file MOVENUM.OBJ,ENUMCB.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    segment ENUMCODE moveable discardable loadoncall \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
