#!/usr/bin/env python3
"""Ordinary memory metafile bits aliases and fixed-device UpdateColors."""
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
def fn(path,name):
    s=(root/path).read_text()
    m=re.search(r'(?m)^(?:static )?(?:u16|u32|int) '+name+r'\s*\([^;{}]*\)\s*\{',s)
    assert m,name
    start=s.index('{',m.start());end=start+1;depth=1
    while depth:
        depth+=(s[end]=='{')-(s[end]=='}');end+=1
    return s[m.start():end]+'\n'
h=(root/'src/metafile-int.h').read_text()
code='#include "w16.h"\n#include <assert.h>\n#include <stdio.h>\n'
code+=h[h.index('#define NM '):h.index('int mf_open(')]
code+=''.join(fn('src/metacore.c',n) for n in ('first_free','stock_type','validate','mf_open'))
code+=''.join(fn('src/metaenum.c',n) for n in ('meta_bits','g_GetMetaFileBits','g_SetMetaFileBits'))
code+=r'''
extern int host_live;
struct ne_module *w16_mod;
u32 g_UpdateColors(u16,u16);
int main(void) {
 static const u16 raw[]={1,9,0x300,32,0,0,5,0,0,
  5,0,MOVETO,5,3,5,0,LINETO,5,17,
  5,0,MOVETO,10,5,5,0,LINETO,17,5,3,0,EOFREC};
 u16 h,copy,stack,bad,s,i;u32 ptr,p2;int live;
 assert(sizeof(raw)==64);
 assert(!seg_alloc(1,&stack));
 h=global_alloc(128,0x42);copy=global_alloc(sizeof(raw),0x42);assert(h&&copy&&h!=copy);
 assert(global_pointer(h,&ptr)&&ptr&&global_pointer(copy,&p2)&&p2&&ptr!=p2);
 s=ptr>>16;for(i=0;i<sizeof(raw)/2;i++){wr16(s,i*2,raw[i]);wr16(p2>>16,i*2,raw[i]);}
 live=host_live;
 wr16(stack,0,h);assert(g_GetMetaFileBits(stack,0)==h&&g_SetMetaFileBits(stack,0)==h);
 wr16(stack,0,copy);assert(g_SetMetaFileBits(stack,0)==copy&&g_GetMetaFileBits(stack,0)==copy);
 assert(!global_unlock(h)&&!global_unlock(copy)); /* no lock-depth leak */
 assert(host_live==live&&global_size(h)==128&&global_size(copy)==64);
 assert(global_pointer(h,&ptr)&&global_pointer(copy,&p2));
 for(i=0;i<sizeof(raw)/2;i++)assert(rd16(ptr>>16,2*i)==raw[i]&&rd16(p2>>16,2*i)==raw[i]);
 assert(!global_unlock(h)&&!global_unlock(copy));
 wr16(stack,0,0);assert(!g_GetMetaFileBits(stack,0)&&!g_SetMetaFileBits(stack,0));
 bad=global_alloc(64,0x42);assert(bad);wr16(stack,0,bad);
 assert(!g_GetMetaFileBits(stack,0)&&!g_SetMetaFileBits(stack,0));
 assert(global_pointer(bad,&ptr));assert(!global_unlock(bad)&&!global_free(bad));
 /* Fixed logical palette may not report a screen recolor or allocate a copy. */
 wr16(stack,0,0x200);assert(!g_UpdateColors(stack,0));
 wr16(stack,0,0xffff);assert(!g_UpdateColors(stack,0)&&host_live==live);
 assert(!global_free(h)&&!global_free(copy));seg_free(stack);assert(!host_live);
 puts("Memory metafile bits: exact same handle, validated standard bytes, independent copy, lock balance, invalid refusal, cleanup and fixed-palette failure passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'t.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(root/'src'),
                    str(p/'t.c'),str(root/'src/global.c'),str(root/'src/palette.c'),str(root/'src/mem.c'),
                    '-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
