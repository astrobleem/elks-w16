# Technical guide

[← Project overview](../README.md) · [Build and run](build.md) · [Screenshot gallery](gallery.md)

The loader, API coverage, patch internals and diagnostic tools behind `w16`.
Source paths in this guide are relative to the repository root.
The emulator measurements below describe prior runs; they are not physical-hardware results.

## How it works

* **Loader** (`src/ne.c`): reads the MZ and NE headers, validates them, allocates one real-mode
  segment per NE segment with the ELKS `fmemalloc` system call, reads the segment data, and
  applies the relocation records: internal segment/offset/far-address fixups (including chains
  and additive records), imports by ordinal or by name, and Windows' prologue patch for exported
  callbacks (`push ds; pop ax; nop` becomes three NOPs). Every import is checked before anything
  is allocated, and everything unsupported is reported at once.
* **Thunks** (`src/thunk.S`, 8086 only): each provided entry point has an 8-byte stub in the
  loader's near code segment; the program's far calls land there. The common path saves the
  program's SS:SP, switches to the loader's own stack and data segment, far-calls the C handler,
  pops the Pascal arguments and returns with `RETF`. Calls back into the program (window
  procedures) switch to the program's stack with AX = DS = the instance data segment, as USER
  does. Both directions nest.
* **Memory model**: w16 is built in the medium model (`-mcmodel=medium`): C functions are far and
  the linker fills a near and a far code segment (about 30 KB and 39 KB), which the ELKS kernel
  loads as one allocation (`CONFIG_EXEC_MMODEL`, on in the Tandy kernel). The 64 KB small-model
  limit was reached with CLOCK; nothing was dropped to make room. Data stays near: one 48 KB data
  segment with a 5 KB heap and a 6 KB stack.
* **Task start**: the program starts at its NE entry point exactly as a Windows task does
  (DS = SS = automatic data segment, PSP in ES, BX/CX stack and heap sizes). `InitTask` returns its
  six registers. The C runtime's own `INT 21h` calls (DOS version, exit) are served by a handler
  installed only while the program runs.
* **USER** (`src/user.c`): window classes, top-level windows drawn with a Windows 3.0 style frame,
  caption and system-menu box on an undecorated Nano-X window, with a child Nano-X window as the
  client area so GDI output is clipped to it. A message queue translates Nano-X events into
  `WM_KEYDOWN`/`WM_CHAR`/`WM_KEYUP`, `WM_LBUTTONDOWN/UP`, `WM_PAINT`, `WM_CLOSE`. Double-clicking
  the system-menu box sends `WM_SYSCOMMAND SC_CLOSE` as on Windows 3.0. Timers (`SetTimer`,
  with or without a callback) produce `WM_TIMER` after paints, as on Windows; while waiting, w16
  sleeps in the Nano-X client library until the next input or timer.
* **Menus** (`src/menu.c`): a class menu (a MENU resource) becomes a menu bar drawn in the frame
  under the caption, with mnemonics underlined. Clicking an item drops its popup down as a Nano-X
  window of its own, with check marks, grayed items, separators and accelerator text; choosing an
  item posts `WM_COMMAND`, after `WM_INITMENU`/`WM_INITMENUPOPUP`. Up/Down/Left/Right, Enter, Esc
  and mnemonics work in an open menu; F10 and Alt+letter open one (with the Nano-X keyboard fix
  in `nanox-w16.patch`; the stock driver drops them).
* **Input** (`src/user.c`, `src/cursor.c`): `WM_MOUSEMOVE` from Nano-X's compressed position
  events (only the latest one waits in the queue), `SetCapture`, `GetKeyState` from the latest
  event's modifiers and buttons, `PeekMessage` (removing or not), `PostMessage`, accelerator
  tables (`LoadAccelerators`/`TranslateAccelerator`, virtual keys with Shift/Ctrl/Alt and ASCII
  keys), and cursors: a program's CURSOR resource (AND and XOR masks) becomes a Nano-X cursor,
  halved from 32x32 to 16x16 to suit 320x200; the wait and cross cursors are drawn here; the
  arrow is Nano-X's own; `ShowCursor` hides with a blank cursor.
