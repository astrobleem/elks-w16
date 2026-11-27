#!/usr/bin/env python3
"""w16census.py - what would it take for w16 to run this Win16 program? (host-only analysis)

For each NE file: header flags, segments and the automatic data segment size, resources by type,
every imported entry point with its Windows 3.0 name and whether w16 binds it internally, and (optionally)
the number of 80186+ instruction sites in reached code from 86TO88's tools/wep/analyze_ne.py.
Usage: w16census.py --api src/api.c --exports DIR [--rm-clip] [--analyzer analyze_ne.py] FILE.EXE...
Prints a summary table and, per file, imports that do not bind internally.
Companion DLL exports and application behavior are not checked."""
import argparse, json, re, struct, subprocess, sys, tempfile
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument('--api', required=True); p.add_argument('--exports', required=True); p.add_argument('--analyzer')
p.add_argument('--rm-clip', action='store_true', help='match a W16_RM_CLIP=1 build')
p.add_argument('--detail', action='store_true'); p.add_argument('files', nargs='+')
a = p.parse_args()
src = Path(a.api).read_text()
table = src[src.index('api_table[]'):src.index('api_count')]
table = re.sub(r'^#if\s+(!?)W16_RM_CLIP\s*\n(.*?)^#endif\b[^\n]*',
               lambda m: m[2] if a.rm_clip != bool(m[1]) else '',
               table, flags=re.M | re.S)
modules = dict(re.findall(r'^#define\s+(\w+)\s+MOD_(\w+)\b', src, re.M))
provided = set()
for mod, ordinal, name, flags in re.findall(
        r'\{\s*(\w+)\s*,\s*(\d+)\s*,\s*(?:W16_RO_STRING\()?"([^"]+)"\)?\s*,\s*[^,]+,(.*?),',
        table):
    if mod not in modules or 'API_MISSING' in flags:
        continue
    provided.add((modules[mod], int(ordinal)))
    provided.add((modules[mod], name.upper()))
names = {}
for f in Path(a.exports).glob('exports-WINDOWS-*.json'):
    mod = f.stem.split('-')[-1]
    for n, o in json.loads(f.read_text())['byname'].items():
        names[(mod, o)] = n
u16 = lambda b, o: struct.unpack_from('<H', b, o)[0]
RT = {1: 'CURSOR', 2: 'BITMAP', 3: 'ICON', 4: 'MENU', 5: 'DIALOG', 6: 'STRING', 7: 'FONTDIR', 8: 'FONT',
      9: 'ACCEL', 10: 'RCDATA', 12: 'GROUP_CURSOR', 14: 'GROUP_ICON', 16: 'VERSION'}


def census(path):
    b = Path(path).read_bytes()
    ne = struct.unpack_from('<I', b, 0x3C)[0]
    flags, autod, heap, stack = u16(b, ne + 0xC), u16(b, ne + 0xE), u16(b, ne + 0x10), u16(b, ne + 0x12)
    nseg, nmod, segtab, rsrc, resn, modref, impn = (u16(b, ne + x) for x in (0x1C, 0x1E, 0x22, 0x24, 0x26, 0x28, 0x2A))
    align = u16(b, ne + 0x32) or 9
    segs = [struct.unpack_from('<HHHH', b, ne + segtab + 8 * i) for i in range(nseg)]
    mods = []
    for i in range(nmod):
        o = u16(b, ne + modref + 2 * i); n = b[ne + impn + o]
        mods.append(b[ne + impn + o + 1:ne + impn + o + 1 + n].decode().upper())
    imports = {}
    other = set()
    for i, (fo, sz, fl, mn) in enumerate(segs):
        if not fl & 0x100 or not fo:
            continue
        pp = (fo << align) + (sz or 0x10000)
        for r in range(u16(b, pp)):
            st, rf, srcoff, t1, t2 = struct.unpack_from('<BBHHH', b, pp + 2 + 8 * r)
            if rf & 3 == 1:
                imports[(mods[t1 - 1], t2)] = imports.get((mods[t1 - 1], t2), 0) + 1
            elif rf & 3 == 2:
                n = b[ne + impn + t2]
                imports[(mods[t1 - 1], b[ne + impn + t2 + 1:ne + impn + t2 + 1 + n].decode())] = 1
            elif rf & 3 == 3:
                other.add('OSFIXUP')
    res = {}
    if rsrc != resn:
        q = ne + rsrc + 2
        while u16(b, q):
            t, cnt = u16(b, q), u16(b, q + 2)
            res[RT.get(t & 0x7FFF, 'named' if not t & 0x8000 else str(t & 0x7FFF))] = cnt
            q += 8 + 12 * cnt
    data = segs[autod - 1][3] or 0x10000 if autod else 0
    dgroup = (data + heap + stack) if autod else 0
    sites = None
    if a.analyzer:
        with tempfile.TemporaryDirectory() as t:
            output = Path(t) / 'analysis.json'
            subprocess.run([sys.executable, a.analyzer, path, '--json', str(output)],
                           capture_output=True, text=True)
            try:
                j = json.loads(output.read_text())
                sites = sum(len(s.get('sites', [])) + len(s.get('unsup', [])) for s in j['segments'])
            except (OSError, ValueError, KeyError, TypeError):
                sites = 'n/a'
    missing = sorted(((m, o) for m, o in imports
                      if (m, o.upper() if isinstance(o, str) else o) not in provided),
                     key=lambda k: (k[0], isinstance(k[1], str), k[1]))
    return dict(name=Path(path).name, flags=flags, nseg=nseg,
                code=sum(s[1] for s in segs if not s[2] & 1), data=sum(s[1] for s in segs if s[2] & 1),
                dgroup=dgroup, mods=mods, nimp=len(imports), nmissing=len(missing), missing=missing,
                res=res, other=sorted(other), sites=sites,
                notes=[x for x, bit in (('PROTMODE-only', 8), ('286', 0x20), ('386', 0x40), ('8087', 0x80), ('selfload', 0x800), ('DLL', 0x8000)) if flags & bit])


rows = [census(f) for f in a.files]
print('%-13s %4s %6s %6s %6s %-28s %5s %7s %6s %s' % ('program', 'segs', 'code', 'data', 'dgroup', 'modules', 'imps', 'extern', '186+', 'resources / notes'))
for r in rows:
    print('%-13s %4d %6d %6d %6d %-28s %5d %7d %6s %s %s' % (r['name'], r['nseg'], r['code'], r['data'], r['dgroup'],
          ','.join(r['mods'])[:28], r['nimp'], r['nmissing'], r['sites'] if r['sites'] is not None else '-',
          ' '.join('%s:%d' % kv for kv in r['res'].items()), ' '.join(r['notes'] + r['other'])))
if a.detail:
    for r in rows:
        print('\n%s not built in (%d of %d):' % (r['name'], r['nmissing'], r['nimp']))
        print('  ' + ', '.join('%s.%s' % (m, names.get((m, o), o) if isinstance(o, int) else o) for m, o in r['missing']))
