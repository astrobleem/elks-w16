#!/bin/sh
# Open Watcom v2, 8086 instructions, native Win16 NE.
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -mm -zW -s -os -zq -wx -we -fo=USERSTAT.OBJ USERSTAT.C
wlink system windows name USERSTAT.EXE file USERSTAT.OBJ \
  import ISTWOBYTECHARPREFIX USER.51 \
  option stack=4096,heapsize=1024,packcode=0,map=USERSTAT.MAP,quiet \
  libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -r -30 -bt=windows -fo=USERSTAT.RES USERSTAT.RC
wrc -q -30 -bt=windows USERSTAT.RES USERSTAT.EXE
