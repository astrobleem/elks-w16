#!/usr/bin/env python3
"""Ordinary Win16 AdjustWindowRect uses actual W16 frame layout and WORD arithmetic."""
from pathlib import Path
import subprocess
import tempfile
import os
s=(Path(__file__).resolve().parents[1]/'src/user.c').read_text()
def fn(sig):
    start=s.index(sig)
    start=s.index('{',start)
    depth=1;i=start+1
    while depth:
        if s[i]=='{':depth+=1
        if s[i]=='}':depth-=1
        i+=1
    return sig+'\n'+s[start:i]+'\n'
code=r'''
#include <assert.h>
#include <stdint.h>
typedef uint16_t u16; typedef uint32_t u32;
static int font_h=13;
#define CAPH (font_h+1)
#define MENUH (font_h+3)
#define WS_BORDER 0x00800000ul
#define WS_CAPTION 0x00c00000ul
#define WS_THICKFRAME 0x00040000ul
static u16 arg[5],box[4];static unsigned accesses;
#define AW(n) (arg[(n)/2])
#define AL(n) ((u32)AW(n)|((u32)AW((n)+2)<<16))
static u16 rd16(u16 s,u16 o){assert(s==0x2000&&o>=8&&o<=14);++accesses;return box[(o-8)/2];}
static void wr16(u16 s,u16 o,u16 v){assert(s==0x2000&&o>=8&&o<=14);++accesses;box[(o-8)/2]=v;}
'''+fn('static int border_of(u32 style)')+fn('static int valid_coords(u16 seg, u16 off, u16 bytes)')+fn('u32 u_AdjustWindowRect(u16 ss,u16 ap)')+r'''
static void reset(u32 style,u16 menu)
{
 arg[0]=menu;arg[1]=(u16)style;arg[2]=(u16)(style>>16);arg[3]=8;arg[4]=0x2000;
 box[0]=(u16)-19;box[1]=11;box[2]=127;box[3]=88;accesses=0;
}
static void check(u32 style,u16 menu,int b,int t)
{
 reset(style,menu);assert(u_AdjustWindowRect(0,0)==0&&accesses==8);
 assert(box[0]==(u16)(-19-b)&&box[1]==(u16)(11-t)&&box[2]==127+b&&box[3]==88+b);
}
int main(void)
{
 check(0x80000000ul,0,0,0);check(0,0,0,0);
 check(0x80800000ul,0,1,1);check(0x80400000ul,0,1,1);
 check(0x80c00000ul,0,1,16);check(0x80040000ul,0,3,3);
 check(0x00cf0000ul,0,3,18);check(0x00cf0000ul,1,3,34);
 check(0x00ff0000ul,1,3,34); /* scrollbars ignored */
 check(0x40800000ul,0,1,1);check(0x40800000ul,2,1,17);
 font_h=8;check(0x00cf0000ul,1,3,24);
 reset(WS_BORDER,0);box[0]=box[1]=0x8000;box[2]=box[3]=0x7fff;
 u_AdjustWindowRect(0,0);assert(box[0]==0x7fff&&box[1]==0x7fff&&box[2]==0x8000&&box[3]==0x8000);
 reset(WS_BORDER,0);box[0]=10;box[1]=20;box[2]=4;box[3]=2;
 u_AdjustWindowRect(0,0);assert(box[0]==9&&box[1]==19&&box[2]==5&&box[3]==3);
 reset(WS_BORDER,0);u_AdjustWindowRect(0,0xfff7u);assert(!accesses);
 arg[3]=arg[4]=0;u_AdjustWindowRect(0,0);assert(!accesses);
 arg[3]=0xfffbu;arg[4]=0x2000;u_AdjustWindowRect(0,0);assert(!accesses);
 arg[3]=0x10;arg[4]=0xffff;u_AdjustWindowRect(0,0);assert(!accesses);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as t:
    p=Path(t);(p/'rect.c').write_text(code)
    subprocess.run(['cc','-std=c99','-fsanitize=address,undefined','-fno-pie','-no-pie',str(p/'rect.c'),'-o',str(p/'rect')],check=True)
    subprocess.run([str(p/'rect')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
print('AdjustWindowRect: actual frame/menu sizes, two font heights, scroll omission, child, WORD wrap and invalid spans passed')
