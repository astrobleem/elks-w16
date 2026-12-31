#!/usr/bin/env python3
"""Build a compact native W16 for an explicitly supplied static Win16 NE program."""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile


MODULES = dict(B="KEYBOARD", G="GDI", K="KERNEL", L="SHELL",
               P="PBRUSH", S="SOUND", U="USER", X="W16SFX")
DYNAMIC = {("KERNEL", x) for x in
           (50, 95, 166, "GETPROCADDRESS", "LOADLIBRARY", "WINEXEC", "LOADMODULE")}
ENTRY = re.compile(r'^\s*\{\s*([BGKLPSUX]),\s*(\d+),\s*W16_RO_STRING\("([^"]+)"\)')


def ne_imports(path):
    """Read the resident module name and static relocation targets, not code."""
    b = path.read_bytes()
    if b[:2] != b"MZ":
        raise ValueError(f"{path}: not a DOS MZ/Win16 NE file")
    ne = struct.unpack_from("<I", b, 0x3c)[0]
    if b[ne:ne+2] != b"NE":
        raise ValueError(f"{path}: not a Win16 NE file")

    def word(off):
        return struct.unpack_from("<H", b, off)[0]

    def name(at):
        n = b[at]
        if not n or n > len(b) - at - 1:
            raise ValueError(f"{path}: invalid NE name")
        return b[at+1:at+1+n].decode("ascii").upper()

    flags = word(ne+0x0c)
    shift = word(ne+0x32) or 9
    # Match ne_load: early Windows linkers can leave the target OS unset.
    if flags & 8 or shift > 15 or b[ne+0x36] not in (0, 2):
        raise ValueError(f"{path}: not a supported real-mode Windows NE file")
    resident = name(ne+word(ne+0x26))
    segs, refs, names = (ne+word(ne+i) for i in (0x22, 0x28, 0x2a))
    modules = [name(names+word(refs+2*i)) for i in range(word(ne+0x1e))]
    used = set()
    for i in range(word(ne+0x1c)):
        page, size, seg_flags, _ = struct.unpack_from("<4H", b, segs+i*8)
        if not page or not seg_flags & 0x100:
            continue
        off = (page << shift) + (size or 65536)
        count = word(off)
        if off+2+8*count > len(b):
            raise ValueError(f"{path}: truncated NE relocation table")
        for j in range(count):
            _, mode, _, mod, target = struct.unpack_from("<BBHHH", b, off+2+8*j)
            kind = mode & 3
            if kind in (1, 2):
                if not 1 <= mod <= len(modules):
                    raise ValueError(f"{path}: invalid NE module index")
                used.add((modules[mod-1], target if kind == 1 else name(names+target)))
    return resident, bool(flags & 0x8000), used


def compact_table(source, inputs):
    inspected = [ne_imports(p) for p in inputs]
    if inspected[0][1] or any(not is_dll for _, is_dll, _ in inspected[1:]):
        raise ValueError("supply the application first, then its DLLs")
    libraries = {name for name, is_dll, _ in inspected if is_dll}
    if len(libraries) != len(inspected)-1 or libraries & set(MODULES.values()):
        raise ValueError("duplicate library or a library that shadows a built-in module")
    needed = set().union(*(items for _, _, items in inspected))
    if needed & DYNAMIC:
        raise ValueError("dynamic API lookup or program loading is not supported in this profile")
    needed = {item for item in needed if item[0] not in libraries}
    start, stop = source.index("api_table[]"), source.index("const int api_count")
    kept, covered = [], set()
    for line in source[start:stop].splitlines(keepends=True):
        m = ENTRY.match(line)
        if not m:
            kept.append(line)
            continue
        keys = {(MODULES[m[1]], int(m[2])), (MODULES[m[1]], m[3].upper())}
        if keys & needed:
            kept.append(line)
            if "API_MISSING" not in line:
                covered.update(keys)
    if missing := needed - covered:
        names = ", ".join(sorted(f"{module}.{target}" for module, target in missing))
        raise ValueError(f"unresolved static imports: {names}")
    return source[:start]+"".join(kept)+source[stop:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--large-windows", action="store_true",
                        help="allow 40 Win16 windows instead of 32")
    parser.add_argument("--heap-kib", type=int, choices=(10, 14), default=10,
                        help="Win16 runtime heap in KiB (default: 10)")
    parser.add_argument("inputs", type=Path, nargs="+", metavar="EXE_OR_DLL")
    a = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    try:
        if a.output.exists():
            raise FileExistsError(a.output)
        topdir, mwdir = (Path(os.environ[k]).resolve(strict=True) for k in ("TOPDIR", "MWDIR"))
        table = compact_table((root/"src/api.c").read_text(), a.inputs)
        with tempfile.TemporaryDirectory(prefix="w16compact-") as tmp:
            build = Path(tmp)
            src = build/"src"
            src.mkdir()
            for p in (root/"src").iterdir():
                if (p.is_file() and p.name != "rasterfont-data.h" and
                        (p.suffix in (".c", ".h", ".S") or p.name == "Makefile")):
                    shutil.copyfile(p, src/p.name)
            (src/"api.c").write_text(table)
            shutil.copytree(root/"scripts", build/"scripts")
            cc = build/"ia16-compact"
            cc.write_text('#!/bin/sh\nexec ia16-elf-gcc -ffunction-sections -fdata-sections -DW16_LAZY_BITMAPS "$@"\n')
            cc.chmod(0o755)
            subprocess.run(["make", "-C", str(src), "W16_PROFILE=full",
                            f"CC={cc}", f"TOPDIR={topdir}",
                            f"MWDIR={mwdir}", "W16_RM_CLIP=1", "W16_RM_RLE4=1",
                            "W16_RM_RESOURCE_BITMAPS=1", "W16_RM_PATTERN_BRUSH=1",
                            f"W16_RM_LARGE_WINDOWS={int(a.large_windows)}",
                            f"W16_NE_HEAP={a.heap_kib * 1024}", "w16-ro.ne"], check=True)
            with a.output.open("xb") as dst:
                dst.write((src/"w16-ro.ne").read_bytes())
                os.fchmod(dst.fileno(), 0o755)
    except (OSError, KeyError, IndexError, ValueError, struct.error, subprocess.SubprocessError) as exc:
        parser.exit(1, f"{parser.prog}: {exc}\n")


if __name__ == "__main__":
    main()
