# Screenshot gallery

[← Project overview](../README.md) · [Build and run](build.md) · [Technical guide](technical.md)

Actual captures from prior emulator runs of `w16` on ELKS. Images are kept as supplied, with no invented UI or composited application windows. Click an image to view the full capture.

Tandy and PCjr target 320×200 with 16 colours; their captures are displayed at 640×400 or include emulator window controls. The historical VGA captures use 640×480 with 16 colours. All machines shown below are **emulated**. These images do not establish physical-hardware compatibility or performance.

## Included game and program browser

[![Wonderland Royal Pinball running in VGA under W16](screenshots/w16-pinball-vga.png)](screenshots/w16-pinball-vga.png)

**QEMU · 640×480 VGA.** Wonderland Royal Pinball is included with the
release. The ordinary `pinball` launcher uses the matching server.
[Controls](../man/pinball.1).

[![Graphical Run dialog showing mounted drives](screenshots/w16-mounted-drives.png)](screenshots/w16-mounted-drives.png)

The release's `w16` command opens a graphical browser for your own
compatible Windows programs. F2 shows mounted drives, Backspace moves up,
Tab edits the path, and Enter opens a folder or runs the selected EXE.

## Application compatibility

These are examples of specific features exercised during development,
not a promise that every operation works on every machine or in the
current distribution. Some historical tests used special source builds.
See [application-specific setup](build.md).

