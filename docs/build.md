# Build and run

[← Project overview](../README.md) · [Screenshot gallery](gallery.md) · [Technical guide](technical.md)

This is a source build for an experimental ELKS graphics stack. Start with the included example applications; they do not require Microsoft software. Commands below assume a **Bash shell on Linux** and use absolute paths so that changing directories does not change their meaning.

## 1. Get the sources and tools

You need:

- Git, Make, GCC, Bash, Python 3 and `patch` on the host.
- An ELKS 0.9.2 tree with its ia16 cross toolchain and built libc. Follow that tree's `BUILD.md` for host packages and toolchain setup.
- The Microwindows checkout below. Use the specified revision because the patches are written against it.
- [Open Watcom v2](https://github.com/open-watcom/open-watcom-v2) for the Win16 samples. Set `WATCOM` to the installation root containing `binl64/` or `binl/`, `h/` and `lib286/`.

```bash
git clone https://github.com/astrobleem/elks-w16.git
cd elks-w16
export W16DIR="$PWD"

# Choose a sibling directory for the display-server source.
git clone https://github.com/ghaerr/microwindows.git ../microwindows
export MWDIR="$(cd ../microwindows && pwd)"
git -C "$MWDIR" checkout ac1063aec73d341db04d5f08aa8eb601215a69bc
```

No Windows SDK, DDK, ROM image or Windows installation media is needed to build the samples. To run WINVER, CLOCK, REVERSI or SOLITAIRE, supply your own **Windows 3.0** copies; these are not downloaded or included by the build.

## 2. Prepare ELKS

Choose the kernel for the machine. Ordinary CGA uses upstream ELKS without source patches; Tandy/PCjr framebuffer reservations are separate historical fork configurations. Do not mix their kernel objects.

### CGA on stock ELKS

```bash
git clone https://github.com/ghaerr/elks.git ../elks-stock
git -C ../elks-stock checkout v0.9.2
export TOPDIR="$(cd ../elks-stock && pwd)"
```

Follow that tree's `BUILD.md` to build the ia16 toolchain, libc and system. Enable **`CONFIG_EXEC_OS2=y` and `CONFIG_EXEC_MMODEL=y`** for the native W16 NE executable. For the tested local keyboard route, use **`CONFIG_CONSOLE_DIRECT=y` and `CONFIG_KEYBOARD_SCANCODE=y`** on an IBM-PC target. No Tandy/PCjr reservation, UART, EMS or graphics-keyboard kernel patch is needed for this CGA route. Build and boot the same configuration whose headers are used below.

`ELKS_KBD=scancode` selects the user-space US set-1 decoder through stock raw-console ioctls. BIOS-polling and serial input use the existing `tty` backend; polling discards some Alt distinctions before user space can recover them. International layouts and physical VGA with the new raw backend are unverified.

The ordinary VGA user-space build is experimental. Earlier VGA emulator results do not prove the current stock-scancode combination: the VGA driver's raw-keyboard console-lock lifecycle has not been integrated. Do not apply a kernel patch merely to infer support for that combination.

### Tandy fork configuration

```bash
git clone --branch tandy-video-v0.9.2 --single-branch \
  https://github.com/astrobleem/elks.git ../elks-tandy
export TOPDIR="$(cd ../elks-tandy && pwd)"
patch -d "$TOPDIR" -p1 < "$W16DIR/elks-graphics-keys.patch"
```

Follow [`BUILD.md` on the Tandy branch](https://github.com/astrobleem/elks/blob/tandy-video-v0.9.2/BUILD.md) to build the ia16 toolchain, configure ELKS and build the system. Enable **`CONFIG_EXEC_OS2=y` and `CONFIG_EXEC_MMODEL=y`**: the current `w16` output is native NE with far code.

For a fresh tree, the normal ELKS sequence is:

```bash
cd "$TOPDIR"
mkdir -p cross
tools/build.sh
. ./env.sh
make menuconfig
make all
cd "$W16DIR"
```

The branch supplies the kernel-side video-memory reservation. On the **ELKS boot disk**, add `tandyvideo=1` to `/bootopts` to opt in. The driver checks that the kernel reserved a supported framebuffer before using it. This branch targets the original-Tandy memory layout, not every machine with a Tandy label. Read its [`Documentation/tandy-video.txt`](https://github.com/astrobleem/elks/blob/tandy-video-v0.9.2/Documentation/tandy-video.txt) before choosing a machine configuration.

### Expanded PCjr fork configuration

```bash
git clone --branch pcjr-video-v0.9.2 --single-branch \
  https://github.com/astrobleem/elks.git ../elks-pcjr
export TOPDIR="$(cd ../elks-pcjr && pwd)"
patch -d "$TOPDIR" -p1 < "$W16DIR/elks-graphics-keys.patch"
patch -d "$TOPDIR" -p1 < "$W16DIR/elks-pcjr.patch"
```

This target requires **640 KB** and the branch's `pcjr-640.config`. Stock 128 KB PCjr systems are unsupported. After building the toolchain using the branch's `BUILD.md`, configure and build from the clean PCjr tree:

```bash
cd "$TOPDIR"
. ./env.sh
cp pcjr-640.config .config
make kconfig
make include/autoconf.h
make all
cd "$W16DIR"
```

The PCjr kernel **and its matching MINIX bootloader must be installed together**. The load and relocation addresses differ from the default build; replacing only the kernel on a normal ELKS disk is not enough. Read the branch's PCjr documentation before constructing an image. PCjr support is selected by `CONFIG_HW_PCJR`; it is **not** enabled by the Tandy `tandyvideo=1` option.

`elks-pcjr.patch` makes reserved low memory available after boot staging and corrects the BIOS timer accounting. The prior full-suite PCjr runs need that additional memory. See [patch details](technical.md#patch-internals-and-emulator-measurements).

### Historical fork keyboard patch

The fork recipes above use `elks-graphics-keys.patch`; it is not required by the stock-scancode CGA route. It lets Alt+F4 and Alt+Space reach graphical applications, and fixes the relevant BIOS-keyboard sequences for the PCjr. It changes graphics-mode handling while retaining text-mode console switching. Without it, mouse-based closing is still available, but some keyboard shortcuts do not work. Rebuild the kernel after applying it.

## 3. Build Nano-X and w16

Apply these **user-space** baseline patches once, in order, to the pinned Microwindows revision from step 1. Their Tandy/PCjr filename does not require a kernel reservation when building CGA or VGA.

```bash
patch -d "$MWDIR" -p1 < "$W16DIR/dependencies/microwindows-tandy-pcjr.patch"
patch -d "$MWDIR" -p1 < "$W16DIR/nanox-w16.patch"
patch -d "$MWDIR" -p1 < "$W16DIR/nanox-tandyfast.patch"
cd "$W16DIR"
. "$TOPDIR/env.sh"
```

### CGA build

```bash
export CGA_OUT="$W16DIR/build/nanox-cga"
ELKS_KBD=scancode sh scripts/build-nanox-cga.sh
make -C src clean
make TOPDIR="$TOPDIR" MWDIR="$CGA_OUT"
export NANOX_SERVER="$CGA_OUT/nano-x"
```

The default mode is 640×200 monochrome. Set `CGA_MODE=color` on the helper command for 320×200 four colours; keep its output directory and matching W16 client separate. In the real-mode QEMU test, redirecting diagnostics (for example, `w16 app.exe 2>/tmp/w16.log`) avoided a startup stall with diagnostics going to the graphics console. The 320×200 [capture](gallery.md#messagebox-on-320200-cga) shows the complete message and buttons; it is not a hardware test. Panning is opt-in, requires a shadow framebuffer and has additional conventional-memory and performance costs. Do not enable it for a first test. Set `CGA_SAVETEXT=1` in the server environment to preserve all four CGA text pages and restore the previous text mode/page on exit. The server compresses repeated character/attribute pairs and falls back to a raw copy, at most 16 KiB of conventional memory. When explicitly requested, failure to reserve the backup leaves the original text console intact. Leave it unset on memory-tight 640 KiB boots.

Dynamic clipping regions are off by default. Set `NANOX_REGIONS=1` on the CGA helper to build a matching server and client with regions enabled. The default output directory gains a `-regions` suffix (for example, `build/nanox-cga-regions` or `build/nanox-cga-color-regions`). If you set `CGA_OUT` explicitly, choose a separate directory for each variant. Rebuild W16 with that directory as `MWDIR` and install its matching server, or set `NXSERVER` to the corresponding server on ELKS. Do not mix region-enabled clients and region-disabled servers.

The default build produces **`src/w16`**, a native ELKS NE executable with three code groups, private task data, a shared read-only bank and lazy UI storage. `src/w16-ro.ne` is the same build artifact under its internal name. The old two-code-group a.out runtime exceeds its segment limits and is no longer a supported target. The kernel needs `CONFIG_EXEC_OS2=y` and `CONFIG_EXEC_MMODEL=y`; this is distinct from the Windows NE program supplied as input to W16.

Copy the matching server and runtime as described below. Run the open DLGTEST first and press Escape once; an owned nonpersistent server is awaited before returning to the shell. The wait is bounded at 30 seconds and reports failure if the server does not exit. An already-running server or one started with `NXPERSIST=1` is not awaited.

The CGA path has interpreted 4.77 MHz 8088/IBM CGA coverage, including stock Program Manager opening Games and launching/closing Solitaire on a lean 640 KiB stock-scancode setup. The separate physical Tandy result is limited to DLGTEST Escape-to-shell; full hardware Program Manager is unverified.

### Experimental VGA Solitaire

```bash
export VGA_OUT="$W16DIR/build/nanox-vga"
ELKS_KBD=tty sh scripts/build-nanox-vga.sh
make -C src clean
make TOPDIR="$TOPDIR" MWDIR="$VGA_OUT"
export NANOX_SERVER="$VGA_OUT/nano-x"
```

This builds the 640×480, 16-colour server, matching medium-model client and native NE runtime from the current source. The helper also exports the font source needed to build W16. **Do not infer stock-scancode VGA support from this build recipe.** The existing VGA driver's console-lock handling is not ready for the raw keyboard backend. The `tty` backend retains its existing input limitations on unpatched polling/scancode kernels.

Earlier QEMU VGA runs exercised stock Solitaire dealing, basic moves and Options, and Paintbrush drawing. Those results used their recorded emulator/kernel setups, not a verification of this exact stock-scancode configuration. VGA hardware, all game commands and a full game remain unverified. Supply your own Windows 3.0 files; no proprietary files are included. Historical permissive runs used `-u`, which binds missing imports to diagnostic traps, not implementations.

### Tandy/PCjr user-space build

For the fork kernel configurations in step 2:

```bash
sh scripts/build-nanox.sh
make -C src clean
make TOPDIR="$TOPDIR" MWDIR="$MWDIR"
export NANOX_SERVER="$MWDIR/src/bin/nano-x"
```

The helper also builds the small-model client archive and target display utilities. Keep small- and medium-model archives separate. Kernel reservations and the target-specific bootloader requirements belong to these fork configurations, not ordinary CGA/VGA.

All helpers keep each server paired with the client archive used by W16. Clean `src` when switching display builds. They build user space only and do not install or patch the guest kernel.

## 4. Build the sample applications

```bash
cd "$W16DIR"
export WATCOM=/path/to/open-watcom
make samples
```

This builds all three source examples:

- `test/hello16/HELLO16.EXE`
- `test/dlgtest/DLGTEST.EXE`
- `test/mbtest/MBTEST.EXE`

You can build one example directly with its `build.sh`, for example:

```bash
WATCOM=/path/to/open-watcom sh test/hello16/build.sh
```

The examples use 8086 instructions and the Win16 medium memory model. DLGTEST also uses Python 3 to generate its icon and named-resource table.

## 5. Put the files on an ELKS disk

Use a copy of a bootable disk image for the chosen target. The repository does not distribute a ready-made OS image or a physical-disk installer.

Copy the built files to the guest, using your usual ELKS file-transfer or image tools:

| Host file | Suggested ELKS path |
| :--- | :--- |
| `$NANOX_SERVER` from the chosen build | `/bin/nano-x` |
| `$W16DIR/src/w16` (native NE) | `/bin/w16` |
| `$W16DIR/test/hello16/HELLO16.EXE` | `/root/hello16.exe` |
| `$W16DIR/test/dlgtest/DLGTEST.EXE` | `/root/dlgtest.exe` |
| `$W16DIR/test/mbtest/MBTEST.EXE` | `/root/mbtest.exe` |

Let W16 autostart `/bin/nano-x` for the normal close-to-shell path. `NXSERVER` can select another exact server path. `NXPERSIST=1` deliberately keeps an autostarted server alive; it is not suitable for an Escape-to-text-console smoke. Historical Tandy automation installs the server as `nano-color` instead.

For a **MINIX filesystem image** already compatible with the selected kernel, ELKS's `mfs` utility can copy files into the image. Work on an unmounted image copy, never the active emulator disk. For example:

```bash
# Set this to your own working copy of a compatible image.
export IMAGE=/path/to/working-copy.img
mfs "$IMAGE" cp "$NANOX_SERVER" /bin/nano-x
mfs "$IMAGE" cp "$W16DIR/src/w16" /bin/w16
mfs "$IMAGE" cp "$W16DIR/test/hello16/HELLO16.EXE" /root/hello16.exe
mfs "$IMAGE" cp "$W16DIR/test/dlgtest/DLGTEST.EXE" /root/dlgtest.exe
mfs "$IMAGE" cp "$W16DIR/test/mbtest/MBTEST.EXE" /root/mbtest.exe
```

This copies applications only. It does **not** configure the kernel, bootloader, boot options or emulator devices for you.

### Optional Tandy regression image

[`tests/mkimage.sh`](../tests/mkimage.sh) constructs a 20 MB, MBR-wrapped MINIX image with boot-time automation. It is a development helper for the Tandy workflow, not a general PCjr installer. It needs the built ELKS system, Nano-X, all three sample programs and `w16`.

```bash
cd "$W16DIR"
ELKS_ROOT="$TOPDIR" MWDIR="$MWDIR" \
  bash tests/mkimage.sh w16-demo skipwinver skipclock skipreversi
```

It produces `w16-demo.img` and `w16-demo-mbr.img` and refuses to overwrite existing outputs. Build and output paths must not contain whitespace. The skip flags leave out the separately supplied Microsoft applications; to include your own files, pass whitespace-free paths in `W16_EXTRA`. See the script for flags and image geometry.

The image configuration, staging directory and intermediate image are isolated in a temporary directory. Upstream image generation can still rebuild the ELKS kernel and bootblocks, so use a disposable, fully built ELKS checkout and keep working boot media separate.

## 6. Run on ELKS

Boot the matching kernel and disk in the configured emulator. From the guest shell:

```sh
cd /root
nano-color -p &
w16 hello16.exe
w16 dlgtest.exe
w16 mbtest.exe
```

- `-p` keeps Nano-X alive between applications. Without it, the server exits when the client closes.
- If a single real-mode application runs out of its declared local heap, try `w16 -H 8192 app.exe` to reserve at least 8 KiB before loading. This does not move memory, change the EXE, or bypass missing APIs.
- Run **one Win16 application at a time**.
- HELLO16 closes with Esc or Q; its exit code is the number of keys typed.
- DLGTEST returns 1 for OK/Enter and 2 for Cancel/Esc. Those are application results, not loader errors.
- Use the system-menu Close command, or Alt+F4 with the keyboard patch, to close an application. Alt+Space opens the system menu.

With your own Windows 3.0 copies in `/root`:

```sh
w16 winver.exe
W16INI=/root/win.ini w16 clock.exe
w16 reversi.exe
```

Clock's Settings menu switches display mode and opens About. Reversi supports mouse play, Game → Hint, Backspace, Skill selection and About. Other Help commands display a message because there is no Help viewer.

### Notepad and PIF Editor

On an emulated VGA 386, stock Windows 3.0 Notepad opened a CRLF file, accepted keyboard edits and saved the exact expected bytes back to disk. Use `w16 -H 8192 notepad.exe C:\SAMPLE.TXT`. On the 640 KiB VGA test image this required reducing the heap on a copy of the Nano-X server to 24 KiB (`chmem -h 24576 /path/to/nano-x`). Keep Word Wrap off. W16 exposes a display driver, not a printer or spooler. Find located and selected a matching word. Edit → Cut and Paste was verified with the task-local clipboard. Edit → Undo reversed a run of typing. Physical-hardware operation remains unverified.

On an emulated 8088 with CGA, the unchanged Windows 3.0 PIF Editor opened its main form, opened File with Alt+F, saved a test PIF, and exited through Alt+F4. The saved PIF contained the entered program name and window title. Both fields reappeared after rebooting and reopening the file; its bytes did not change. Build with `W16_RM_LARGE_WINDOWS=1` and launch with `w16 -H 6144 pifedit.exe`. The main form has 34 controls; it does not fit the default profile. This does not verify its Advanced Options dialog, VGA within 640 KiB, or physical hardware.

## Host-side checks

The host build checks loading and resources using simulated memory. **It does not run the application's 16-bit instructions or validate an emulator display.**

```bash
cd "$W16DIR"
WATCOM=/path/to/open-watcom make test
```

Or build the samples once, then rerun just the loader suite:

```bash
make host
bash tests/hosttest.sh
```

The default suite covers NE loading and relocation, malformed files, allocation failures, resources, dialogs, menus and WIN.INI access, with AddressSanitizer/UndefinedBehaviorSanitizer mutation checks. Optional sections are skipped unless you provide their dependency trees:

```bash
ELKS_TOPDIR="$TOPDIR" MWDIR="$MWDIR" bash tests/hosttest.sh
```

Use a patched ELKS tree for the keyboard and headless-kernel checks. With `MWDIR`, the suite also checks menu-key handling against Nano-X headers. Without those variables, a successful result can still contain skipped sections; read the output rather than treating it as a full graphics-system pass. `W16_PRIVATE=/path/to/your/windows30` adds resource checks for your own uppercase `WINVER.EXE`, `CLOCK.EXE` and `REVERSI.EXE` files.

## If something fails

- **`ia16-elf-gcc` not found:** build the ELKS toolchain and source its `env.sh` from Bash. Check that `$TOPDIR/cross/bin` is on `PATH`.
- **Missing `libnano-X-medium.a` or undefined `GrCheckNextEvent`:** rebuild the matching Nano-X archive with the applicable script above before building `w16`. The compact client needs the synchronous event reader; an older archive does not supply it.
- **Patch failure:** confirm the correct ELKS branch or Microwindows revision and check whether the patch is already applied. Do not blindly reapply it or accept partial hunks.
- **No colour display or refused framebuffer:** check the target kernel, memory layout and video reservation. The Tandy boot option and PCjr build selection are different mechanisms.
- **Alt shortcuts missing:** rebuild both the patched ELKS kernel and the patched Nano-X server.
- **Out of memory:** the application and graphics stack share conventional memory. On PCjr, the 640 KB configuration and `elks-pcjr.patch` are essential for the documented suite.
- **Unsupported import or executable:** compatibility is limited to the implemented API and real-mode NE format. Try `w16 -n program.exe` to check loading, or inspect it with `tools/w16census.py` on the host.

Use `w16 -v program.exe` for a log or `w16 -t program.exe` for API/INT 21h tracing. The [runtime reference](technical.md#runtime-reference) documents every option and loader exit code.


### Taipei on real-mode VGA

Build the paired region-capable Nano-X VGA server/client with
`ELKS_KBD=tty NANOX_HEAP=0x2000 NANOX_REGIONS=1` using
`scripts/build-nanox-vga.sh`. Build W16 against that client with
`W16_RM_RESOURCE_BITMAPS=1 W16_RM_CLIP=1 W16_RM_RLE4=1`. The resource profile keeps
small uncompressed tiles file-backed until written. Clipping is needed
to preserve the rest of the board after a move.

Start the matching Nano-X server before running W16 on the memory-constrained
guest. From the directory containing your original `tp.exe` and
`aboutwep.dll`, run `w16 -l ABOUTWEP=aboutwep.dll tp.exe`.
The full board, a matching pair, and Game → Exit were verified in an
emulated VGA real-mode session. A separate 8086-class VGA session verified
the full board and the same pair with the original game EXE and a locally
converted ABOUTWEP.DLL. The unmodified DLL is not 8086-safe. These are not
Tandy, physical machine, or protected-mode results.

Help → About uses a dialog and bitmap from the bound ABOUTWEP DLL, not
from Taipei's EXE. On the 8086-class VGA guest the converted DLL displays
the title, credits and complete original Entertainment Pack graphic.
RLE4 support decodes the color graphic. Standard dialogs on 640×480 or
larger use an 8×16 VGA dialog base so controls sized in pixels do not clip.
[About capture](screenshots/wep-taipei-real-mode-vga-about.png).


For a fresh VGA login with a PS/2 mouse, copy [this short launcher](../scripts/taipei-rm-vga.sh) alongside your `tp.exe` and `aboutwep.dll`. Source it with `. ./taipei-rm-vga.sh` so a second shell does not consume conventional memory.

### FreeCell on real-mode VGA

Use the same region-capable Nano-X + W16 build flags as
[Taipei](#taipei-on-real-mode-vga). From a directory containing your original
FreeCell game and DLLs, run:

```sh
w16 -l CARDS=cards.dll -L weputil.dll freecell.exe
```

`-l` binds the executable's statically imported DLL. The separate `-L`
argument pins one auxiliary DLL in the task so existing Win16 code can
obtain its exported procedures using `LoadLibrary` and `GetProcAddress`.
Only those preselected images are visible. There is no guest-controlled
DLL path search, and `FreeLibrary` releases a logical reference without
unmapping a CLI-pinned library before task teardown.

The game was run with the unmodified FreeCell EXE and its two original DLLs
in a DOSBox-X 386-class emulator, under real-mode ELKS with VGA and 640 KiB.
On deal #14185, 10♣ highlighted, moved to the first free cell, and A♥
automatically moved to a foundation. The result showed Cards Left: 51.
Game → Exit and OK on the resignation notice returned code 0.
The same move left 10,855 unexpected changed pixels before the bitmap
changes, and none afterward, excluding the cards, cursor, counter, and
the king graphic that follows the pointer. A separate DOSBox-X 8086-class
VGA guest replayed the same deal, highlight, move and clean exit with the
unmodified game and CARDS.DLL, and a locally converted 8086-safe WEPUTIL.DLL.
Neither run is a physical Tandy or Tandy video-mode result.

A longer 8086-class run also moved 3♣ onto 4♦ and then 2♦ onto 3♣,
without visible redraw trails. After exiting a fresh game as a loss, an
emulator reboot retained the saved count. The Statistics dialog showed zero
losses this session and one total loss. [Statistics capture](screenshots/wep-freecell-real-mode-vga-stats.png).

The resource bitmap profile caches source rows and can retain small card
graphics with different palettes without duplicating all their decoded
pixels. The region profile keeps screen-to-bitmap readback independent
of the source DC's drawing region while retaining Nano-X's window and
occlusion checks. The selected-card inversion runs only on the indexed
16-color path.


### Pipe Dream on real-mode VGA

Use the same region-capable Nano-X server and optional bitmap, clip, and RLE4
profiles as [Taipei](#taipei-on-real-mode-vga). With privately supplied
Entertainment Pack files, run:

```sh
w16 -l WEPUTIL=weputil.dll pipe.exe
```

The original Best of Windows Entertainment Pack PIPE.EXE ran under stock
real-mode ELKS in DOSBox-X's 8086 CPU mode, with 640 KiB and VGA. This run
used a locally converted 8086-safe WEPUTIL.DLL. The board and pipe queue
drew, and liquid flowed through an 18-piece run on the ordinary build.
A longer mouse replay using an API-trace-only build carried liquid through
29 connected pieces with three scraps and cleared the Level 1 distance
requirement. Once flow ended, clicking inside the board advanced to
Level 2 with the carried score of 1,950. Game → Exit returned code 0.
[Level 1 route](screenshots/wep-pipe-dream-real-mode-vga-flow.png) ·
[Level 2 board](screenshots/wep-pipe-dream-real-mode-vga-level2.png).
The next-level prompt is not reliably legible. The functional replay ran
at increased emulator cycles. This is not a physical 8088 timing or Tandy
video test.

For **Game → High Scores** use the roomy VGA profile. On the build host,
make a compact runtime from the game and the 8086-safe companion:

```sh
python3 tools/w16compact.py --large-windows --heap-kib 14 \
  --output w16pipe pipe.exe weputil.dll
```

Use the same region-enabled VGA Nano-X server with a 14 KiB heap
(`chmem -h 14336 /path/to/nano-x` on a **copy** of the server). Run
`w16pipe -l WEPUTIL=weputil.dll pipe.exe` from a writable guest directory.
The earlier 40-window build supplied enough slots and heap for the
30-control score dialog. On the emulated 8088, an earned score of 50
accepted a name, drew it in both score lists, saved to the game's own
score file, and exited with code 0. A cold boot reopened the saved
score in both lists.
[High Scores capture](screenshots/wep-pipe-dream-real-mode-vga-scores.png).

The tall atlas uses bounded far memory. The bitmap profile adds indexed
memory-DC AND/OR operations for sprite masks. The clip profile implements
IntersectClipRect; CreateFont stores a logical font but uses the system
font when drawing, just like CreateFontIndirect.


### TriPeaks on real-mode VGA

Build the [Taipei VGA profile](#taipei-on-real-mode-vga) with
`W16_RM_LARGE_WINDOWS=1` as well. This keeps room for 48 Win16 windows;
the default remains 32. TriPeaks keeps 32 windows live and its first-run
name dialog needs five additional slots including the dialog itself.
On a **copy** of the matching region-enabled VGA Nano-X server, use
`chmem -h 14336 /path/to/nano-x` under ELKS before starting it. The
default 8 KiB heap ran out while drawing the overlapping card windows.

Run in a writable directory with your own game and auxiliary DLL:

```sh
w16 -L weputil.dll tripeaks.exe
```

The unmodified Best of Windows Entertainment Pack EXE, with a locally
converted 8086-safe WEPUTIL.DLL, dealt the full three-peak table on
real-mode ELKS in DOSBox-X 8086 mode. A stock draw changed the waste;
7 → 8 → 9 → 10 → J cleared five bottom-row positions, exposing cards
above. Game → Exit displayed the penalty confirmation; Yes returned
exit code 0. [Exposed cards](screenshots/wep-tripeaks-real-mode-vga-moves.png)
· [Confirmation](screenshots/wep-tripeaks-real-mode-vga-quit.png).

A separate replay on the same build removed all 28 tableau cards, ending
with A♠ on K♠. After the table cleared, F2 dealt a visibly different second
hand without restarting W16. [Last card](screenshots/wep-tripeaks-real-mode-vga-last-card.png)
· [Second deal](screenshots/wep-tripeaks-real-mode-vga-next-deal.png).
The emulated mouse replay opened and dismissed the Game menu between
actions to get a fresh screen capture before confirming each move.

This is a functional replay with increased emulator cycles, not an 8088
speed or physical Tandy result. Hall of Fame has not been verified.
No Microsoft binaries are included.


### Golf on real-mode VGA

Use the [Taipei VGA profile](#taipei-on-real-mode-vga). The standard
32-window W16 build and 8 KiB Nano-X heap were sufficient in this replay.
Supply your own original game, CARDS library and About library:

```sh
w16 -l CARDS=cards.dll -L aboutwep.dll golf.exe
```

The original Best of Windows Entertainment Pack GOLF.EXE and CARDS.DLL
ran on 640 KiB real-mode ELKS in DOSBox-X's 8086 mode. Only ABOUTWEP.DLL
was locally converted for 8086. Q♥ moved from the sixth column onto
J♥. Game → Backup restored the affected column and waste pile
pixel-for-pixel. Drawing from stock changed the waste to a king.
Game Records displayed aligned columns and kept its list read-only on
a mouse click. Help → About drew the original Microsoft graphic and
credits, and Game → Exit returned code 0.

[Game Records](screenshots/wep-golf-real-mode-vga-records.png) ·
[About Golf](screenshots/wep-golf-real-mode-vga-about.png).

A separate mouse replay removed 17 of the 35 tableau cards and drew all
16 stock cards. The final waste was 9♣, with neither an 8 nor a 10
exposed to play. [Finished hand](screenshots/wep-golf-real-mode-vga-full-hand.png).
This is functional coverage, not a physical 8088 timing test. The callback
support is for resident Win16 procedures and supported built-in
control defaults, not an implementation of all Win16 control behavior.


### Cruel on real-mode VGA

Use the [Taipei VGA profile](#taipei-on-real-mode-vga). Supply the original
`cruel.exe` and `cards.dll` from the first Windows Entertainment Pack:

```sh
w16 -l CARDS=cards.dll cruel.exe
```

On 640 KiB real-mode ELKS in DOSBox-X's 8086 mode, the original app
created its Deal button as a child of a regular window. A mouse drag
moved 2♦ to the diamond foundation and revealed 6♠ in the source pile.
[Foundation move](screenshots/wep-cruel-real-mode-vga-foundation.png).
The command above, without an auxiliary DLL, reached the full board and
returned code 0 from Game → Exit in a separate run.
The button support is limited to standard and default push buttons plus
the existing owner-drawn dialog buttons. Physical timing, a full game
and the optional About library are not covered by this test.

In a second emulated 8088 run, moving 2♠ onto its foundation and
clicking Deal left all twelve tableau positions visible and kept 2♠ on
the foundation. Game Records opened and closed, then Game → Exit
returned code 0 in the same run. The screenshots describe what rendered,
not how quickly it will render on a physical system.
[Redeal](screenshots/wep-cruel-real-mode-vga-redeal.png).


### Pegged on real-mode VGA

Use the [Taipei VGA profile](#taipei-on-real-mode-vga), the original
Pack 1 `pegged.exe`, and a locally converted 8086-safe `aboutwep.dll`:

```sh
w16 -l ABOUTWEP=aboutwep.dll pegged.exe
```

On 640 KiB real-mode ELKS in DOSBox-X's 8086 mode, all 68 import
references resolved. Five mouse drags solved the six-peg Cross board
and left the final peg in the center. Pegged displayed its own
`You Win!` dialog. After closing it, Game → Exit returned code 0
in the same run.
[Starting board](screenshots/wep-pegged-real-mode-vga-start.png) ·
[Solved board](screenshots/wep-pegged-real-mode-vga-solved.png) ·
[Win dialog](screenshots/wep-pegged-real-mode-vga-win.png).
The original Pack 1 game has a redraw bug: after a drop it calls
`ReleaseDC` before the `BitBlt` that copies the new peg into its
off-screen board. That copy fails, and another drag can paint over the
still-playable peg. The optional host-side development helper
`tools/pegged-dc-fix.py ORIGINAL COPY` moves the release after the
copy for the verified edition. It creates a separate EXE and refuses
to overwrite any file. There is no W16 redraw workaround and the game
does not need Python to run.

The corrected copy retained all three pegs after the third jump, won
the puzzle after five jumps, and exited with code 0 on the same 8086
guest. [Corrected third jump](screenshots/wep-pegged-real-mode-vga-drag.png).
The rasterizer supports solid cosmetic arcs on screen and selected
bitmaps, using the selected pen without filling the interior. This is
a functional emulator result, not a physical 8088 timing test.


### General-purpose runtime profiles

The normal build is `W16_PROFILE=full` (the default, native overlay mode 0).
Lean and Small are fixed general-purpose profiles, not application-specific
runtimes. Use the same paired Nano-X configuration for all profiles:

```sh
make W16_PROFILE=full W16_NATIVE_OVL=0 TOPDIR="$TOPDIR" MWDIR="$MWDIR"
make W16_PROFILE=lean W16_NATIVE_OVL=4 TOPDIR="$TOPDIR" MWDIR="$MWDIR"
```

Lean retains Full's implemented API catalog and uses lazy bitmap descriptors
and additional native cold entries to reduce initial resident conventional
memory. Lean requires native overlay mode 4. These banks are part of the
ordinary W16 executable and are loaded when needed; no EMS or new kernel
extension is required.

To build the fixed SMALL everyday-app profile:

```sh
make W16_PROFILE=small W16_NATIVE_OVL=4 TOPDIR="$TOPDIR" MWDIR="$MWDIR"
```

SMALL is not tied to a particular EXE. It keeps ordinary windows, messages,
menus, dialog controls, text/editing, clipboard, timer/input, file and memory
APIs, and basic GDI drawing and device-dependent bitmaps. It does not export
metafiles, DIB transfer/creation, flood fill, LineDDA, bitmap physical
dimensions, advanced MDI/shell drag and icon serialization, or the legacy
GlobalNotify/GlobalLRUNewest/GetHeapSpaces/DirectResAlloc entrypoints. A
program that needs an omitted API fails the strict import check: use Lean
or Full instead. SMALL allocates bitmap descriptors on demand without reducing
the supported bitmap handle limit. All three profiles install as `w16`.

The optional independent application-specific compact builder below is
unchanged. SMALL supports native overlay modes 0, 2, 3 and 4; historical
mode 1 specifically implements full metafile playback and is full-only.
Change profiles with the same Make command: profile-dependent objects are
rebuilt automatically.

For an EPT-style stage, use the existing pinned Microwindows archive and
optional pinned Pinball executable:

```sh
W16_PROFILE=lean W16_NATIVE_OVL=4 sh packaging/ept/build-cga.sh MICROWINDOWS_TARBALL PINBALL.EXE
# Alternatively W16_PROFILE=small with W16_NATIVE_OVL=4.
```

The EPT builder defaults to Full mode 0. Mode 4 uses the matching low-memory
VGA server and launcher, validates all five native cold banks for the
selected profile, and stages the same filenames for each profile. Alternative
packages replace one another rather than installing three runtimes in parallel.

### Memory metafile support

Full and Lean implement the same eight ordinary Win16 memory-metafile
entrypoints: `CreateMetaFile`, `CloseMetaFile`, `PlayMetaFile`,
`EnumMetaFile`, `PlayMetaFileRecord`, `GetMetaFileBits`, `SetMetaFileBits`
and `DeleteMetaFile`. Use a NULL filename for recording. The supported
in-memory stream is a validated standard WMF (header type 1, versions
0x0100 and 0x0300), not an image conversion or a compressed data format.
Supported records are lines, rectangles, ellipses, stock or basic
pen/brush creation and selection/deletion, foreground/background color,
background mode and ROP2. Enumeration callbacks can inspect, skip, stop
and play the unmodified current record.

Build with the default `W16_PROFILE=full W16_NATIVE_OVL=0` for the
ordinary resident runtime, or `W16_PROFILE=full W16_NATIVE_OVL=4` for the
compact Full runtime. `W16_PROFILE=lean W16_NATIVE_OVL=4` retains the same
metafile API coverage and places the seven recording, enumeration and
bits/lifecycle entrypoint handlers in the existing native cold bank 6
along with playback. Ordinary application calls are unchanged. If that
bank is not already loaded, the first call needing it loads its code
from the W16 executable. Loaded banks stay resident until task exit; the
metafile data is separate, ordinary conventional global memory.
Historical Full-only overlay mode 1 moves playback into a single cold
bank; it is not needed for metafile support. Small omits the entire
family and rejects imports by either name or ordinal even with missing-
import diagnostics enabled.

Recording is limited to four concurrent metafile DCs and 4 KiB per
recording. The bounded playback parser accepts up to 256 records and 12
object creations within a valid memory handle (maximum 0xfff0 bytes).
File/filename WMF operations, compressed backing, EMF and arbitrary
unimplemented records are outside this subset. Moving native API code into
a cold bank does not compress the recorded WMF bytes or use EMS/XMS.

The [METATEST source example](../test/metarec/METATEST.C) exercises
recording, callback enumeration, record playback and refusal/cleanup;
[METABIT](../test/metabit/METABIT.C) checks the original and an independent
copy of its raw memory WMF, handle identity and deletion. METABIT passed
in native real-mode ELKS emulation on both Full and Lean, with both
24x24 drawings matching every expected pixel and clean return to the
shell. This does not establish arbitrary WMF file compatibility.

### Compact TetraVex build for constrained real-mode guests

`tools/w16compact.py` keeps only the Win16 imports of the supplied
application and DLLs, then builds a separate 8086 runtime. It does not
change the standard W16 build or either input file. It rejects
applications that look up APIs dynamically, and the resulting runtime
is not a replacement for full W16.

For the locally converted 8088-compatible Best of TetraVex pair, use
the same region-capable Tandy Nano-X client and server as the normal
Tandy build. On the development host:

```sh
TOPDIR=/path/to/built/elks MWDIR=/path/to/paired/nanox \
  python3 tools/w16compact.py --output tetw16 tetravex.exe weputil.dll
```

On the guest, start the matching server and run
`tetw16 -l WEPUTIL=weputil.dll tetravex.exe`. No Python is needed on
the guest. No game files are included.

The emulated 8088 Tandy kept the normal mode 09h framebuffer reservation
and 608 KiB of ELKS-visible RAM. The earlier full runtime hit TetraVex's
306×222 bitmap allocation limit with 32 KiB deliberately held back, and
could not start Nano-X with 48 KiB held back. The first compact runtime
placed a tile and exited at 48 KiB but reported “Out of Memory” at 56 KiB.
At that point it had 36,032 bytes free in total, with a largest extent of
31,248 bytes. Smaller bitmap banks alone did not resolve the failure.

The current compact build allocates bitmap descriptors only for live
handles. It keeps the same handle and bitmap-size limits, using 3,072
fewer bytes of fixed data. With 56 KiB held back, it drew the board,
moved a tile, and returned code 0 from Game → Exit. At 64 KiB held
back it still reported “Out of Memory.” These controlled allocator
tests do not establish timing or compatibility on a physical Tandy.
[Tile placed](screenshots/wep-tetravex-compact-tandy-tile.png).

At the same 56 KiB setting, all nine tiles could be placed by mouse.
The original high-score prompt accepted a keyboard-entered name and
the 30-control score table showed it in both the Hall of Fame and
Today's High Scores. Game → Exit returned code 0 in the same run,
and the test disk retained the score. Decorative frames no longer
cover the edit or labels. The table's optional icon is still absent.
[Solved board](screenshots/wep-tetravex-compact-tandy-solved.png) ·
[Score table](screenshots/wep-tetravex-compact-tandy-scores.png).

Using the same source before the descriptor change and the same Tandy
Nano-X client, the full NE runtime was 231,746 bytes and the first
compact one was 177,498 bytes. The current compact runtime is 177,946 bytes.

### Optional REV/88 sound broker and PC-98

The default W16/EPT package remains unchanged and silent. To build the
experimental typed W16SFX broker, select Lean or Small with
`W16_NATIVE_OVL=4 W16_SFX_BROKER=1`. Build its small native helper with
`TOPDIR=/path/to/elks sh scripts/build-w16snd.sh` and install just that
helper as `/lib/w16/w16snd` (executable).

For real-mode PC-98, the existing Microwindows PC-98 driver can be built
with `NANOX_DISPLAY=pc98 W16_EPT_LOW_RAM=1 W16_OPTIONAL_COM1=1` using
`scripts/build-nanox-vga.sh`. Use its matching medium client archive
and headers for W16's `MWDIR`, and select the installed PC-98 server
with `NXSERVER`. The PC-98 driver is 640x400x16; use the existing tty
keyboard backend. The 639 KiB emulator test used a compact kernel
bootopts profile: `heap=22000 task=8 file=36 inode=52 buf=16 cache=4`,
XMS off. This is not an automatic boot-configuration change.

Set `W16_SFX=26k` for the idle 26/K YM2203 board on real-mode PC-98;
`tandy`, `adlib` and `speaker` remain separate IBM-PC choices.
Only one backend may own the cooperative audio lease. Do not run
another hardware sound player concurrently. The broker refuses a
wrong platform or protected mode; mute, watchdog expiry and exit
silence the owned voices. The optional guest interface transports
bounded effect frames, never hardware addresses. A PC-98 emulator
was used for testing; physical PC-98 operation is not yet verified.