* **KERNEL memory and resources** (`src/kernel.c`): a first-fit local heap in the automatic data
  segment (`LocalAlloc` and friends); `FindResource`/`LoadResource` read a resource into a segment
  of its own, which `GlobalLock`/`LockResource` return; string tables (`LoadString`); resource
  types given by name, also through the Windows 3.0 NAMETABLE. Loaded resources the program never
  frees are freed when it exits, as Windows does for a task.
* **WIN.INI** (`src/profile.c`): `GetProfileString`, `GetProfileInt` and `WriteProfileString` read
  and rewrite a small text file, `$W16INI` or `win.ini` in the current directory.
* **GDI** (`src/gdi.c`): stock and created pens and brushes, device contexts on Nano-X graphics
  contexts (`BeginPaint`, `GetDC`, `CreateDC("DISPLAY")`), `Rectangle`, `Ellipse`, `MoveTo/LineTo`
  (end point excluded, as on Windows), `FillRect`, `TextOut`/`ExtTextOut` with `SetTextAlign`,
  all sixteen `SetROP2` modes on the Nano-X raster ops, `GetDeviceCaps` for a 320x200 screen with
  4:3 pixels, `GetTextMetrics`, `GetTextExtent`, colours mapped to the nearest of the 16 Tandy
  colours. `PatBlt` fills with the brush (PATCOPY, PATINVERT, DSTINVERT, BLACKNESS, WHITENESS);
  a pattern brush from a monochrome `CreateBitmap` of up to 16x16 is drawn as a tiled bitmap in
  the DC's text and background colours, aligned to the window origin as Windows does. Icons (Windows 3.x DIB images up to 32x32 at 1 or
  4 bits) are drawn with one Nano-X bitmap per colour.
* **Resources and dialogs**: resources are found by ordinal, by name, or through a Windows 3.0
  NAMETABLE, and read from the file when needed (`src/ne.c`). `DialogBox` parses the DIALOG
  template (`src/dlgtmpl.c`), converts dialog units from the Nano-X system font (scaled down to
  fit 320x200 when needed), and creates the dialog with built-in STATIC (left, centred, right
  text and icons) and push-button controls. Its modal loop gives Enter to the default button,
  Esc and the system-menu box to IDCANCEL, and clicks to the buttons, as the Windows dialog
  manager does. `MakeProcInstance` builds real `mov ax,hInstance; jmp far` instance thunks.

## Patch internals and emulator measurements

