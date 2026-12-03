W16 optional VGA staging recipe for ELKS (developer use only)

From the local ELKS text console, run w16vga to open the included DLGTEST.
Escape or Cancel returns to the shell. The other included open examples are:

  w16vga /lib/w16pv/hello16.exe
  w16vga /lib/w16pv/mbtest.exe

Try the open Bitmap Browser and included sample:
  cd /lib/w16pv
  w16vga picker.exe
Run it from your own directory to browse that directory instead.

Run your own compatible Windows 3.0 real-mode app with w16vga path.exe.
With a matching nxselect client, w16vga --browse opens a graphical EXE
picker. The helper defaults to /bin/nxselect; NXSELECT can set an absolute
path to a client built for this package's Nano-X server.
Microsoft applications, DLLs and system files are not included.

Boot real-mode ELKS. This preview refuses to run under a protected-mode
ELKS kernel. Use a VGA display (640x480, 16 colors) and an ELKS kernel with
CONFIG_EXEC_OS2 and CONFIG_EXEC_MMODEL enabled to load the native W16
runtime, and CONFIG_UNIX for its display connection. Use the existing
Nano-X mouse settings. For keyboard only, export MOUSE_PORT=none.
Close any Nano-X desktop before running W16. The preview does
not replace the system Nano-X, W16 command or kernel. This is the VGA
TTY-keyboard profile; VGA scancode-console combinations, CGA/Tandy and
protected-mode Windows applications are not covered by this package.

Project and corresponding source: https://github.com/astrobleem/elks-w16
Nano-X source revision: ac1063aec73d341db04d5f08aa8eb601215a69bc
https://github.com/ghaerr/microwindows
See docs/build.md and packaging/ept/build.sh in the W16 checkout for
the patches and build procedure. Licenses: W16-LIC and NX-LIC.
