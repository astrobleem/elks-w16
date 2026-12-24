<div align="center">

# w16 for ELKS

**Win16 applications on 8086/8088 ELKS: native CGA, experimental VGA, and target-specific Tandy/PCjr graphics.**

Run selected Windows programs on an 8086-class ELKS guest without running Windows. Choose the display build that matches the machine. This is a development tree, not a preview release.

<a href="docs/screenshots/paintbrush-elks-logo-qemu-vga.png"><img src="docs/screenshots/paintbrush-elks-logo-qemu-vga.png" width="640" alt="Windows 3.0 Paintbrush on ELKS with a dark-blue ELKS logo drawn on its white canvas"></a>

**Windows 3.0 Paintbrush on ELKS · 640×480 VGA · QEMU**

The logo was drawn with Paintbrush’s line tool using emulated mouse input. This is an emulator capture, not a physical-hardware test. Paintbrush support is experimental: this drawing does not establish that every tool or file operation works.

[CGA setup](docs/build.md#cga-on-stock-elks) · [Experimental VGA setup](docs/build.md#experimental-vga-solitaire) · [Tandy/PCjr setup](docs/build.md#tandypcjr-user-space-build) · [Screenshots](docs/gallery.md) · [Technical guide](docs/technical.md) · [MIT license](LICENSE)

</div>

<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/reversi-board-after-moves-martypc-8088-framebuffer.png"><img src="docs/screenshots/reversi-board-after-moves-martypc-8088-framebuffer.png" alt="Windows 3.0 Reversi running under w16 on ELKS after several moves, captured in MartyPC 8088 emulation" width="480"></a></td>
    <td width="50%"><a href="docs/screenshots/clock-martypc-8088-analog-framebuffer.png"><img src="docs/screenshots/clock-martypc-8088-analog-framebuffer.png" alt="Windows 3.0 Clock in analog mode under w16 on ELKS, captured in MartyPC 8088 emulation" width="480"></a></td>
  </tr>
  <tr>
    <td align="center"><b>Reversi</b> · MartyPC, emulated 8088</td>
    <td align="center"><b>Clock</b> · MartyPC, emulated 8088</td>
  </tr>
</table>

`w16` loads a Windows NE executable, binds its supported Win16 imports to native handlers, and runs its code on ELKS. The Windows 3.0 examples use unchanged application executables; Windows 3.1 Minesweeper needs a converted private copy. Nano-X supplies display and input. No Microsoft executables or system files are included.

## Wonderland Royal Pinball: W16 vs Windows 3.0

A real Win16 game with an adaptive playfield, a compact scorecard, and original Wonderland artwork, running on the two operating environments.

<table>
<tr>
<td width="50%" align="center"><a href="docs/screenshots/w16-pinball-vga.png"><img src="docs/screenshots/w16-pinball-vga.png" width="640" alt="Wonderland Royal Pinball playing under W16 on ELKS in 640×480 VGA"></a><br><b>W16 on ELKS</b> · real mode, 640×480 VGA</td>
<td width="50%" align="center"><a href="docs/screenshots/pinball-windows30-vga.png"><img src="docs/screenshots/pinball-windows30-vga.png" width="640" alt="The same Wonderland Royal Pinball game playing under Microsoft Windows 3.0 in 640×480 VGA"></a><br><b>Windows 3.0</b> · real mode, 640×480 VGA</td>
</tr>
</table>

**W16 completed the same gameplay workload within 1.4% of native Windows 3.0.**

| Runtime | 300 game updates | Updates/sec | Final score |
| :--- | ---: | ---: | ---: |
| Windows 3.0 real mode | 17.741 s | 16.9 | 2,220 |
| W16 on ELKS real mode | 17.990 s | 16.7 | 2,220 |

Both runs used the exact same instrumented 8086-compatible Win16 executable, identical scripted flipper and plunger inputs, and the same QEMU 486 configuration (4 MB RAM, VGA, real mode, without CPU throttling). Three hundred timer-driven simulation updates completed with identical scoring. The captures are from the actual games running, not mockups. This is a timer-limited gameplay comparison; it is not a maximum-throughput or physical 8088 benchmark.

The final Wonderland Royal executable also played and exited cleanly under W16 in explicit VGA, EGA, monochrome CGA, and Tandy-specific 320×200×16 modes.

<a href="docs/screenshots/w16-pinball-tandy.png"><img src="docs/screenshots/w16-pinball-tandy.png" width="480" alt="Wonderland Royal Pinball in actual emulated Tandy 320×200 16-color graphics; the game has scored 20 points"></a>

**Tandy 1000 · DOSBox-X, emulated 8086 · mode 09h.** The matched raw-key Nano-X server and Tandy-reservation kernel ran the exact Royal EXE with a real emulated Space hold/release, flipper movement, scoring, and Alt+F4 returning to mode 03h. The earlier stock-kernel Tandy server with `mem=608` also rendered, completed scripted gameplay and exited, but its tty keyboard backend did not support held-key gameplay. The screenshot above is decoded from actual emulated video memory. These are functional emulator results, not physical EX speed measurements. On stock ELKS 0.9.3-dev with an authentic Tandy HX BIOS (86Box), the automatic selector also started the 16-color server and graphical program browser. The exact bundled Pinball executable loaded from the plain `pinball` command and drew its full table in mode 09h. A deterministic 300-tick Royal gameplay benchmark completed with score 2,220 and returned to text mode. This is emulator evidence, not a physical EX or held-key hardware test; initial detailed table drawing remains slow at 8088 speed.

<a href="docs/screenshots/w16-pinball-tandy-stock.png"><img src="docs/screenshots/w16-pinball-tandy-stock.png" width="480" alt="Exact bundled Wonderland Royal Pinball rendered in 16-color mode 09h on stock ELKS with the authentic Tandy HX BIOS"></a>

**Current Program Manager milestone:** stock Windows 3.0 Program Manager opens its Games group and launches and closes stock Solitaire on an emulated **4.77 MHz 8088, 640 KiB, stock scancode ELKS and 640×200 monochrome CGA**. The first full deal, child cleanup, recovered RAM and a responsive parent were observed using a lean shell-free boot and `w16 -T`. This is an emulator result. Full Program Manager on physical hardware is unverified; the open DLGTEST example has passed one Escape back to a working shell on a real Tandy 1000 EX in its separate hardware setup.

### Program Manager on CGA

Captured in the same 8088 emulator run on stock ELKS. Click either screenshot for the full-size capture.

<table>
<tr>
<td align="center"><a href="docs/screenshots/progman-games-stock-elks-8088-cga.png"><img src="docs/screenshots/progman-games-stock-elks-8088-cga.png" width="440" alt="Windows 3.0 Program Manager with Games selected in its Window menu"></a><br>Program Manager’s Games menu</td>
<td align="center"><a href="docs/screenshots/progman-solitaire-stock-elks-8088-cga.png"><img src="docs/screenshots/progman-solitaire-stock-elks-8088-cga.png" width="440" alt="Windows 3.0 Solitaire launched from Program Manager with all seven columns dealt"></a><br>Solitaire after the first deal</td>
</tr>
</table>

The supported programs and display configurations are listed below. This is not a general-purpose Windows compatibility environment.

### Try W16 and Pinball with EPT

Once the proposed W16 recipe is available in the official EPT nightly, install one package:

```sh
ept install -n w16
w16
```

With no arguments, `w16` opens a graphical Run/Explorer dialog. Browse folders and Windows EXEs; choose **Drives** (F2) to see actual mounted filesystems. Select a folder or EXE with the mouse or arrow keys, then **Open/Run** or Enter; use Up (or Backspace from the list) for the parent folder, Prev/Next or PgUp/PgDn for more entries, Tab to edit the path, and Esc to cancel. No filesystem is mounted automatically. Select an accessible mount to open that directory.

If Nano-X is already running, W16 uses that session’s display. At a text console it checks the BIOS and starts the matching bundled driver: VGA 640×480×16, EGA 640×350×16, onboard Tandy 320×200×16, or monochrome CGA 640×200. `MODE=VGA`, `MODE=EGA`, `MODE=CGA`, or `MODE=TANDY` explicitly select a driver; a configured `NXSERVER` is respected. No mode switch is attempted in an existing session.

**Stock Tandy EX/SX/HX:** Before starting graphics, reserve the 32 KiB shared video area at boot. If your machine is not already configured, run `vi /bootopts` (or your preferred editor), preserve your existing disk and console settings, add `mem=608` and `xms=off` on their own lines, and remove any UMB/HMA, RAM disk or dmesg allocation. Save and reboot. Then type `w16` or `pinball` normally. A cooperating kernel that reserves the same memory with `tandyvideo=1` can use the same server. The bundled driver checks the real onboard BIOS and live memory map before using video RAM; unsupported or unreserved configurations are refused instead of silently falling back to CGA. PCjr requires its [matching target-specific server and kernel setup](docs/build.md#tandypcjr-user-space-build).

![W16 graphical Run dialog displaying two actual ELKS mounted drives at 640×480 VGA in QEMU](docs/screenshots/w16-mounted-drives.png)

The proposed single package bundles **Wonderland Royal Pinball** (22,974 bytes). Type `pinball` to play, or browse to `/lib/w16/pinball.exe`. Use Space to start, then hold and release Space to plunge, **A/L** for flippers, **P** to pause, and **Alt+F4** to quit.

Pinball was exercised in real-mode ELKS 0.9.3-dev in QEMU, including plunger, ball motion, scoring and exit. If an existing Nano-X session uses the older text keyboard driver, held keys may not work: start `pinball` from the text console to use the matching raw-key driver. Physical XT speed and sound are not verified. Use `w16 program.exe` to run another compatible program directly, or `w16 --help` / `pinball --help` for help.


#### Free enough conventional memory

If W16 reports out of memory when starting a Windows program, check the free conventional memory with `meminfo -mf`. The tested emulated 486 had about 445 KiB free with an 8 KiB disk cache, and about 452 KiB free using XMS buffers. These are example configurations, not a guaranteed minimum. Use the existing cache settings first; change them only if you need to free more memory. On the machine where ELKS boots, back up its writable boot configuration first (choose a different backup name if it already exists):

```sh
cp /bootopts /boot.bak
```

Edit `/bootopts` with your usual text editor or, if its length is comfortably below the 1023-byte limit, append the appropriate settings below. Lines beginning with `#` are comments and do not set options. Use **one** of these alternatives.

**XT/8088 or a machine without XMS:** reduce the conventional disk buffer cache to 8 KiB.

```sh
echo "buf=8" >> /bootopts
```

**386/486 real-mode ELKS with working XMS:** keep a 64 KiB cache in extended memory.

```sh
echo "xms=on" >> /bootopts
echo "xmsbuf=64" >> /bootopts
echo "buf=64" >> /bootopts
```

Run `sync`, then restart ELKS and run `meminfo -mf` again before launching your Win16 program. This does not resize the disk or erase files, but a smaller conventional cache may slow disk operations. If ELKS cannot boot normally or the setting is unsuitable, restore `/boot.bak` to `/bootopts` from your working boot media and restart. Do not use the XMS alternative on an XT. Both configurations were tested in emulation only; use your existing hardware settings unless the app needs more memory.

## What runs

| Program | Working features | Where to get it |
| :--- | :--- | :--- |
| **HELLO16** | Drawing, colours, text, mouse and keyboard input | [Source included](test/hello16) |
| **DLGTEST** | Modal dialogs, resources, buttons, menus and string tables | [Source included](test/dlgtest) |
| **W16 Browse** | Choose a directory, open a bitmap and check its file signature; Escape returns to ELKS | [Keyboard smoke app](test/picker) · [Graphical bitmap picker example](test/browse) |
| **MBTEST** | Message boxes, icons and button results | [Source included](test/mbtest) |
| **Windows 3.1 Minesweeper** | Reveal cells, flag them and change board size on emulated 8086 | Bring your own supported WINMINE.EXE; convert a private copy as below |
| **Windows 3.0 Paintbrush** | Line drawing in colour; opens indexed BMPs on the experimental VGA configuration | Bring your own EXE and companion DLL |
| **Wonderland Royal Pinball** | Keyboard play, ball motion, scoring and exit in real-mode VGA, EGA and CGA; [Windows vs W16 timing and captures](#wonderland-royal-pinball-w16-vs-windows-30) | Bundled in the proposed EPT package |
| **BrushBench** | Original Win16 paint app; keyboard drawing and Undo in real-mode CGA; opened the 16-colour beach sample on real-mode VGA, both in QEMU | [Download `BRUSH.EXE`, source and animated demo](https://github.com/astrobleem/BrushBench-w16) |
| **Windows 3.0 WINVER** | Version dialog | Bring your own copy |
| **Windows 3.0 CLOCK** | Analog/digital display, timer, Settings menu, About and WIN.INI preferences | Bring your own copy |
| **Windows 3.0 REVERSI** | Play against the computer, menus, hints, cursors, accelerators and About | Bring your own copy |
| **Windows 3.0 Program Manager** | Groups and launch/close of Solitaire with `-T` on emulated 8088 CGA; full hardware support unverified | Bring your own EXE, configuration and group files |
| **Windows 3.0 SOLITAIRE** | First deal and close on emulated CGA; basic moves and Options on experimental VGA | Bring your own copy |
| **Windows 3.0 Notepad** | Open and save a text file, Find, Cut/Paste and grouped Undo on emulated 386 VGA; Word Wrap off, no printing | Bring your own copy; [build and memory settings](docs/build.md#notepad-and-pif-editor) |
| **Windows 3.0 PIF Editor** | Save a PIF and reopen it after reboot on emulated 8088 CGA; Advanced Options and hardware unverified | Bring your own copy; [48-window build and launch settings](docs/build.md#notepad-and-pif-editor) |

### Windows Entertainment Pack

The original game binaries were supplied separately and are not included. These are specific interactions exercised in QEMU with the experimental W16 compatibility build, not a claim that the full packs or every game path work.

| Games | What was exercised |
| :--- | :--- |
| **Taipei, Pegged, WinMine, TicTactics** | Remove a matching pair; make a peg jump; flag and reveal cells; make a board move |
| **Pipe Dream, TetraVex** | Place a connected pipe and send liquid through it; place a numbered tile |
| **FreeCell, TriPeaks** | Move a card to a free cell and send an ace home; play a card, uncover a hidden card, then play it |
| **Golf, Cruel** | Reach the original card tables; Golf also opened its About dialog |

[![Pipe Dream with green liquid crossing a player-placed pipe on ELKS in QEMU](docs/screenshots/wep-pipe-dream-flow-qemu.png)](docs/gallery.md#windows-entertainment-pack)

**Real-mode VGA:** Taipei loaded the full board, redrew it after removing a matching pair, and exited cleanly through Game → Exit. [Matching pair](docs/screenshots/wep-taipei-real-mode-vga-pair.png) · [About on 8086-class VGA](docs/screenshots/wep-taipei-real-mode-vga-about.png) · [Build settings](docs/build.md#taipei-on-real-mode-vga).

See the [game captures](docs/gallery.md#windows-entertainment-pack) for the actual runs. These results do not establish that W16 starts under the ELKS protected-mode kernel on a physical CompuADD.

**Real-mode VGA:** FreeCell opened the original deal #14185, showed the selected-card highlight, moved 10♣ to a free cell, and auto-promoted A♥ (Cards Left: 51). [Clean redraw capture](docs/screenshots/wep-freecell-real-mode-vga-move.png) · [Statistics after reboot](docs/screenshots/wep-freecell-real-mode-vga-stats.png) · [Build settings](docs/build.md#freecell-on-real-mode-vga).

**Real-mode VGA:** Pipe Dream drew the board and queue on an emulated 8088, carried liquid through 29 connected pipes, advanced to Level 2, and exited with code 0. [Flow capture](docs/screenshots/wep-pipe-dream-real-mode-vga-flow.png) · [Level 2 capture](docs/screenshots/wep-pipe-dream-real-mode-vga-level2.png) · [High Scores capture](docs/screenshots/wep-pipe-dream-real-mode-vga-scores.png) · [Build settings and limits](docs/build.md#pipe-dream-on-real-mode-vga).

**Real-mode VGA:** TriPeaks cleared all 28 tableau cards and dealt a second hand on an emulated 8088. A separate run accepted the exit penalty and exited cleanly. [Last card](docs/screenshots/wep-tripeaks-real-mode-vga-last-card.png) · [Second deal](docs/screenshots/wep-tripeaks-real-mode-vga-next-deal.png) · [Quit confirmation](docs/screenshots/wep-tripeaks-real-mode-vga-quit.png) · [Window and heap settings](docs/build.md#tripeaks-on-real-mode-vga).

**Real-mode VGA:** Golf played an entire hand to an empty stock and no legal move on an emulated 8088. A separate run verified undo, Game Records, About and a clean exit. [Finished hand](docs/screenshots/wep-golf-real-mode-vga-full-hand.png) · [Game Records](docs/screenshots/wep-golf-real-mode-vga-records.png) · [About](docs/screenshots/wep-golf-real-mode-vga-about.png) · [Build settings](docs/build.md#golf-on-real-mode-vga).

**Real-mode VGA:** Cruel displayed its Deal button and a mouse drag moved 2♦ onto its foundation, revealing 6♠. In another run, a 2♠ foundation move, Deal, Game Records, and a clean Game → Exit all worked in sequence. [Foundation move](docs/screenshots/wep-cruel-real-mode-vga-foundation.png) · [Redeal](docs/screenshots/wep-cruel-real-mode-vga-redeal.png) · [Build settings](docs/build.md#cruel-on-real-mode-vga).

**Real-mode VGA:** Pegged drew the original six-peg Cross board and reported a win after five jumps, leaving one peg in the center. [Starting board](docs/screenshots/wep-pegged-real-mode-vga-start.png) · [Solved board](docs/screenshots/wep-pegged-real-mode-vga-solved.png) · [Build settings and limits](docs/build.md#pegged-on-real-mode-vga).

**Real-mode Tandy:** The optional compact TetraVex runtime completed a 3×3 game by mouse on an emulated 8088 with 56 KiB of conventional RAM held back. It saved a named high score, showed it in both lists, and exited cleanly. [Solved board](docs/screenshots/wep-tetravex-compact-tandy-solved.png) · [Score table](docs/screenshots/wep-tetravex-compact-tandy-scores.png) · [Build settings and limits](docs/build.md#compact-tetravex-build-for-constrained-real-mode-guests).

### Tested machines and kernels

- **Physical CompuADD 386, VGA:** in the COMPUFC1 real-mode test build the first A♥ move was possible at 2:40 elapsed; the resignation message appeared at 4:40. This is a functional FreeCell result, not a general display or performance certification. On a **physical Tandy 1000 EX**, the open DLGTEST sample returned to a usable shell with Escape.
- **Real-mode ELKS, QEMU:** HELLO16 accepted keyboard input, and Browse navigated into a folder, opened `colors.bmp`, and returned to a usable shell on both CGA and VGA. Earlier **emulated 4.77 MHz 8088 XT** (544 KiB, VGA) and **86Box Tandy HX** runs also exercised Browse, not just startup.
- **Protected-mode ELKS, QEMU 486:** a matching experimental kernel and VGA server ran those same two open applications and returned to the prompt. This does not verify protected-mode operation on the physical CompuADD, PCjr, or arbitrary Win16 programs.

`src/w16` takes the name of a Windows executable. The [CGA launcher](packaging/ept/w16) passes a named EXE to the matching runtime, or opens its [graphical Run browser](packaging/ept/w16run.c) with no arguments; the two picker examples above are Windows programs, not part of the native runtime.

### Win16 API binding coverage

| Module | Bindings / named exports | Coverage |
| :--- | ---: | ---: |
| KERNEL | 78 / 192 | 40.6% |
| USER | 194 / 387 | 50.1% |
| GDI | 79 / 235 | 33.6% |
| **Total (default)** | **351 / 814** | **43.1%** |

This is a static comparison with the named exports in Windows 3.0’s `KRNL286.EXE`, `USER.EXE`, and `GDI.EXE`. The denominator counts unique named export ordinals (aliases count once); it excludes ordinal-only exports and other DLLs. The numerator counts entries W16 resolves by ordinal in its default configuration, including exported constants and raw entries, but not diagnostic traps. The optional region profile (`W16_RM_CLIP=1`) raises GDI to 86 / 235 (36.6%) and the total to 358 / 814 (44.0%). The separate opt-in PM companion remains at 328 ordinals; enabling only `W16_PM_WEP=1` binds 307 / 814 (37.7%). A binding does not prove correct behavior or that an application runs. See the app results above for what has actually been exercised.

### Display configurations

| Display build | Resolution | Emulator coverage |
| :--- | :--- | :--- |
| **CGA** | 640×200 monochrome or 320×200 four colours | IBM CGA with interpreted 4.77 MHz 8088; stock-scancode mono launch/close checks |
| **Experimental VGA** | 640×480, 16 colours | Paintbrush and Solitaire in QEMU; converted Minesweeper in QEMU and DOSBox-X 8086 mode |
| **Tandy / expanded PCjr** | 320×200, 16 colours | Tandy in 86Box and MartyPC; expanded PCjr in DOSBox-X |

A result on one display is not a claim about the others. For physical hardware, see the CompuADD FreeCell and Tandy DLGTEST results above. Neither establishes that full Program Manager works on hardware. See the [technical guide](docs/technical.md#patch-internals-and-emulator-measurements) for the test configurations.


<table>
  <tr>
    <td width="50%"><a href="docs/screenshots/hello16-colors-text-dosboxx-pcjr.png"><img src="docs/screenshots/hello16-colors-text-dosboxx-pcjr.png" alt="The source-built HELLO16 example showing coloured shapes, text and lines in DOSBox-X PCjr emulation" width="480"></a></td>
    <td width="50%"><a href="docs/screenshots/messagebox-question-icon-86box-8088.png"><img src="docs/screenshots/messagebox-question-icon-86box-8088.png" alt="The source-built MBTEST example showing a question icon and Yes and No buttons in 86Box 8088 emulation" width="480"></a></td>
  </tr>
  <tr>
    <td align="center"><b>HELLO16</b> · DOSBox-X, emulated PCjr</td>
    <td align="center"><b>MBTEST</b> · 86Box, emulated 8088</td>
  </tr>
</table>

[See the gallery →](docs/gallery.md) for VGA Solitaire, Clock and Reversi, and the Tandy/PCjr examples.

## Minesweeper compatibility diagnostic on an 8086-class guest

These tests use a temporary converted copy. They do not demonstrate direct launch of the original executable and are not a Tandy install procedure. The original game contains instructions introduced after the 8088. To reproduce the diagnostic on a build host, put NASM 2.16's `ndisasm` on your PATH and run:

```sh
python3 tools/winmine8088.py /path/to/original/WINMINE.EXE /tmp/mine8086.exe
```

The output path must not already exist. Copy that private output into your ELKS guest, start the patched VGA Nano-X server and run `w16 /path/to/mine8086.exe`. The Windows 3.1 edition uses `winmine.ini`; the retail Pack 1 edition uses `entpack.ini`. The Pack 1 record was observed in the running game, not verified after a cold boot. No Microsoft executable is distributed here. The transformer supports the known Windows 3.1 and retail Entertainment Pack 1 two-segment layouts, not arbitrary Windows programs.

The retail Entertainment Pack 1 edition completed an 8×8 Beginner game and showed its new 48-second record in Best Times under real-mode ELKS on DOSBox-X in 8086 CPU mode. A separate run revealed tiles and returned cleanly through Game → Exit.

[![Minesweeper Beginner Best Times in real-mode ELKS](docs/screenshots/wep-winmine-real-mode-vga-best-time.png)](docs/screenshots/wep-winmine-real-mode-vga-best-time.png)

**320×200 Tandy emulation:** The converted Pack 1 diagnostic drew all 64 Beginner squares and both counters. A serial mouse click revealed a square, and F10 → Exit returned code 0 despite the menu bar clipping at the top. With the same real-mode guest, the unchanged Pack 1 executable painted on the emulated 80186 but stopped before drawing on the strict 8086 setting. [Tandy diagnostic screenshot](docs/screenshots/wep-winmine-real-mode-tandy-reveal.png). No physical Tandy test or direct original-file support is claimed.

The earlier Windows 3.1 layout was tested separately. Mouse input revealed numbered squares and placed flags; the Game menu switched to an Intermediate board. This does not establish physical 8088 compatibility, original clock speed, or complete coverage of every game path. The legacy sound service reports no voices. The compact build retains API call tracing (`-t`) and error messages but omits detailed verbose logging and the allocation census to fit its two code segments.

## Solitaire on experimental VGA

[![Windows 3.0 Solitaire on ELKS after dealing three cards, captured in QEMU at 640×480 VGA](docs/screenshots/solitaire-stock-deal-qemu-vga.png)](docs/gallery.md#solitaire-on-experimental-vga)

The separately supplied Windows 3.0 executable runs in QEMU. Stock dealing, basic tableau moves, and Options have been tested; a full game and real hardware have not. See the [VGA setup and limitations](docs/build.md#experimental-vga-solitaire).

## Build it from source

Start with the **[build and run guide](docs/build.md)**. You will need:

- A built **ELKS 0.9.2** tree and its **ia16** cross toolchain. The normal runtime is a native ELKS **NE** executable and needs **`CONFIG_EXEC_OS2=y` and `CONFIG_EXEC_MMODEL=y`**. Ordinary CGA uses unmodified upstream ELKS; the stock keyboard route additionally needs **`CONFIG_KEYBOARD_SCANCODE=y`**. See [kernel setup](docs/build.md#2-prepare-elks).
- The pinned **Microwindows/Nano-X** checkout and three user-space baseline patches from the build guide. Keep each display server paired with the medium-model client archive used to link W16.
- **Open Watcom v2** for the included open Win16 examples, and a Linux host with Make, GCC, Python 3, Git and `patch`.

After preparing those trees, build the current CGA path from this repository's root:

```bash
export TOPDIR=/path/to/built-stock-elks
export MWDIR=/path/to/patched-microwindows
. "$TOPDIR/env.sh"
export CGA_OUT="$PWD/build/nanox-cga"
ELKS_KBD=scancode sh scripts/build-nanox-cga.sh
make -C src clean
make TOPDIR="$TOPDIR" MWDIR="$CGA_OUT"
```

Install `$CGA_OUT/nano-x` as `/bin/nano-x` and `src/w16` as `/bin/w16`. **`src/w16` is the default native NE output**, with three code groups, private task data and shared read-only constants. The old two-group a.out runtime no longer fits and is not a supported build. No kernel patch or Tandy framebuffer reservation is required for ordinary CGA. `CGA_MODE=color` selects 320×200 four-colour CGA; panning remains opt-in and consumes extra conventional memory.

Build the open dialog with `WATCOM=/path/to/open-watcom make samples`, copy `test/dlgtest/DLGTEST.EXE` to the guest, and run `w16 dlgtest.exe`. Let W16 autostart its nonpersistent server for the Escape-to-shell check. The scancode backend is US set-1 and must match the running kernel; BIOS-polling input cannot preserve all Alt shortcuts.

**Experimental VGA (640×480):**

```bash
export VGA_OUT="$PWD/build/nanox-vga"
ELKS_KBD=tty sh scripts/build-nanox-vga.sh
make -C src clean
make TOPDIR="$TOPDIR" MWDIR="$VGA_OUT"
```

Install that server and its matching `src/w16`. Earlier VGA application results came from the documented emulator configurations. They do **not** verify the current VGA driver on the exact stock-scancode setup: its console-lock integration for the raw backend is still missing. The `tty` recipe builds user space; it does not establish working stock-kernel Alt shortcuts or physical VGA support. See [VGA evidence and limitations](docs/build.md#experimental-vga-solitaire).

The target-specific [Tandy/PCjr fork builds](docs/build.md#tandypcjr-user-space-build) remain separate from ordinary CGA/VGA and require their own kernel setup.

With your own Windows 3.0 programs on the ELKS disk:

```sh
W16INI=/root/win.ini w16 clock.exe
w16 reversi.exe
```

For the experimental VGA Paintbrush setup shown above, put your own Windows 3.0 `pbrush.exe` and `pbrush.dll` in the working directory:

```sh
w16 -u -l PBRUSH=pbrush.dll pbrush.exe
```

`-l` binds the companion DLL explicitly. `-u` permits startup with unresolved imports; calling one stops the program rather than pretending the operation succeeded.

`-p` intentionally keeps Nano-X running after the application closes. For an owned nonpersistent server, W16 waits for server exit before returning the console, with a bounded timeout. `-T` enables the tested isolated Win16 child-task path; 640 KiB co-launches remain sensitive to boot processes and application memory needs. See the [build guide](docs/build.md) for keyboard and display limits.

### Protected-mode companion build (opt-in)

The default loader and the optional Entertainment Pack companion profile have different code/dispatch budgets. The latter adds explicit companion and auxiliary DLL initialization, and build-time options for screen regions and clipping. To build it, start with the toolchain and patched Microwindows checkout from the [build guide](docs/build.md); on your build host:

```sh
# TOPDIR = built ELKS; MWDIR = the baseline-patched Microwindows source.
python3 scripts/prepare-pm-companion.py build/pm-companion
cd build/pm-companion
VGA_OUT="$PWD/build/pm-vga" NANOX_REGIONS=1 NANOX_CLIP_QUERY=1 \
    sh scripts/build-nanox-vga.sh
make MWDIR="$PWD/build/pm-vga" W16_PM_WEP=1 W16_PM_SCREEN_REGION=1 \
    W16_PM_INDIRECT_BRUSH=1 W16_PM_CLIP_QUERY=1 W16_PM_TETRAVEX_USER=1 \
    W16_PM_CARDS=1 W16_PM_FREECELL=1 W16_PM_TRIPEAKS=1
```

Run only with an ELKS protected-mode kernel that implements W16 code sealing and INT 21h routing. The full profile was cross-built; HELLO16 and Browse ran in QEMU on the matching protected-mode guest with its original direct-VGA server. The newly compiled region/clip-query server was not part of that guest run. This is not a protected-mode hardware or full Entertainment Pack pass. The normal root build does not need this profile.

The [separate selector experiment](profiles/pm-selectors) pairs a W16 patch with an ELKS kernel patch for `MEM_GETEXEC` (a distinct executable selector for writable data). Its W16 changes target commit `0ed2600`, not the companion profile. They are not enabled by either build above and should not be applied to those sources as a drop-in upgrade.

## How it fits together

1. **Load the NE file.** Validate its segments and imports, allocate real-mode memory, and apply relocations.
2. **Bridge the Win16 calls.** 8086 assembly thunks switch between the application's stack and native ELKS handlers, including callbacks into the application.
3. **Draw through Nano-X.** USER handles windows, messages, menus and dialogs; GDI maps drawing to the Nano-X display, including 320×200 Tandy/PCjr and 640×480 VGA configurations.

The implementation includes local memory and resource handling, timers, accelerators, cursors, WIN.INI access and a subset of KERNEL/USER/GDI. See [how it works](docs/technical.md#how-it-works) and the [API list](docs/technical.md#what-is-supported) for the details.

## Know the limits

- **The Windows executable and the ELKS kernel have separate requirements.** W16 targets real-mode-compatible 8086/8088 Windows software. Running W16 on a supported protected-mode ELKS kernel does not add Windows protected-mode APIs or support for protected-mode-only Windows executables. Full 64 KiB segments and arbitrary Windows DLL loading remain unsupported. The Paintbrush example explicitly binds its companion DLL.
- **A small Win16 API subset.** Many applications require APIs that are not implemented. By default, unsupported imports are reported before the application starts.
- **Basic UI and graphics.** Bitmap transfers, indexed image formats, editable text and file-dialog lists cover the exercised cases, not the full Windows APIs. Modeless dialogs and full window management remain unsupported. The system menu implements Close only.
- **Conventional memory matters.** The entire application must fit; memory is not discarded or moved. The default is one Win16 task. The opt-in `-T` isolated child-launch path was exercised on real-mode ELKS; it is not general Windows multitasking.
- **Emulation is not hardware validation.** In particular, the DOSBox-X PCjr runs use a fast fixed-cycle configuration and do not establish real-PCjr performance.

The full [limitations list](docs/technical.md#what-is-not-yet) is the best place to check before trying another program. `tools/w16census.py` can inspect an NE executable's imports, resources and memory needs.

## Explore the repository

| Path | Contents |
| :--- | :--- |
| [`src/`](src) | NE loader, Win16 API implementations and 8086 call thunks |
| [`test/`](test) | Source-built Win16 example applications |
| [`tests/`](tests) | Host loader checks, malformed inputs, keyboard checks and ELKS emulator drivers |
| [`tools/`](tools) | NE inspection, disassembly and import-coverage tools |
| [`dependencies/`](dependencies) · [`patches/`](patches) | Nano-X base patch and license; experimental VGA capture and pixel extensions |
| [`docs/`](docs) | Build guide, implementation details and real emulator captures |

For the host loader checks:

```sh
WATCOM=/path/to/open-watcom make test
```

This builds the examples and checks the host-side loader and resources, **not execution of 16-bit code**. Optional checks need an ELKS or Microwindows tree; the [build guide](docs/build.md#host-side-checks) explains the prerequisites and skipped sections.

## License

The `w16` implementation and source examples are under the [MIT license](LICENSE). Patches to ELKS and Microwindows retain their [upstream licenses](dependencies/README.md). Open Watcom also has its own license.

The screenshots show prior emulator runs with the source examples and separately supplied Windows 3.0 applications. Microsoft Windows binaries are **not distributed** in this repository.
