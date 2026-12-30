# w16 for ELKS

**Run compatible Windows 3.0 applications on 8086/8088 ELKS, without running Windows.**

W16 is a native Win16 compatibility layer. It loads Windows NE executables, implements a growing subset of the Windows API, and uses Nano-X for graphics and input.

[Install with EPT](#install) · [Windows metafiles](#windows-metafiles) · [Screenshots](docs/gallery.md) · [Build from source](docs/build.md) · [Technical guide](docs/technical.md)

<a href="docs/screenshots/w16-pinball-vga.png"><img src="docs/screenshots/w16-pinball-vga.png" width="640" alt="Wonderland Royal Pinball running under W16 on ELKS in 640×480 VGA"></a>

*Wonderland Royal Pinball, running under W16 in real-mode ELKS.*

## Install

W16 is available from the official [EPT repository](https://ept-repo.com/) as a stable release and a nightly build. With a network-connected ELKS machine and EPT installed:

```sh
ept install w16
```

For the latest development build, use `ept install -n w16`. The EPT repository may lag the [latest GitHub release](https://github.com/astrobleem/elks-w16/releases/latest) until its recipe is updated. To install the exact v0.1.3 release without EPT, copy [W16.TAR](https://github.com/astrobleem/elks-w16/releases/download/v0.1.3/W16.TAR) to ELKS and, as root, extract it from `/` with `tar xf /path/W16.TAR` (use the actual file path). No decompressor is needed.

The package includes W16, the graphical program browser, matching Nano-X servers and **[Wonderland Royal Pinball](https://github.com/astrobleem/wonderland-pinball)**. No separate Windows installation is needed.

### Optional indexed graphics preview

[Packed 4-bit graphics](docs/packed4.md) accelerate large opaque bitmap
copies on 16-color displays. A separate `w16p4` launcher runs a matched
W16 and Nano-X pair alongside the regular installation. Programs such as
REV/88 can also send a scaled strip of pixels with a single Win16 call.

### Runtime profiles

The ordinary `w16` package is Full. W16 source also builds two fixed, lower-memory variants:

| Profile | API coverage | EPT package |
| :--- | :--- | :--- |
| Full (default) | All implemented Win16 APIs, including memory metafiles | `w16` |
| Lean | Same API coverage as Full, including memory metafiles; less resident memory using native cold banks and lazy bitmap descriptors | `w16lean` |
| Small | Everyday windows, dialog, text, file/memory and basic GDI APIs; metafiles and other specialized APIs omitted | `w16small` |

The alternative EPT recipes are nightly-only until a release containing these profiles is tagged and the stable recipes are enabled. Once the package appears in `ept list -n`, install just one:

```sh
ept install -n w16lean
# or, for the smaller API subset:
ept install -n w16small
```

Each replaces the previous W16 package at the same paths; continue to type `w16` or `pinball`. To return to stable Full, run `ept install w16`. Small rejects imports it does not implement; switch to Lean or Full for those programs. These EPT variants require real-mode ELKS, not EMS. See [build profiles](docs/build.md#general-purpose-runtime-profiles) for source-build flags.

## Run Windows programs

Type `w16` at the ELKS prompt to open the graphical program browser.

<a href="docs/screenshots/w16-mounted-drives.png"><img src="docs/screenshots/w16-mounted-drives.png" width="480" alt="W16 graphical Run dialog showing actual mounted ELKS drives"></a>

- Browse folders and select an EXE, then press Enter or click **Open/Run**.
- F2 shows mounted drives; Backspace goes up a folder; Tab edits the path; Esc cancels.
- Run an EXE directly with `w16 /path/to/program.exe`.
- Type `pinball` to launch the included game. Space starts/plunges, A/L operate the flippers, P pauses and Alt+F4 quits.

## Windows metafiles

**W16 supports an in-memory subset of the standard Windows Metafile (WMF) format.** A Win16 application can record a drawing once, retain its GDI commands and replay the drawing into a window or bitmap instead of storing a raster image. This is part of ordinary graphics compatibility for applications that compose and reuse vector drawings.

- `CreateMetaFile(NULL)` and `CloseMetaFile` record an in-memory drawing.
- `PlayMetaFile` replays supported records; `EnumMetaFile` and `PlayMetaFileRecord` let an application inspect, skip, stop or play the unmodified current record.
- `GetMetaFileBits` and `SetMetaFileBits` expose or accept validated standard memory WMF bytes through the existing global-memory handle; `DeleteMetaFile` releases it.

Supported records include straight lines, rectangles, ellipses, stock and basic pens/brushes, and drawing color and mode settings. The original [METABIT example](test/metabit/METABIT.C) was tested in real-mode ELKS emulation with Full and Lean: the original recording and a separately copied raw WMF both replayed with exact expected pixels, and both handles were released cleanly.

Use **Full** (default, `W16_PROFILE=full W16_NATIVE_OVL=0`) or **Lean** (`W16_PROFILE=lean W16_NATIVE_OVL=4`) for applications that import metafile APIs. In Lean, applications make the same calls. Playback and the seven additional metafile entrypoint handlers are in native cold bank 6; W16 loads that code from its own executable on first use of the bank and retains it until the task exits. The WMF data itself remains ordinary owned memory, not EMS/XMS storage or compressed data. Small deliberately omits all eight metafile entrypoints, so an application importing them fails the strict import check. See [build flags and limits](docs/build.md#memory-metafile-support).

This is not a general WMF file viewer or converter: filename-backed creation, file-based `GetMetaFile` and `CopyMetaFile`, unsupported WMF records, compressed metafile backing and Enhanced Metafiles (EMF) are not implemented.

## Display and memory

The EPT launcher detects the graphics adapter at the text console, or reuses an existing Nano-X session without switching its mode.

| Bundled graphics mode | Resolution |
| :--- | :--- |
| VGA | 640×480, 16 colours |
| EGA | 640×350, 16 colours |
| CGA | 640×200, monochrome |
| Tandy | 320×200, 16 colours |

Override automatic detection with `MODE=VGA`, `MODE=EGA`, `MODE=CGA`, or `MODE=TANDY`. A configured `NXSERVER` is respected. Four-colour CGA and expanded PCjr have separate [source build configurations](docs/build.md).

**Tandy EX/SX/HX:** The onboard graphics server requires the 32 KiB video-memory reservation. On stock ELKS, back up the existing `/bootopts` before editing it:

```sh
cp /bootopts /boot.bak
```

Preserve the boot-file header, disk and console settings. Set `mem=608` and `xms=off` on separate lines; remove UMB/HMA, RAM disk and dmesg allocations that conflict with the reservation. Save, run `sync`, then reboot. The server checks the onboard BIOS and live memory reservation before using graphics. A machine already correctly configured with the cooperating Tandy-reservation kernel does not need this change.

**Low conventional memory:** The v0.1.3 GitHub release archive uses an earlier compact native-overlay build. Newer Lean retains Full API coverage with lower resident memory; Small saves more by omitting specialized APIs. Both use native overlays in their packaged builds. Check `meminfo -mf` if an app fails to load. An XT without XMS can free conventional RAM by setting `buf=8` in `/bootopts` (8 KiB disk buffers). Use existing settings first. On a real-mode 386/486 with working XMS, an alternative is `xms=on`, `xmsbuf=64`, `buf=64`. Back up and reboot after changing settings, and restore your original configuration if boot fails. Memory needs depend on the program, server and resident ELKS processes. The compact build ran Wonderland Pinball with working XMS on a physical CompuADD 386; a separate emulated real-mode VGA test ran Pinball with networking present. This is not a claim that networking or sound was tested on that physical machine.

## What runs

These are examples of applications exercised during development, not a promise that every operation or display configuration works. Use your own Windows application files.

Registered private modeless resource dialogs with an owning-module window procedure, 30-byte dialog window-extra storage and no separate dialog procedure are supported in the normal compact real-mode build (`W16_NATIVE_OVL=4`, `W16_RM_CLIP=0`). Other private dialog-class combinations and profiles retain the unsupported-class refusal. Standard dialogs are unchanged.

| Applications | Exercised functionality |
| :--- | :--- |
| Windows 3.0 Clock, Reversi, WINVER | Drawing, menus, gameplay and dialogs |
| Solitaire, Program Manager | First deal; Program Manager can launch and close Solitaire with `-T` in a lean emulated setup |
| Notepad, PIF Editor | Text editing, Word Wrap, save and reopen; PIF save and reload. Some options remain unsupported. |
| Windows 3.0 Calendar | Long appointment, Home/End navigation, save and reopen after cold boot |
| Paintbrush | Experimental VGA drawing and indexed BMP loading with its companion DLL |
| BrushBench | [Original Win16 paint app](https://github.com/astrobleem/BrushBench-w16), with source, download and animated demo |
| Windows Entertainment Pack | Selected interactions in Taipei, Pegged, Pipe Dream, FreeCell, TriPeaks, Golf, Cruel and others; some require specific build settings |
| Minesweeper | [8086 conversion diagnostic](tools/winmine8088.py) for the supported Windows 3.1 and Pack 1 variants, using your own copy |

<table>
<tr>
<td width="50%"><img src="docs/screenshots/reversi-board-after-moves-martypc-8088-framebuffer.png" alt="Reversi running on ELKS in MartyPC emulation" width="440"><br><b>Reversi</b> · emulated 8088</td>
<td width="50%"><img src="docs/screenshots/paintbrush-elks-logo-qemu-vga.png" alt="Paintbrush drawing the ELKS logo under W16 in QEMU" width="440"><br><b>Paintbrush</b> · experimental VGA</td>
</tr>
</table>

[See the screenshot gallery](docs/gallery.md) and [application-specific setup](docs/build.md) for actual emulator captures and settings.

## Performance: W16 vs Windows 3.0

**W16 completed the same 300-update Pinball workload within 1.4% of Windows 3.0:** 17.990 vs 17.741 seconds, with the same final score of 2,220. Both used the identical instrumented game, scripted inputs and QEMU 486 configuration (4 MB RAM, VGA, real mode). This is a timer-driven emulator comparison, not a physical 8088 throughput benchmark. [W16 capture](docs/screenshots/w16-pinball-vga.png) · [Windows 3.0 capture](docs/screenshots/pinball-windows30-vga.png).

<a href="docs/screenshots/w16-pinball-tandy-stock.png"><img src="docs/screenshots/w16-pinball-tandy-stock.png" width="440" alt="Wonderland Royal Pinball on stock ELKS in authentic emulated Tandy HX mode 09h"></a>

*Stock ELKS, authentic Tandy HX BIOS in 86Box, 320×200×16. Pinball gameplay, keyboard controls, and the mounted-drive browser passed on this emulated 4.77 MHz 8088 with stock ELKS. Initial table drawing remains slow; available conventional RAM matters.*

Physical testing includes Wonderland Royal Pinball on a CompuADD 386 with XMS (gameplay and clean exit), FreeCell moves and resignation on a CompuADD 386, and a Tandy 1000 EX returning from DLGTEST to the shell. These are specific functional tests, not certification of every app or display.

## Build and develop

See the [build guide](docs/build.md) for the supported ELKS toolchain, matching Nano-X source, sample programs, display configurations and protected-mode experiments. The [technical guide](docs/technical.md) covers the loader, API implementations, diagnostics and limits.

The current source binds 367 of 814 unique named Windows 3.0 KERNEL, USER and GDI export ordinals (45.1%). An import binding is not proof that a program works. Real-mode compatibility is the focus; protected-mode-only Windows programs are not supported, and memory and application support vary. Unsupported imports normally stop an application before it starts.

`w16 --help` and `pinball --help` display available options. `tools/w16census.py` inspects an NE executable's imports, resources and memory needs.

[MIT license](LICENSE) · No Microsoft Windows executables or system files are distributed in this repository.
