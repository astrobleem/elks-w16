#!/usr/bin/env python3
"""Losslessly pack the pinned stock Tandy Nano-X core glyph rows."""
import re
import sys
from pathlib import Path

p = Path(sys.argv[1])
prop_only = sys.argv[2:] == ['--prop-only']
if sys.argv[2:] and not prop_only:
    raise SystemExit('expected --prop-only')
fonts = p / 'fonts/compiled'

def need(ok, msg):
    if not ok:
        raise SystemExit(msg)

def one(s, old, new):
    need(s.count(old) == 1, 'unexpected font source: ' + old)
    return s.replace(old, new, 1)

def parsed(file, sym, ids):
    f = fonts / file
    s = f.read_text(encoding='latin1')
    m = re.search(r'(?ms)^static MWIMAGEBITS\s+' + sym + r'\[\]\s*=\s*\{(.*?)^\};', s)
    need(m is not None, 'missing font ' + sym)
    body = m[1]
    seq = [int(x, 16) for x in re.findall(r'/\* Character.*?\(0x([0-9a-fA-F]+)\):', body)]
    need(seq == ids, 'unexpected glyph sequence ' + sym)
    rows = [int(x.strip(), 0) for x in re.sub(r'/\*.*?\*/', '', body, flags=re.S).split(',') if x.strip()]
    need(len(rows) == 13 * len(ids) and all(0 <= r <= 65535 for r in rows), 'unexpected font dimensions')
    s = s[:m.start()] + '/* Packed core glyphs are generated for genfont.c. */' + s[m.end():]
    s = one(s, sym + ',', '0, /* packed core glyphs */')
    return f, s, rows

fixed = []
if not prop_only:
    ff, fs, fixed = parsed('X6x13.c', '_X6x13_bits', list(range(128)) + list(range(160, 256)))
pf, ps, prop = parsed('winFreeSansSerif11x13.c', 'winFreeSansSerif11x13_bits', list(range(32, 256)))
if not prop_only:
    fs = one(fs, 'sizeof(_X6x13_bits)/sizeof(MWIMAGEBITS)', str(len(fixed)))
