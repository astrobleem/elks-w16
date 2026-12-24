#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -bd -zW -s -os -zq -fo=EXPDLL.OBJ EXPDLL.C
wlink system windows dll name EXPDLL.DLL file EXPDLL.OBJ,"$WATCOM/lib286/win/libentry.obj" \
    option heapsize=1024,packcode=0,quiet,map \
    export ADDONE.1,PLUSONE.3=ADDONE,DOUBLEIT.4,WEP.5 \
    segment type code moveable \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -fo=EXLOOK.OBJ EXLOOK.C
wlink system windows name EXLOOK.EXE file EXLOOK.OBJ \
    option stack=4096,heapsize=1024,packcode=0,quiet \
    import IMPORTONE EXPDLL.ADDONE,IMPORTDOUBLE EXPDLL.4 \
    libpath "$WATCOM/lib286:$WATCOM/lib286/win"
