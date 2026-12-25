#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=ASSETQA.OBJ ASSETQA.C
python3 ../dlgtest/mkicon.py ASSETICO.ICO
wrc -q -r -bt=windows -fo=ASSETQA.RES ASSETQA.RC
rm -f ASSETICO.ICO
wlink system windows name ASSETQA.EXE file ASSETQA.OBJ option stack=4096,heapsize=1024,packcode=0,quiet libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q ASSETQA.RES ASSETQA.EXE
