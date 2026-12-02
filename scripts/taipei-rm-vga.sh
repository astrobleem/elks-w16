# Source from a fresh ELKS VGA login shell in the directory with tp.exe
# and aboutwep.dll: . ./taipei-rm-vga.sh
export MOUSE_TYPE=ps2
export NXSERVER=/bin/nano-x
nano-x & sleep 1; w16 -l ABOUTWEP=aboutwep.dll tp.exe
