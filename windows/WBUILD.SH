#!/bin/sh
# Open Watcom Win16, 8086-compatible build; developer tool only.
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?Set WATCOM to the Open Watcom root}"
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h:$WATCOM/h/win"
wcc -bt=windows -0 -ms -zW -s -os -zq -wx -we -fo=PINBALL.OBJ PINBALL.C
# This small-model game uses FAR_DATA only for the immutable SFX byte tables.
# Keep the data segment read-only; the ordinary DGROUP remains writable.
wlink system windows name PINBALL.EXE file PINBALL.OBJ \
  segment class FAR_DATA readonly \
  option stack=4096,heapsize=2048,packcode=0,map=PINBALL.MAP,quiet \
  libpath "$WATCOM/lib286:$WATCOM/lib286/win"
wrc -q -bt=windows -30 PINBALL.RC PINBALL.EXE
