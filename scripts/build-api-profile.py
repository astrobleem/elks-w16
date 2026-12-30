#!/usr/bin/env python3
"""Build an optional W16 runtime for a set of local Win16 applications.

The default runtime is unchanged. This developer-only builder compiles a copy
of the source with just the API entries identified by the existing strict NE
loader. The reduced runtime still validates and allocates every guest segment.
Other or dynamically requested APIs may be absent; never silently stub them.
No input executables or generated source tables are included in the output.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MODULES = "KUGPSLB"
ROW = re.compile(r"^\s*\{\s*([KUGPSLBX]),\s*(\d+),")
BEGIN = "const struct api W16_RO_FAR api_table[] = {\n"
BROKER_ROWS = {
    '{X,1,W16_RO_STRING("Acquire"),0,0,H(x_SoundAcquire)},',
    '{X,2,W16_RO_STRING("Frame"),4,0,H(x_SoundFrame)},',
    '{X,3,W16_RO_STRING("Release"),0,0,H(x_SoundRelease)},',
}


def collect_apis(loader, programs):
    needed = set()
    for program in programs:
        proc = subprocess.run([str(loader), "-I", str(program)],
                              text=True, stdout=subprocess.PIPE, check=True)
        for line in proc.stdout.splitlines():
            m = re.fullmatch(r"api (\d+) (\d+)", line)
            if m:
                mod, ordinal = map(int, m.groups())
                if not 0 <= mod < len(MODULES):
                    raise ValueError("unknown API module")
                needed.add((MODULES[mod], ordinal))
    if not needed:
        raise ValueError("no supported built-in API imports")
    return needed


def project(source, needed):
    begin = source.index(BEGIN) + len(BEGIN)
    end = source.index("\n};", begin)
    retained, seen, count = [], set(), 0
    for line in source[begin:end].splitlines(keepends=True):
        match = ROW.match(line)
        if match:
            if not re.search(r"}\s*,\s*(?:/\*.*\*/\s*)?$", line.rstrip()):
                raise ValueError("unsupported API initializer layout")
            key = (match[1], int(match[2]))
            # Developer API projection builds the ordinary broker-disabled
            # profile. Its optional W16SFX rows never enter the projected table.
            if key[0] == "X":
                if re.sub(r"\s+", "", line) not in BROKER_ROWS:
                    raise ValueError("unrecognized broker-only API initializer")
                continue
            if key not in needed:
                continue
            seen.add(key)
            count += 1  # include both aliases and conditional rows
        elif line.lstrip().startswith("{"):
            raise ValueError("unrecognized API initializer")
        retained.append(line)
    if seen != needed:
        raise ValueError("requested API absent from source table")
    return source[:begin] + "".join(retained) + source[end:], count


def copy_sources(work):
    shutil.copytree(ROOT / "src", work / "src", ignore=lambda _, names: [
        n for n in names if (n != "Makefile" and Path(n).suffix not in
            (".c", ".h", ".S")) or n == "rasterfont-data.h"])
    (work / "scripts").mkdir()
    for name in ("w16-link-layout.sh", "w16-ne-layout.py", "elf2w16ne.py", "nativeovl_profile.py",
                 "pack-rasterfont.py"):
        shutil.copy2(ROOT / "scripts" / name, work / "scripts" / name)


def host_loader(src, regions):
    # Always use the same parser, name resolution, relocation checking and
    # checked host segments as the normal loader tests.
    out = src / "w16host"
    subprocess.run([os.environ.get("HOSTCC", "cc"), "-DW16_HOST", "-DW16_SFX_BROKER=0",
                    "-DW16_RM_CLIP=" + str(int(regions)), "-O1", "-g",
                    "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                    "-o", str(out), "main.c", "ne.c", "api.c", "mem.c",
                    "dlgtmpl.c", "profile.c"], cwd=src, check=True)
    return out


def prepare(work, programs, regions):
    copy_sources(work)
    src = work / "src"
    required = collect_apis(host_loader(src, regions), programs)
    table = src / "api.c"
    projected, slots = project(table.read_text(), required)
    table.write_text(projected)
    (src / "api-slots.h").write_text(
        "/* Upper bound on selected API entries including aliases. */\n"
        f"#define W16_API_SLOTS {slots}\n")
    if collect_apis(host_loader(src, regions), programs) != required:
        raise ValueError("selected table changed import bindings")
    print(f"Selected {len(required)} API ordinals ({slots} table rows)", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--regions", action="store_true",
                        help="build with matching region-enabled Nano-X and bitmap options")
    parser.add_argument("--compact-exports", action="store_true",
                        help="retain an immutable compact exported-entry snapshot after loading")
    parser.add_argument("--output", required=True, type=Path,
                        help="new path for the standalone runtime")
    parser.add_argument("programs", nargs="+", type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error("output already exists; choose a new build path")
    for name in ("TOPDIR", "MWDIR", "NANOX_LIB"):
        if name not in os.environ or not Path(os.environ[name]).is_absolute():
            parser.error(f"set {name} to an absolute configured build path")
    flags = str(int(args.regions))
    with tempfile.TemporaryDirectory(prefix="w16-profile-") as td:
        work = Path(td)
        prepare(work, [p.resolve() for p in args.programs], args.regions)
        subprocess.run(["make", "-C", str(work / "src"), "W16_PROFILE=full", "W16_SFX_BROKER=0",
                        "W16_RM_CLIP=" + flags,
                        "W16_RM_RLE4=" + flags,
                        "W16_RM_RESOURCE_BITMAPS=" + flags,
                        "W16_COMPACT_EXPORTS=" + str(int(args.compact_exports))], check=True)
        output.parent.mkdir(parents=True, exist_ok=True)
        # Never replace an existing full/default runtime or another profile.
        dest = None
        try:
            with tempfile.NamedTemporaryFile(dir=output.parent, delete=False,
                                             prefix=".w16-profile-") as f:
                dest = Path(f.name)
                with (work / "src" / "w16").open("rb") as src:
                    shutil.copyfileobj(src, f)
                f.flush()
                os.fsync(f.fileno())
            dest.chmod(0o755)
            os.link(dest, output)  # atomic, refuses an existing destination
        finally:
            if dest is not None:
                dest.unlink()


if __name__ == "__main__":
    main()
