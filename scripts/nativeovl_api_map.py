#!/usr/bin/env python3
"""Build Lean's fixed native API routes from the canonical API and bank tables."""
from pathlib import Path
import re
import sys
from nativeovl_profile import read_entries

src = Path(__file__).resolve().parents[1] / "src"
groups = (
    "nativeovl-entries.h", "nativeovl-asset-entries.h",
    "nativeovl-doc-entries.h", "nativeovl-edit-entries.h",
    "nativeovl-dialog-entries.h"
)
entry = re.compile(r"^OVL_(ENTRY|TYPED)\((\w+),\s*(\w+)(?:,\s*(\d+))?\)$")
row = re.compile(r'^\s*\{\s*([KUGPSLBX]),\s*(\d+),\s*W16_RO_STRING\("[^"]+"\)')
handler = re.compile(r"\bH\((\w+)\)")

def banks():
    out = {}
    all_names = set()
    for bank, filename in enumerate(groups, 1):
        ident = 0
        for line in read_entries(src / filename, "lean").splitlines():
            line = line.strip()
            if not line.startswith("OVL_"):
                continue
            m = entry.fullmatch(line)
            if not m:
                raise ValueError("unhandled native entry: " + line)
            kind, name, symbol, fail = m.groups()
            if name in all_names or ident >= 128:
                raise ValueError("duplicate or out-of-range native entry: " + name)
            all_names.add(name)
            if kind == "ENTRY":
                if fail not in ("0", "65535"):
                    raise ValueError("unknown native entry failure: " + name)
                # Bank+1 (bits 0..2), exact enum ID (3..9), failure (10).
                out[name] = bank | (ident << 3) | ((fail == "65535") << 10)
            elif fail is not None:
                raise ValueError("typed native entry cannot be a guest API: " + name)
            # Typed entry IDs also occupy their canonical native bank enum.
            ident += 1
    return out

def api_rows(clip, sfx=False):
    source = (src / "api.c").read_text()
    text = source.split("const struct api W16_RO_FAR api_table[] = {\n", 1)[1]
    text = text.split("\n};", 1)[0]
    active = True
    stack = []
    conds = {"#if !W16_SMALL": True,
             "#if W16_RM_CLIP": clip,
             "#if !W16_RM_CLIP": not clip, "#if W16_SFX_BROKER": sfx}
    for line in text.splitlines():
        directive = line.strip()
        if directive in conds:
            stack.append((active, conds[directive], False))
            active = active and conds[directive]
        elif directive == "#else" and stack and not stack[-1][2]:
            outer, val, _ = stack[-1]
            stack[-1] = (outer, val, True)
            active = outer and not val
        elif directive == "#endif" and stack:
            active = stack.pop()[0]
        elif directive.startswith("#"):
            raise ValueError("unhandled API conditional: " + directive)
        elif directive.startswith("{"):
            matched = row.match(line)
            if not matched:
                raise ValueError("unhandled API row: " + directive)
            if active:
                mod, ordstr = matched.groups()
                key = ("KUGPSLBX".index(mod), int(ordstr))
                matches = handler.findall(line)
                if len(matches) == 1:
                    yield (*key, matches[0])
                elif not matches and any(x in line for x in
                     ("API_CONST", "API_RAW", "API_MISSING")):
                    yield (*key, None)
                else:
                    raise ValueError("unhandled API handler: " + directive)
    if stack:
        raise ValueError("unterminated API conditional")

def render(clip, sfx=False):
    group = banks()
    rows = [name for _, _, name in api_rows(clip, sfx)]
    nums = [group.get(name, 0) for name in rows]
    if not nums or not set(group).issubset(rows):
        raise ValueError("orphan/missing native API wrapper")
    print("/* Generated compiler input; never installed or guest-supplied. */")
    print("#define NATIVEOVL_API_MAP_SLOTS", len(rows))
    print("#ifdef W16_MAP_ROUTE_DATA")
    print("static const u16 W16_RO_FAR map_api_route[] = {")
    for i in range(0, len(nums), 12):
        print("    " + ",".join("0x%04x" % n for n in nums[i:i+12]) + ",")
    print("};")
    print("#else")
    for name in sorted(set(n for n in rows if n is not None)):
        print("#define W16_ROUTE_" + name, "0" if name in group else name)
    print("#endif")

if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or any(s not in ("0", "1") for s in sys.argv[1:]):
        raise SystemExit("usage: nativeovl_api_map.py 0|1")
    render(sys.argv[1] == "1", len(sys.argv) == 3 and sys.argv[2] == "1")