`nanox-w16.patch` changes the Nano-X server (not w16). On ELKS it reads each client's
requests in blocks and handles every request it already has before the next `select()` (the stock
server pays a `select()` and two `read()` calls per request, which on an 8088 was most of the cost
of drawing); `GrLine` can leave out its end point as Windows does (`GR_MODE_EXCLUDEENDPOINT`,
acknowledged to clients, so w16 knows); and the tty keyboard driver turns the ELKS console's
two-byte sequences ESC a..l and ESC A..Z into F1..F12 and Alt+letter instead of dropping them
together with the next key; and the engine no longer re-shows the software cursor between the
glyphs of one string when a driver has no glyph blitter (the rest of the string was drawn under the
visible cursor and wiped when it moved: seen as damaged menu-bar text after REVERSI's hint moved
the pointer). `nanox-tandyfast.patch` speeds up the Tandy/PCjr 320x200x16 screen driver: a
row-offset table replaces a multiply per pixel, horizontal lines and fills write whole bytes in
every raster mode, aligned copies move pixel pairs by byte, and a glyph blitter draws core-font
text two pixels per byte instead of a DrawPixel call per pixel; the pixel layout and the
Tandy/PCjr segment choice are unchanged. Apply the patches in the order described in the [build guide](build.md#3-build-nano-x-and-w16).

Optional, for Alt+F4 and Alt+Space: `elks-graphics-keys.patch` changes the ELKS kernel's keyboard
drivers (five files, 106 added lines). While a graphics program holds the console (DCGET_GRAPH) the kernel
refuses console switches, and the scancode driver used to drop Alt+F1..F8 entirely and send Alt+F9,
Alt+F10 and Alt+Space without their Alt; with the patch those keys reach the program as ESC m..v and
ESC space, which the patched Nano-X keyboard driver turns into Alt+F1..F10 and Alt+Space. The BIOS
keyboard driver (`kbd-poll.c`, used by the PCjr kernel) swallowed F1-F4, dropped Alt+letter and sent
the other F-keys as `ESC [ x`, which Nano-X ignores; under graphics it now sends the same sequences
(F1..F10 as ESC a..j, Alt+letter as ESC A..Z, Alt+F1..F10, Alt+Space). INT 16h returns the same
3920h for Space and Alt+Space, so that driver tells them apart by the BIOS shift flags; read when the
key is read, those could be wrong (the key waits in the BIOS buffer until after Alt is released, or
Alt goes down for the next key first), so under graphics the driver now runs every tick instead of
every 80 ms and takes each key's Alt state when it first sees the key in the BIOS buffer. That is
the best the buffered interface allows: a key that arrives and is read within one tick, or on a BIOS
whose buffer is not at 41Eh, still uses the flags at read time, and the PCjr kernel's tick is the
BIOS's 55 ms. Every text-mode poll discards the previous graphics session's Alt cache and tail
position, so text input can wrap and reuse BIOS slots without carrying stale Alt into the
next graphics session. Keys already buffered on entry use the read-time flags fallback; their
press-time state cannot be recovered. The headless console builds `kbd-poll.c` without `console.c`,
so the patch gives it a `Console_graphics` that returns 0 (without it a headless kernel does not link). In text mode nothing
changes: Alt+F1..F8 and Alt+1..8 still switch consoles, so leaving the graphics program (closing it,
or Alt+F4) is the deliberate way back to the other consoles, as before. `tests/kbdscan_test.c`
compiles the kernel's own keyboard handler on the host and feeds it scancodes (18 cases; the
unpatched driver fails 4 of them); `tests/kbdpoll_test.c` does the same for the BIOS driver with
emulated INT 16h and BIOS key buffer, including keys that wait there while Alt changes and
graphics/text transitions with repeated buffer wrap (163 cases). The 128 transition cases cover
every buffer slot, both Alt-state directions, and no wrap or one to three full wraps; the previous
cache implementation fails 96 of these cases. Rebuild the kernel after applying it; see the [build guide](build.md#2-prepare-elks).

Measured (emulated, not real hardware: 86Box Tandy 1000 HX, 8088 at 7.16 MHz, `w16 -r -m` with
no logging, stock Tandy driver -> patched driver, medians): CLOCK start to first paint 4.26 -> 4.17 s,
Settings menu open 0.85 -> 0.79 s, switch to digital 1.56 -> 1.43 s, to analog 1.89 -> 1.73 s, About
box 3.87 -> 3.35 s, close 3.01 -> 2.58 s, timer tick 92 -> 91 ms, longest message 1020 -> 750 ms; on
a V20 start 3.70 -> 2.98 s and About 3.40 -> 2.94 s. REVERSI with logging and frame dumps on: first
paint 5.89 -> 5.57 s, click to repaint 3.1-3.6 -> 2.7-3.2 s. The frame dumps of both drivers are
byte-identical except for CLOCK frames (the time) and the one frame that shows the cursor defect
the engine fix removes. MartyPC's cycle-accurate 8088 runs the same images about 1.7x slower than
86Box (CLOCK start 7.6 s, click to repaint 3-4 s; REVERSI first paint 10.0 s, click to repaint
5.3-6.1 s, the same sequence passing), so the 86Box figures are the optimistic end for a real
Tandy 1000. Memory while REVERSI runs beside the server and the test driver: 404 of 448 KB
in use (w16 69,216 + 45,936 bytes; nano-color 50,544 + 38,432 with the patches), all freed at exit.

Text extents are computed in w16 from the server font's width table, fetched once with
`GrGetFontInfo` (`-v` logs a check against the server's own measure: 176x13 base 11 both ways), and a
program's paint waits for the server only when `-m`, `-d` or `-r` needs it. Same binary and 86Box
8088 configuration, `W16_SERVERTEXT=1` (each extent asked of the server) -> local, one run each:
REVERSI first paint 5.50 -> 4.06 s, click to repaint 1.91-2.82 (mean 2.56) -> 1.88-2.61 (mean 2.28) s;
CLOCK under `-m` unchanged within noise (start 3.63 -> 3.68 s, About 3.11 -> 3.27 s, tick 90 -> 82 ms),
since CLOCK measures little text and `-m` keeps its syncs. Server profile of the whole suite:
`GrGetGCTextSize` 357 -> 4 requests, handler time 103.0 -> 94.2 s. Cost: about 340 bytes of code and
520 bytes of data in w16. The next largest cost the profile shows is `GrDestroyWindow` (370-605 ms
when a dialog or popup closes, the server's expose and region work), not changed here.

PCjr: the expanded-PCjr kernel (branch `pcjr-video-v0.9.2`, `pcjr-640.config`) needs
`elks-pcjr.patch` (two files, 53 lines) besides `elks-graphics-keys.patch`. Its kernel sits at 2400h
to stay clear of the video RAM at 18000h-1FFFFh, and the RAM below it, which held only boot
staging, was never given to main memory: the patch adds 0330h-1800h and 2000h-2400h at the end of
init (main memory 355K -> 454K; the full suite needs 408K at its peak, so it does not run without
this). Its timer runs from the BIOS INT 1Ch callout at 18.2 Hz but counted one jiffy per call at
HZ 100, so kernel time ran 5.5 times slow (a `sleep 5` took 27 s); the patch adds 5.4925 jiffies per
call (a 16-bit fraction), and guest time then matches the host's. Tested only in DOSBox-X
(`machine=pcjr`, 640 KB, 8086 core at a fixed 8000 cycles, DOSBox-X's own PCjr BIOS), roughly ten
times an 8088's speed, so its timings say nothing about a real PCjr, and there is no physical PCjr
result: the full suite, both passes, gives the same exit codes as on the Tandy, the census is clean,
the stress test has no failures, peak 408 of 455 KB, 283K free again once the server stops (as at
boot), and the display is back in mode 03 after each exit. The frame dumps are identical to
MartyPC's except the clock face and two REVERSI frames that MartyPC dumped while a dialog was still
being drawn; a BIOS-keyboard run drives CLOCK by F10 menus through `kbd-poll.c`.

## Display and memory

The released W16 package automatically selects its matching Nano-X server
when started from the local text console. It reuses an existing compatible
Nano-X session without switching its mode. The matching 16-color servers negotiate
[packed indexed bitmap acceleration](packed4.md) automatically; older and
CGA servers keep the compatible drawing path.

| Bundled display | Resolution |
| :--- | :--- |
| VGA | 640×480, 16 colours |
| EGA | 640×350, 16 colours |
| CGA | 640×200, monochrome |
| Tandy | 320×200, 16 colours |

Set `MODE=VGA`, `MODE=EGA`, `MODE=CGA` or `MODE=TANDY` to override
detection only when starting a new session. `NXSERVER` selects a
configured compatible server. Four-colour CGA and expanded PCjr are
[separate source configurations](build.md). Use only a display mode your
hardware and monitor support.

### Tandy EX/SX/HX

The onboard Tandy server requires a verified 32 KiB video-memory
reservation. If the live kernel already reserves it correctly, you need
not change the configuration. Otherwise, for the supported stock ELKS
layout, back up your boot options first:

```sh
cp /bootopts /boot.bak
```

Preserve the boot-file header (the leading `##`), disk and console
settings. Set `mem=608` and `xms=off` on separate lines; remove conflicting
UMB/HMA, ROM filesystem and RAM-disk options, and set `dmesg=0`.
Save, run `sync`, then reboot. The driver verifies the onboard BIOS and the
live memory map before using graphics; setting MODE is not a substitute
for reserving RAM. If the check refuses the configuration, do not bypass it.
See the [cooperating kernel setup](build.md#tandy-fork-configuration)
for systems using `tandyvideo=1`.

### Low conventional memory

Lean retains all implemented W16 APIs while loading native code banks on
demand. It needs no EMS. Memory requirements depend on the program,
largest contiguous free block, display server and other resident tasks.
Check `meminfo -mf` if a program fails to load; close unused programs.
If necessary and you are not using a network session, `net stop` can
release resident networking memory.

On a fresh local login `exec w16 program.exe` avoids keeping an extra
shell resident; the login ends when the program exits. Prefer existing
boot settings. On an XT without XMS, `buf=8` in `/bootopts` can reduce
disk buffer use. On a real-mode 386/486 with working XMS (not onboard
Tandy graphics requiring the stock reservation), `xms=on`,
`xmsbuf=64`, `buf=64` is an alternative. Back up before changing the
boot file; reboot after saving and restore the original if boot fails.
There is no universal minimum RAM figure.

### Audio

The distributed runtime implements the typed W16SFX speaker extension for
applications that request it, using the kernel's bounded
`KIOCSNDSEQ` interface. No separate broker is needed for that PC-speaker
route. A kernel without the interface, an unavailable speaker or an
application without support may remain silent. `W16_SFX=off` disables the
extension; `W16_SFX=speaker` or `W16_SFX=auto` requests the native speaker
path. This is not general Windows multimedia or a guarantee of hardware
audio. Advanced device-specific audio is separate.

## Runtime reference

On a normal release installation, run `w16` to open the graphical
program browser or `w16 /path/to/program.exe` to open a compatible EXE.
Use F2 to list mounted drives, Backspace to go up a folder, Tab to edit
the path, Enter to open/run and Esc to cancel. `pinball` starts the
included game. See [w16(1)](../man/w16.1) and
[pinball(1)](../man/pinball.1).

The following is a historical source-built example with a Tandy kernel
booted with `tandyvideo=1`; the ordinary release does not require manually
starting Nano-X:

    nano-color &                 # the colour Nano-X server (it exits when the program closes)
    w16 -v hello16.exe           # Esc or Q closes; the exit code is the number of keys typed

Start the server with `nano-color -p &` to keep it running for several programs in a row, for
example `w16 dlgtest.exe` (OK or Enter exits 1, Cancel or Esc exits 2) and `w16 winver.exe`.

Developer runtime options include: `-v` log, `-t` trace every API/INT 21h call, `-n` load and check only, `-s` stop at the
first unsupported INT 21h function, `-e` copy the log to port 0xE9 (emulators), `-d PREFIX` dump
the frame buffer after each paint, `-r` write `/tmp/w16.ready` with the screen positions of
buttons and menu items (test synchronisation), `-q SECS` close the main window after SECS seconds
as the system menu would (keyboard-only tests), `-m` measure: time-stamped log, startup time,
input-to-screen latency, timer message cost, and a count of windows, DCs, GDI objects, timers,
menus, local heap and loaded resources after each menu command and dialog (leak checks).

Every window with a system-menu box has a system menu: click the box, press Alt+Space, or F10 in a
window without a menu bar. It holds only Close (the other Windows 3.0 commands, Restore, Move, Size,
Minimize, Maximize and Switch To, are left out because this layer cannot carry them out); Left and
Right move between it and the menu bar; a double-click on the box closes the window, as does Alt+F4
with the kernel patch above, also while a menu or the system menu is open. Message boxes have one too when closing them means something (a
Cancel button, or a lone OK). While a dialog or message box is up, the program's other windows get
no mouse or keyboard input, as in Windows. Message boxes draw the four Windows 3.0 icons (stop,
question, exclamation, information) from ellipses and one character, without bitmaps in w16; push
buttons answer to their underlined letter (Y, N, R...).

Windows 3.0 CLOCK.EXE (your own copy): `W16INI=/root/win.ini w16 clock.exe`. Click Settings to
switch between Analog and Digital or open About; close it from the system menu or with Alt+F4.
REVERSI.EXE: `w16 reversi.exe`; play with the mouse (the cursor is a cross on the squares you may
take), Game > Hint or Backspace (the game moves the pointer to the square it suggests, with
SetCursorPos, and retitles itself a practice game), Skill, Help > About; Help items other than
About show a message box, since there is no help viewer; Game > Exit ends it.
Exit status: the program's own exit code, or 10 unreadable/truncated, 11 not a valid NE,
12 unsupported executable feature, 13 unsupported imports, 14 out of memory, 15 bad relocation.

## Tests

* `tests/hosttest.sh`: host-only. Loads HELLO16 into simulated memory and compares every segment
  with an independent Python model (`tests/verify_load.py`); rejects 30 malformed or unsupported
  variants made by `tests/mkbad.py` with the expected code and message; injects allocation failures;
  runs 1500 mutated files under AddressSanitizer/UBSan. Checks that nothing leaks in every case.
  `tests/verify_dialogs.py` checks every resource lookup (by ordinal, by name in any case, and
  through a NAMETABLE) and every DIALOG template against its own decoder, and 800 mutated
  resource tables and templates run under the sanitizers. DLGTEST also carries a menu, a string
  table, a resource of a named type and a Windows 3.0 style NAMETABLE (made by
  `test/dlgtest/mknametab.py`) naming a dialog and a DATA resource, so the NAMETABLE path is
  checked without a Microsoft-built file; 600 mutated menu templates run under the sanitizers;
  `tests/mkbadres.py` derives files with a wrapping, truncated or unterminated NAMETABLE and
  resource entries pointing outside the file, which the loader must refuse when it opens them (the
  same files go to `/root/bad` on the test disk, where `w16 -n` refuses them on the 8088 itself,
  so the 16-bit arithmetic is exercised, not only the host's). The WIN.INI code is checked for
  set, replace, delete, DOS line ends, oversized files, a read error (nothing is written), and a
  replacement that cannot be written (the original stays). Set `W16_PRIVATE` to a folder holding
  your own WINVER.EXE, CLOCK.EXE and REVERSI.EXE to include their NAMETABLEs, menus, cursors,
  accelerators and string tables in the checks.
* Optional host sections: with `ELKS_TOPDIR` set to a patched ELKS tree, `tests/kbdtest.sh` runs
  the two keyboard-driver tests above and `tests/headless_build.sh`, which builds a headless-console
  kernel from that tree's drivers in a temporary worktree (unpatched it links; with the earlier patch
  it failed on `Console_graphics`); with `MWDIR` set (for `nano-X.h`), `tests/menukey_test.c`
  compiles the real `menu.c` against stubbed Nano-X and USER and checks that Alt+F4 with a menu bar
  popup or the system menu open closes the popup and sends the owner `WM_SYSCOMMAND SC_CLOSE` (12
  cases; the previous `menu.c` fails 5: the key belonged to the destroyed popup and reached no
  window). Without those variables their sections say "skipped" and the script still prints its
  totals and succeeds, which section 11 checks by running it with them unset (run without `ELKS_TOPDIR`,
  `kbdtest.sh` and `headless_build.sh` print their usage and exit 2).
* `tests/elks/autotest.sh`: runs inside ELKS at boot (hooked from `/etc/rc.sys` in a test image),
  logging to port 0xE9. `tests/elks/w16mouse.c` drives Nano-X's serial-mouse driver through a
  pseudo-tty (Microsoft mouse packets), so mouse input reaches the program through the normal
  Nano-X input path; it is an injection at the serial byte level, not mouse hardware. With the
  `ptykbd` image flag it also feeds Nano-X's keyboard through a second pseudo-tty (the patched
  keyboard driver takes the device from `KEYBOARD`, leaving `CONSOLE` to the screen) with the byte
  sequences the ELKS console produces (F10 is ESC j, Alt+S is ESC S, Down is ESC [ B), so menus
  are driven by key as well: this exercises the Nano-X keyboard driver and w16, not the kernel's
  scancode layer; a DOSBox-X run with typed keys covers that layer. The driver tracks the pointer
  from relative packets, so it homes the pointer to the top-left corner (where the server clamps it)
  before every move: a program can move the pointer itself, as REVERSI's hint does. The REVERSI
  steps play one move by mouse at a square that is legal at the start and three by Hint followed by
  a click where the hint put the pointer, then use the menus, the About box, a Help item, the Skill
  popup (closed with Esc), the Backspace and F1 accelerators and Game > Exit. With the keyboard pty
  the second pass closes CLOCK by Alt+F4 with its Settings popup open and REVERSI by Alt+F4 with its
  system menu open.
  `tests/elks/nxstress.c` stresses the Nano-X server before the programs run: request headers
  split across writes with pauses, disconnects in the middle of a request, 25 connect/draw/
  disconnect cycles and two clients drawing at once; the programs then have to work as before.
* `tools/checkords.py` checks every ordinal against an export list of the Windows 3.0 modules;
  `tools/w16census.py` lists, for any NE file, which imports w16 lacks, its resources and
  memory needs, and its 80186+ instruction sites.

## What is supported

Selected APIs (not an exhaustive export list): KERNEL: InitTask, WaitEvent, GetVersion, GetWinFlags, GetModuleFileName, LockSegment,
UnlockSegment, MakeProcInstance, FreeProcInstance, LocalAlloc, LocalFree, LocalLock,
LocalUnlock, LocalSize, GlobalLock, GlobalUnlock, FindResource, LoadResource, LockResource,
FreeResource, GetInstanceData, GetProfileInt, GetProfileString, WriteProfileString, lstrcpy,
lstrcat, lstrlen, DOS3Call and the selector constants (`__AHSHIFT`, `__AHINCR`, `__WINFLAGS`,
`__A000H` ...). USER: InitApp, RegisterClass (with a class menu), CreateWindow (top-level, bounded registered child windows, built-in push buttons, and multiline EDIT children),
ShowWindow, UpdateWindow, DestroyWindow, DefWindowProc, GetMessage, TranslateMessage,
DispatchMessage, PostQuitMessage, BeginPaint, EndPaint, InvalidateRect, GetClientRect, GetDC,
ReleaseDC, SetTimer, KillTimer, SetRect, OffsetRect, InflateRect, FillRect, GetSysColor,
LoadString, MessageBox, DialogBox, EndDialog, GetDlgItem, SetDlgItemText, GetSystemMetrics,
GetMenu, GetSubMenu, CheckMenuItem, EnableMenuItem, DrawMenuBar, LoadCursor (standard and the
program's own), LoadIcon, SetCursor, ShowCursor, SetCursorPos, SetCapture, ReleaseCapture,
SetFocus, ClientToScreen, IsIconic, SetWindowText, GetKeyState, PeekMessage, PostMessage,
LoadAccelerators, TranslateAccelerator, WinHelp (a message box), wsprintf. GDI: GetStockObject,
CreatePen, CreateSolidBrush, CreateFontIndirect, CreateBitmap (monochrome, up to 16x16),
CreatePatternBrush, SelectObject, DeleteObject, UnrealizeObject, SetTextColor, SetBkColor,
SetBkMode, SetROP2, SetTextAlign, Rectangle, Ellipse, MoveTo, LineTo, PatBlt, TextOut, ExtTextOut,
GetTextMetrics, GetTextExtent, GetNearestColor, CreateDC/DeleteDC (the display), GetDeviceCaps,
AddFontResource/RemoveFontResource (accepted, fonts not loaded). KERNEL also: GetModuleUsage.
INT 21h: 00h, 19h, 25h/35h (virtual vectors), 2Ah, 2Ch, 30h, 40h to stdout/stderr, 41h (confined unlink), 47h (mapped current directory), 4Ch.

Bitmap resources, compatible memory DCs and selected `BitBlt` operations are implemented. Pixel readback, screen-to-bitmap capture and screen AND depend on matching Nano-X server capabilities; see the [experimental VGA build](build.md#experimental-vga-solitaire). The resource dialog manager supports basic check boxes, radio buttons and group boxes. A standalone multiline EDIT supports text, optional visual word wrap, selection, cursor movement and task-local backing handles. Its buffer stays in the application's local heap. Stock Notepad has been exercised with editing, clipboard, grouped Undo, Word Wrap, save and reopen. Printing is not supported. Modeless dialogs can use `CreateDialog` and `IsDialogMessage` for keyboard navigation without blocking their owner. Registered private modeless resource dialogs with an owning-module window procedure, 30-byte dialog window-extra storage and no separate dialog procedure are supported in the normal compact real-mode build (`W16_NATIVE_OVL=4`, `W16_RM_CLIP=0`). Other private dialog-class combinations and profiles retain the unsupported-class refusal. `MapDialogRect` uses the individual dialog’s layout scale, including any reduction needed to fit the screen.

The distributed Lean runtime also supports an in-memory subset of standard
Windows metafiles (WMF), including recording, playback, enumeration and
validated raw-memory bits. File-backed operations and EMF are not
implemented. See [the memory-metafile API and limits](build.md#memory-metafile-support).

## What is not (yet)

* **DLLs and memory.** The loader can bind one explicitly named companion DLL at startup (for example, `-l PBRUSH=pbrush.dll`). It does not search for or dynamically load arbitrary DLLs. `LoadLibrary` and `FreeLibrary` remain diagnostic traps under `-u`. The global heap implements fixed and movable handles, locks, reallocation and free for up to 48 single-segment blocks of at most 65,520 bytes each. `GlobalCompact` reports the largest currently allocatable single-segment block without moving or discarding existing allocations. There is no automatic compaction, discard or multi-segment allocation.
* **Windows, menus and controls.** Class menus and detached menu resources loaded with `LoadMenu` can be attached to a top-level window with `CreateWindow` or `SetMenu`. Per-window system menus are supported; deeply nested popup behavior and full system-command parity are not. Modal dialogs have a bounded single-line EDIT and a LISTBOX used for filename and directory selection (up to 64 entries). This is not a general implementation of all control styles or messages. Standalone COMBOBOX and SCROLLBAR controls are placeholders; window scroll bars are separate. `DialogBoxParam`, full focus management and messaging to arbitrary windows are not provided.
* **Graphics.** `LoadIcon` can find a program icon resource but the standard frame icon stands in for it. Colour cursors and external font files are not supported. Raster operations and mapping modes are subsets (including MM_TEXT and MM_ANISOTROPIC). Partial background erase respects the dirty rectangle; this does not supply arbitrary clipping for all drawing operations or implement `ETO_CLIPPED`.
* **Files and execution.** KERNEL implements bounded `OpenFile` and `_l*` file operations on the mapped drive. That is separate from INT 21h: there is no general DOS handle-based read/write interface. The DOS calls listed above include current-directory lookup, confined unlink and logged stdout/stderr writes. 8087 OS fixups, self-loading or protected-mode-only executables, 80286-flagged executables, 64 KB segments and general concurrent Win16 task compatibility remain unsupported. The optional `-T` task mode is bounded; selected Program Manager/Solitaire behavior was exercised, not arbitrary multitasking.

Keyboard: without `nanox-w16.patch` the Nano-X tty keyboard driver decodes only three-byte
`ESC [` sequences, so the ELKS console's F1-F12 and Alt+letter never arrive and menus need the
mouse. Without `elks-graphics-keys.patch` the kernel drops Alt+F1..F8 while Nano-X runs, so
Alt+F4 does nothing; the system menu or the program's own Exit still closes it. The same patch is
needed on the expanded-PCjr kernel (BIOS keyboard), which otherwise delivers no Alt+letter, Alt+F4 or
F1-F4 to Nano-X.
`LoadString` of an ID that is empty or absent in the program's string table returns 0 and an empty
string, as Windows 3.x does; Windows 3.0's CLOCK (IDs 24, 25: the AM/PM defaults it passes to
`GetProfileString` for `s1159`/`s2359`) and REVERSI (11, 12: text it appends after "You Won by N" and
"You Lost by N") ask for such IDs, whose entries are empty in those programs, so AM/PM appear only
when WIN.INI's `[intl]` section sets them, as on Windows.
There is no paging or automatic heap compaction, so the program and its live allocations must fit in conventional memory.
