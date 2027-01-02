#!/usr/bin/env python3
"""Independently compare all source glyph labels and metrics with packed renderer."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = Path(sys.argv[1]) / 'src'
prop_only = sys.argv[2:] == ['--prop-only']
if sys.argv[2:] and not prop_only:
    raise SystemExit('expected --prop-only')

def glyphs(name):
    s = (src/'fonts/compiled'/name).read_text('latin1')
    d = {}
    for m in re.finditer(r'/\* Character[^\n]*?\(0x([a-fA-F0-9]+)\):.*?\*/(.*?)(?=/\* Character|^\};)', s, re.M|re.S):
        c = int(m[1], 16)
        r = [int(x,16) for x in re.findall(r'0x([a-fA-F0-9]{4})\s*,', m[2])]
        assert c not in d and len(r) == 13
        d[c] = r
    return s, d

_, fixed = glyphs('X6x13.c')
s, prop = glyphs('winFreeSansSerif11x13.c')
assert set(fixed) == set(range(128)) | set(range(160,256))
assert set(prop) == set(range(32,256))
wm = re.search(r'winFreeSansSerif11x13_width\[\]\s*=\s*\{(.*?)^\};', s, re.M|re.S)[1]
widths = [int(n) for n in re.findall(r'^\s*(\d+)\s*,', wm, re.M)]
assert len(widths) == 224
with tempfile.TemporaryDirectory() as td:
    p = Path(td)
    (p/'fonts/compiled').mkdir(parents=True)
    (p/'drivers').mkdir()
    shutil.copytree(src/'include', p/'include')
    for n in ('X6x13.c','winFreeSansSerif11x13.c'):
        shutil.copyfile(src/'fonts/compiled'/n,p/'fonts/compiled'/n)
    shutil.copyfile(src/'drivers/genfont.c',p/'drivers/genfont.c')
    subprocess.run([sys.executable,str(root/'scripts/pack-nanox-fonts.py'),str(p)] + (['--prop-only'] if prop_only else []),check=True)
    if prop_only:
        assert (p/'fonts/compiled/X6x13.c').read_bytes() == (src/'fonts/compiled/X6x13.c').read_bytes()
    def matrix(name,d,default):
        return 'static const MWIMAGEBITS '+name+'[256][13]={\n'+''.join('{'+','.join(map(str,d.get(c,d[default])))+'},\n' for c in range(256))+'};\n'
    code = '#include <assert.h>\n#include <string.h>\n#include "device.h"\n#include "genfont.h"\n'+matrix('expfix',fixed,0)+matrix('expvar',prop,32)
    code += 'static const unsigned char widths[224]={'+','.join(map(str,widths))+'};\n'
    if prop_only:
        code += '#define PROP_ONLY 1\n'
    code += r'''
void gen_drawtext(PMWFONT a,PSD b,MWCOORD c,MWCOORD d,const void*e,int f,MWTEXTFLAGS g){assert(0);}
int main(void){int f,c,y;MWCOORD w,h,b;MWFONTINFO info;const MWIMAGEBITS *rows;
 unsigned char txt[]={'M','W','@',0xa9,0xc6,0xe6,0x81,0x1f};
 for(f=0;f<4;f++){
  int fx=f==1||f==3,expectwidth=0;PMWFONT font=(PMWFONT)&gen_fonts[f];
  memset(&info,0,sizeof info);assert(gen_getfontinfo(font,&info));
  assert(info.fixed==fx && info.firstchar==(fx?0:32)&&info.lastchar==255&&info.height==13&&info.baseline==11&&info.maxwidth==(fx?6:11));
  for(c=-1;c<=256;c++){
#ifdef PROP_ONLY
   /* The raw fixed source has only 224 rows. This mode deliberately
    * leaves it alone; do not exercise missing/misindexed extended rows. */
   if(fx && (c<0||c>=128))continue;
#endif
   int n=c<(fx?0:32)||c>255?(fx?0:32):c;
   gen_gettextbits(font,c,&rows,&w,&h,&b);
   assert(w==(fx?6:widths[n-32])&&h==13&&b==11);
   for(y=0;y<13;y++)assert(rows[y]==(fx?expfix[n][y]:expvar[n][y]));
   if(c>=0&&c<=255)assert(info.widths[c]==(fx?6:(c<32?0:widths[c-32])));
  }
  for(c=0;c<(int)sizeof txt;c++)expectwidth+=fx?6:widths[txt[c]<32?0:txt[c]-32];
  gen_gettextsize(font,txt,sizeof txt,MWTF_ASCII,&w,&h,&b);assert(w==expectwidth&&h==13&&b==11);
 }
 /* Generic non-packed font format must remain unchanged. */
 {MWIMAGEBITS raw[2]={0xe000,0xa000};MWCFONT cf={"fixture",3,2,1,65,1,raw,0,0,65,2};MWCOREFONT font=gen_fonts[0];font.cfont=&cf;
  gen_gettextbits((PMWFONT)&font,65,&rows,&w,&h,&b);assert(w==3&&h==2&&b==1&&rows==raw&&rows[0]==0xe000&&rows[1]==0xa000);}
 return 0;
}'''
    (p/'t.c').write_text(code)
    subprocess.run(['cc','-fsanitize=address,undefined','-fno-pie','-no-pie','-DUNIX=1','-DMWCONFIG_FILE="mwconfig.elks"','-I'+str(p/'include'),str(p/'t.c'),str(p/'drivers/genfont.c'),str(p/'fonts/compiled/X6x13.c'),str(p/'fonts/compiled/winFreeSansSerif11x13.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
    print(('All proportional rows/metrics, safe fixed ASCII, aliases, generic unaffected' if prop_only else
           'All represented source glyph rows, absent C1/default fallback, all metrics and aliases, generic unaffected') + ': PASS')