widths = [int(x.strip(), 0) for x in re.search(r'winFreeSansSerif11x13_width\[\]\s*=\s*\{([^}]+)\}', re.sub(r'/\*.*?\*/', '', ps, flags=re.S))[1].split(',') if x.strip()]
need(len(widths) == 224 and all(0 < w <= 11 for w in widths), 'unexpected width table')
need(not any(v & 255 for v in fixed), 'fixed font low bytes not zero')
need(all(not (v & ((1 << (16 - widths[i // 13])) - 1)) for i, v in enumerate(prop)), 'ink beyond glyph width')
low = []
for i, w in enumerate(widths):
    b = [v & 255 for v in prop[13*i:13*i+13]]
    if any(b):
        need(w > 8, 'unexpected low byte in narrow glyph')
        low.append((i, b))
need(len(low) == 5, 'unexpected sparse lower-row count')
for i, v in enumerate(prop):
    b = next((r[i % 13] for j, r in low if j == i // 13), 0)
    need(((v >> 8) << 8) | b == v, 'lossy row')

# All 13 high-byte rows are still reconstructed exactly. Blank top and
# bottom rows do not need storage; identical and contained glyph spans can
# share a stream, as can their equal suffix/prefix bytes.
glyphs = [bytes(v >> 8 for v in rows[i:i+13])
          for rows in (fixed, prop) for i in range(0, len(rows), 13)]
spans = [g.strip(b'\0') for g in glyphs]
unique = list(dict.fromkeys(spans))
strings = [g for g in unique if g and not any(g != h and g in h for h in unique)]

def overlap(a, b):
    return next((n for n in range(min(len(a), len(b)), 0, -1)
                 if a.endswith(b[:n])), 0)

edges = sorted((-overlap(a, b), i, j)
               for i, a in enumerate(strings)
               for j, b in enumerate(strings) if i != j)
paths = {i: [i] for i in range(len(strings))}
owner = list(range(len(strings)))
starts = set(paths)
ends = set(paths)
for negative, i, j in edges:
    if not negative:
        break
    if i not in ends or j not in starts or owner[i] == owner[j]:
        continue
    x, y = owner[i], owner[j]
    replaced = paths.pop(y)
    paths[x].extend(replaced)
    ends.remove(i)
    starts.remove(j)
    for h in replaced:
        owner[h] = x
stream = b''.join(strings[path[0]] + b''.join(strings[j][overlap(strings[i], strings[j]):]
                  for i, j in zip(path, path[1:])) for path in paths.values())
need(len(stream) <= 65535, 'packed glyph offset overflow')
offsets = [stream.index(span) for span in spans]
meta = []
for g, part, off in zip(glyphs, spans, offsets):
    top = len(g) - len(g.lstrip(b'\0')) if part else 0
    count = len(part)
    need(top + count <= 13, 'unexpected glyph trim')
    need(b'\0' * top + stream[off:off+count] + b'\0' * (13-top-count) == g,
         'lossy high row')
    meta.append((top << 4) | count)

def emit(typ, name, vals):
    return 'static const ' + typ + ' ' + name + '[] = {\n' + ''.join(' ' + ','.join(map(str, vals[i:i+20])) + ',\n' for i in range(0, len(vals), 20)) + '};\n'

head = '/* Exact pinned builtin glyph rows, packed losslessly for stock Tandy. */\n'
head += emit('unsigned char', 'nx_core_hi', stream)
head += emit('unsigned short', 'nx_core_off', offsets)
head += emit('unsigned char', 'nx_core_meta', meta)
head += 'static const struct { unsigned char ch,lo[13]; } nx_prop_low[] = {\n' + ''.join(' {%d,{%s}},\n' % (i, ','.join(map(str, b))) for i, b in low) + '};\n'
head += '/* Nano-X server renders each returned glyph before requesting the next. */\n'
head += ('static const MWIMAGEBITS *nx_corebits(unsigned ch,int width)\n' if prop_only else
         'static const MWIMAGEBITS *nx_corebits(int fixed,unsigned ch,int width)\n')
head += '''{
 static MWIMAGEBITS map[13];
 const unsigned char *hi,*lo=0;
 unsigned i,idx,top,end,meta;
'''
if prop_only:
    head += ''' if(ch>=224)ch=0;
 idx=ch;
 if(width>8)for(i=0;i<sizeof(nx_prop_low)/sizeof(nx_prop_low[0]);i++)
  if(nx_prop_low[i].ch==ch){lo=nx_prop_low[i].lo;break;}
'''
else:
    head += ''' if(fixed){
  if(ch>=256||(ch>=128&&ch<160))ch=0; /* missing C1: actual default glyph */
  else if(ch>=160)ch-=32;             /* source omits C1 rows */
  idx=ch;
 }else{
  if(ch>=224)ch=0;
  idx=224+ch;
  if(width>8)for(i=0;i<sizeof(nx_prop_low)/sizeof(nx_prop_low[0]);i++)
   if(nx_prop_low[i].ch==ch){lo=nx_prop_low[i].lo;break;}
 }
'''
head += ''' hi=nx_core_hi+nx_core_off[idx];
 meta=nx_core_meta[idx];top=meta>>4;end=top+(meta&15);
 for(i=0;i<top;i++)map[i]=0;
 for(;i<end;i++)map[i]=(MWIMAGEBITS)*hi++<<8;
 for(;i<13;i++)map[i]=0;
 if(lo)for(i=0;i<13;i++)map[i]|=lo[i];
 return map;
}
'''

g = p / 'drivers/genfont.c'
gs = g.read_text(encoding='latin1')
gs = one(gs, '#include "genfont.h"', '#include "genfont.h"\n#include "w16-packed-fonts.h"')
if prop_only:
    gs = one(gs, '\tif( pf->offset ) {', '\tif(pf == &font_winFreeSansSerif11x13)\n\t\tbits = nx_corebits(ch, pf->width[ch]);\n\telse if( pf->offset ) {')
else:
    gs = one(gs, '\tif( pf->offset ) {', '\tif(pf == &font_X6x13 || pf == &font_winFreeSansSerif11x13)\n\t\tbits = nx_corebits(pf == &font_X6x13, ch, pf->width ? pf->width[ch] : pf->maxwidth);\n\telse if( pf->offset ) {')
if not prop_only:
    ff.write_text(fs, encoding='latin1')
pf.write_text(ps, encoding='latin1')
g.write_text(gs, encoding='latin1')
(p / 'drivers/w16-packed-fonts.h').write_text(head)
