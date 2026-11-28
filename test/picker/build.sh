#!/bin/sh
# Build on a host with Open Watcom v2: WATCOM=/path/to/watcom sh build.sh
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?Set WATCOM to Open Watcom v2}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=PICKER.OBJ picker.c
wrc -q -r -30 -bt=windows -fo=PICKER.RES picker.rc
wlink system windows name PICKER.EXE file PICKER.OBJ \
      option stack=4096,heapsize=1024,packcode=0,map=PICKER.MAP,quiet \
      libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -30 -bt=windows PICKER.RES PICKER.EXE
