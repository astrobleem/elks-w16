#!/usr/bin/env python3
"""Exercise packed Win16 LOGBRUSH dispatch and pattern snapshot ownership."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
gdi = (root / 'src/gdi.c').read_text()
code = r"""
#include "w16.h"
#include <assert.h>
#include <stdio.h>
int opt_trace;
void wlog(const char *fmt,...){(void)fmt;}
""" + gdi[gdi.index('#if W16_RM_PATTERN_BRUSH'):gdi.index('static struct { u8 used, w, h, mono;')] + r"""
#define BS_PATTERN 3
#define OBJ_BRUSH 2
static struct {u8 used,w,h,mono;u16 rows[16];u32 colors[2];} bmps[MAXBMP];
static struct {u8 null;} obj;
static u16 style,width,fail;
static u32 color;
static u16 obj_new(u8 type,u32 c,u16 st,u16 wi) {
 assert(type==OBJ_BRUSH);
 obj.null=0;color=c;style=st;width=wi;
 return fail?0:5;
}
static typeof(obj) *obj_get(u16 h){assert(h==5);return &obj;}
static u8 ram[65536];
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&(u32)o+n<=65536);return ram+o;}
static int bitmap_pattern(u16 h,u8 *w,u8 *height,u16 *rows,u32 *colors) {
 if(h!=12)return 0;
 *w=*height=1;*rows=0x80;colors[0]=0;
 return 1;
}
""" + gdi[gdi.index('static u16 create_pattern_brush('):gdi.index('/* PatBlt(hDC, X, Y')] + r"""
int main(void){
 const u16 s=0x1000;int i;
 wr16(s,0,20);wr16(s,2,s);wr16(s,20,0);wr32(s,22,0x654321);
 assert(g_CreateBrushIndirect(s,0)==5&&style==0&&color==0x654321&&!obj.null);
 wr16(s,20,1);assert(g_CreateBrushIndirect(s,0)==5&&obj.null);
 wr16(s,20,2);assert(!g_CreateBrushIndirect(s,0));
 wr16(s,20,3);wr16(s,26,11);assert(!g_CreateBrushIndirect(s,0)&&!bmps[0].used);
 wr16(s,26,12);fail=1;assert(!g_CreateBrushIndirect(s,0)&&!bmps[0].used);
 fail=0;assert(g_CreateBrushIndirect(s,0)==5&&style==3&&width==0);
 assert(bmps[0].used&&bmps[0].mono&&bmps[0].rows[0]==0x80);
 assert(MAXBMP==(W16_RM_PATTERN_BRUSH?8:4));
 for(i=1;i<MAXBMP;i++)assert(g_CreateBrushIndirect(s,0)==5&&width==i&&bmps[i].used);
 assert(!g_CreateBrushIndirect(s,0));
 bmps[2].used=0;
 assert(g_CreateBrushIndirect(s,0)==5&&width==2&&bmps[2].used);
 wr16(s,0,65530);assert(!g_CreateBrushIndirect(s,0));
 wr16(s,0,12);wr16(s,2,0xffff);assert(!g_CreateBrushIndirect(s,0));
 assert(!g_CreateBrushIndirect(s,0xfffd));
 puts("Win16 LOGBRUSH: exact RGB, null brush, pattern snapshot, bad pointer and failure passed");
}
"""
with tempfile.TemporaryDirectory() as td:
    p = Path(td)
    (p / 'test.c').write_text(code)
    for enabled in (0,1):
        subprocess.run(['cc', '-DW16_HOST', f'-DW16_RM_PATTERN_BRUSH={enabled}',
                        '-fsanitize=address,undefined', '-no-pie',
                        '-I' + str(root / 'src'), str(p / 'test.c'),
                        '-o', str(p / 'test')], check=True)
        subprocess.run([str(p / 'test')], check=True,
                       env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