| Applications | Exercised functionality |
| :--- | :--- |
| Windows 3.0 Clock, Reversi, WINVER | Drawing, menus, gameplay, dialogs |
| Solitaire, Program Manager | First deal; Program Manager can launch and close Solitaire with `-T` in a lean emulated setup |
| Notepad, PIF Editor | Editing, Word Wrap, file save and reopen; PIF save/reload. Some options remain unsupported |
| Windows 3.0 Calendar | Long appointment, Home/End navigation, save/reopen after cold boot |
| Paintbrush | Experimental VGA drawing and indexed BMP loading with its companion DLL |
| BrushBench | [Original Win16 paint app](https://github.com/astrobleem/BrushBench-w16), source and demo |
| Windows Entertainment Pack | Selected interactions in Taipei, Pegged, Pipe Dream, FreeCell, TriPeaks, Golf, Cruel and others; some require specific build settings |
| Minesweeper | [8086 conversion diagnostic](../tools/winmine8088.py) for supported Windows 3.1 and Pack 1 variants, using your own copy |

[![Paintbrush drawing the ELKS logo in QEMU VGA](screenshots/paintbrush-elks-logo-qemu-vga.png)](screenshots/paintbrush-elks-logo-qemu-vga.png)

## MessageBox on 320×200 CGA

[![A long Win16 message wraps across three lines above two buttons](screenshots/messagebox-long-cga-320-qemu.png)](screenshots/messagebox-long-cga-320-qemu.png)

**QEMU · real-mode ELKS · four-colour CGA.** The long message wraps without losing its final words. No and the following short dialog’s OK returned the expected results. The framebuffer capture is displayed at twice its native size. The same launch path also opened the [original Windows 3.0 version dialog](screenshots/winver-cga-320-qemu.png); clicking OK closed it and returned to ELKS.

## Windows Entertainment Pack

Original games running under W16 on ELKS in QEMU. The captures show the tested actions, not full-game completion or physical hardware results.

### Pipe Dream: connected flow

[![Green liquid passing from the source into a placed cross piece](screenshots/wep-pipe-dream-flow-qemu.png)](screenshots/wep-pipe-dream-flow-qemu.png)

The placed cross piece was empty before starting flow. Liquid entered it from below, then the run returned to the ELKS prompt with exit code 0. [Before flow](screenshots/wep-pipe-dream-placed-qemu.png) · [Shell after exit](screenshots/wep-pipe-dream-shell-qemu.png)

### Other games

| Game | Capture |
| :--- | :--- |
| Taipei | [Board after removing a pair](screenshots/wep-taipei-pair-removed-qemu.png) |
| Pegged | [Board after a jump](screenshots/wep-pegged-jump-qemu.png) · [Corrected drag in real mode](screenshots/wep-pegged-real-mode-vga-drag.png) · [Win dialog](screenshots/wep-pegged-real-mode-vga-win.png) |
| WinMine | [Flag and revealed cells](screenshots/wep-winmine-flag-reveal-qemu.png) |
| TicTactics | [Board after a move](screenshots/wep-tictactics-move-qemu.png) |
| TetraVex | [Numbered puzzle tiles](screenshots/wep-tetravex-qemu.png) |
| Golf | [Original table](screenshots/wep-golf-qemu.png) · [Finished hand in real mode](screenshots/wep-golf-real-mode-vga-full-hand.png) |
| Cruel | [Original table](screenshots/wep-cruel-qemu.png) · [Foundation move in real mode](screenshots/wep-cruel-real-mode-vga-foundation.png) |
| FreeCell | [Cards in the free cell and foundation](screenshots/wep-freecell-qemu.png) |
| TriPeaks | [First move](screenshots/wep-tripeaks-qemu.png) · [After playing an uncovered card](screenshots/wep-tripeaks-exposed-card-qemu.png) · [Full quit prompt](screenshots/wep-tripeaks-full-quit-qemu.png) |

## Windows 3.0 applications

### Reversi after several moves

[![Reversi Practice Game after several moves, showing the game board and menu bar](screenshots/reversi-board-after-moves-martypc-8088-framebuffer.png)](screenshots/reversi-board-after-moves-martypc-8088-framebuffer.png)

**MartyPC · emulated 8088 · framebuffer capture.** The original Windows 3.0 application runs its own game logic, including the computer opponent and hints.

### Clock, analog and digital

<table>
  <tr>
    <td width="50%"><a href="screenshots/clock-martypc-8088-analog-framebuffer.png"><img src="screenshots/clock-martypc-8088-analog-framebuffer.png" alt="Windows 3.0 Clock in analog mode, MartyPC 8088 framebuffer capture" width="480"></a></td>
    <td width="50%"><a href="screenshots/clock-martypc-8088-digital-framebuffer.png"><img src="screenshots/clock-martypc-8088-digital-framebuffer.png" alt="Windows 3.0 Clock in digital mode, MartyPC 8088 framebuffer capture" width="480"></a></td>
  </tr>
  <tr><td align="center">Analog</td><td align="center">Digital</td></tr>
</table>

**MartyPC · emulated 8088 · framebuffer captures.** Clock uses timers, its Settings menu and WIN.INI preferences. All requested fonts currently use the Nano-X system font.

### The system menu

[![Clock with its Close system menu open after Alt+Space](screenshots/clock-system-menu-by-alt-space-86box-8088.png)](screenshots/clock-system-menu-by-alt-space-86box-8088.png)

**86Box · emulated 8088.** Alt+Space opens the system menu with the supplied keyboard patches. Close is implemented; moving, resizing, minimizing and maximizing are not.

### Reversi dialogs

<table>
  <tr>
    <td width="50%"><a href="screenshots/reversi-illegal-move-with-icon-86box-8088.png"><img src="screenshots/reversi-illegal-move-with-icon-86box-8088.png" alt="Reversi message explaining that a move must be made where the cursor is a cross, in 86Box" width="480"></a></td>
    <td width="50%"><a href="screenshots/reversi-help-86box-8088-fixed-server.png"><img src="screenshots/reversi-help-86box-8088-fixed-server.png" alt="Reversi's Help command displaying Help is not available under w16, in 86Box with the corrected Nano-X server" width="480"></a></td>
  </tr>
  <tr><td align="center">Move guidance</td><td align="center">Help fallback</td></tr>
</table>

**86Box · emulated 8088.** Message boxes are modal. There is no Windows Help viewer: Help requests display a short explanation instead. The Help capture uses the corrected Nano-X server, without the earlier cursor-redraw defect.

### WINVER

[![Windows 3.0 WINVER showing its Real Mode Windows Version 3.00 dialog under w16 in 86Box](screenshots/winver-86box-8088.png)](screenshots/winver-86box-8088.png)

**86Box · emulated 8088 · capture includes emulator controls.** This is the Windows application's own version dialog running under `w16`; it does not mean a Windows operating system is running underneath.

### Solitaire on experimental VGA

<table>
  <tr>
    <td width="50%"><a href="screenshots/solitaire-stock-deal-qemu-vga.png"><img src="screenshots/solitaire-stock-deal-qemu-vga.png" alt="Windows 3.0 Solitaire showing seven tableau piles and three cards dealt from stock, in QEMU VGA" width="480"></a></td>
    <td width="50%"><a href="screenshots/solitaire-options-qemu-vga.png"><img src="screenshots/solitaire-options-qemu-vga.png" alt="Windows 3.0 Solitaire Options dialog open over the tableau, in QEMU VGA" width="480"></a></td>
  </tr>
  <tr><td align="center">Draw Three after a stock click</td><td align="center">Game → Options</td></tr>
</table>

**QEMU · ELKS 0.9.2 · 640×480 VGA framebuffer captures.** This is the separately supplied Windows 3.0 executable running on the [experimental VGA build](build.md#experimental-vga-solitaire). The captures show tested features, not full-game or physical-hardware compatibility.

## Source-built examples

### HELLO16 on the PCjr configuration

[![HELLO16 showing a blue rectangle, red ellipse, text and green lines on the PCjr display](screenshots/hello16-colors-text-dosboxx-pcjr.png)](screenshots/hello16-colors-text-dosboxx-pcjr.png)

**DOSBox-X · emulated PCjr.** The example's [complete source](../test/hello16) is included and builds with Open Watcom v2, without Windows media.

### MBTEST message box

[![MBTEST question message box with a question icon and Yes and No buttons](screenshots/messagebox-question-icon-86box-8088.png)](screenshots/messagebox-question-icon-86box-8088.png)

**86Box · emulated 8088.** The [MBTEST source](../test/mbtest) exercises message boxes, drawn icons and button results.

## Expanded-PCjr display

[![Windows 3.0 Reversi at its initial board position in DOSBox-X PCjr emulation](screenshots/reversi-board-dosboxx-pcjr.png)](screenshots/reversi-board-dosboxx-pcjr.png)

**DOSBox-X · `machine=pcjr` · 640 KB.** The prior runs used an 8086 core at a fixed 8000 cycles with DOSBox-X's own PCjr BIOS. This is much faster than an original PCjr and is not a real-PCjr performance result. See the [technical notes](technical.md#patch-internals-and-emulator-measurements).

## Historical performance and physical scope

In one instrumented, timer-driven QEMU 486 comparison (4 MB RAM, VGA,
real mode), W16 completed the same 300-update Pinball workload within
1.4% of Windows 3.0: 17.990 vs 17.741 seconds, with the same final score
of 2,220. This is not a physical 8088 throughput benchmark or a general
speed guarantee. [W16 capture](screenshots/w16-pinball-vga.png) ·
[Windows 3.0 capture](screenshots/pinball-windows30-vga.png).

[![Pinball on stock ELKS in emulated Tandy HX mode 09h](screenshots/w16-pinball-tandy-stock.png)](screenshots/w16-pinball-tandy-stock.png)

**86Box · emulated 4.77 MHz 8088 · authentic Tandy HX BIOS,
320×200×16.** Pinball gameplay, keyboard controls and the mounted-drive
browser passed in this separate stock ELKS test. Initial table drawing
was slow; conventional RAM matters.

Separate historical physical tests include Pinball gameplay and clean
exit on a CompuADD 386 with XMS, FreeCell moves and resignation on a
CompuADD 386, and DLGTEST returning to the shell on a Tandy 1000 EX.
These are specific functional observations, not certification of every
application, graphics mode, audio device or current release.

---

Windows applications shown here were supplied separately. This repository contains their screenshots, not their executable files. Use your own copies to reproduce those runs, or start with the included source examples.
