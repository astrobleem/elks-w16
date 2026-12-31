# W16 for ELKS

**Run compatible Windows 3.0 applications on 8086/8088 ELKS without running Windows.**

W16 loads real-mode Win16 executables and provides Windows API services using Nano-X. One Lean runtime includes all implemented APIs, without requiring EMS.

<a href="docs/screenshots/w16-pinball-vga.png"><img src="docs/screenshots/w16-pinball-vga.png" width="640" alt="Wonderland Royal Pinball running under W16 on ELKS in 640×480 VGA"></a>

*[Wonderland Royal Pinball](https://github.com/astrobleem/wonderland-pinball), included with W16.*

## Install

[Download W16.TAR](https://github.com/astrobleem/elks-w16/releases/latest/download/W16.TAR) from the [latest release](https://github.com/astrobleem/elks-w16/releases/latest). Copy it to ELKS and extract it as root, using its actual path:

```sh
cd /
tar xf /path/W16.TAR
```

Or use [EPT](https://ept-repo.com/) on a network-connected machine: `ept install w16`. The [updated single-package recipe](https://github.com/sammothxc/ept/pull/39) is pending, so use the release archive for the latest version.

## Run

```sh
w16                       # Browse for Windows programs
w16 /path/to/program.exe  # Run your own compatible EXE
pinball                   # Play the included game
```

The launcher automatically selects the bundled Nano-X server for VGA, EGA, CGA or Tandy graphics. [Packed 4-bit graphics](docs/packed4.md) accelerate large indexed copies on matching 16-color servers, with fallback elsewhere. **Tandy EX/SX/HX owners:** read the [32 KiB video-memory reservation instructions](docs/technical.md#tandy-exsxhx) before starting graphics.

Applications exercised include Clock, Reversi, Notepad, Solitaire and selected Windows Entertainment Pack games. Compatibility and available memory vary; Windows system files are not included.

## Documentation

- [Screenshots and tested applications](docs/gallery.md) · [Performance](docs/gallery.md#historical-performance-and-physical-scope)
- [Display, memory and troubleshooting](docs/technical.md#display-and-memory)
- [Command reference](man/w16.1) and [Pinball controls](man/pinball.1) (also `man w16` and `man pinball` if installed on ELKS)
- [Build from source](docs/build.md) · [Technical guide](docs/technical.md) · [WMF support](docs/build.md#memory-metafile-support)

[MIT license](LICENSE)
