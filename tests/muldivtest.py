#!/usr/bin/env python3
"""Actual signed Win16 MulDiv ABI and independent wide remainder/rounding reference."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
src=(root/'src/gdi.c').read_text()
code=r"""
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef uint16_t u16;typedef int16_t i16;typedef uint32_t u32;typedef int32_t i32;
static u16 args[3];
#define AW(n) args[(n)/2]
""" + src[src.index('u32 g_MulDiv('):src.index('/* SetTextAlign(hdc, wFlags) */')] + r"""
/* Independent signed 64-bit quotient/remainder formulation. In addition
 * to the period contract, the three exceptional results were checked
 * against an authorized stock Windows 3.0 GDI ordinal. */
static u32 reference(i16 a,i16 b,i16 c){
 int negative=(a<0)^(b<0)^(c<0);
 int64_t product=(int64_t)a*b;
 int64_t den=c,q,error;
 if(!den)return negative?0x8000U:0x7fffU;
 if(den<0){den=-den;product=-product;}
 if(product<0)product=-product;
 q=product/den;error=product%den;
 if(error*2>=den)q++;
 if(c==INT16_MIN)q++;
 if(q>INT16_MAX)return negative?0x8000U:0x7fffU;
 return 0x10000UL|(u16)(negative?-q:q);
}
static unsigned long trials;
static void check(i16 a,i16 b,i16 c){
 args[2]=(u16)a;args[1]=(u16)b;args[0]=(u16)c;
 assert(g_MulDiv(0,0)==reference(a,b,c));trials++;
}
static uint32_t rnd=4108;
static i16 random16(void){rnd=rnd*1664525u+1013904223u;return (i16)(rnd>>16);}
int main(void){
 static const i16 edges[]={INT16_MIN,-32767,-30000,-16385,-16384,-257,-128,-3,-2,-1,0,1,2,3,127,128,257,16383,16384,32766,INT16_MAX};
 unsigned i,j,k;int value;
 /* Direct asymmetric hand-observed Win3.0 cases, including AX and DX. */
 args[2]=1;args[1]=1;args[0]=0;assert(g_MulDiv(0,0)==0x7fffu);
 args[2]=0xffff;assert(g_MulDiv(0,0)==0x8000u);
 args[2]=0x8000;args[1]=1;args[0]=0x8000;assert(g_MulDiv(0,0)==0x10002UL);
 args[2]=1;assert(g_MulDiv(0,0)==0x1ffffUL);
 args[2]=0;assert(g_MulDiv(0,0)==0x1ffffUL);
 args[2]=0;args[1]=0xffff;assert(g_MulDiv(0,0)==0x10001UL);
 args[2]=0x8000;args[1]=1;args[0]=1;assert(g_MulDiv(0,0)==0x8000u);
 args[2]=0x7fff;args[1]=2;args[0]=2;assert(g_MulDiv(0,0)==0x17fffUL);
 assert(g_MulDiv(0,0xfffb)==0x7fffu);
 for(i=0;i<sizeof edges/sizeof edges[0];i++)
  for(j=0;j<sizeof edges/sizeof edges[0];j++)
   for(k=0;k<sizeof edges/sizeof edges[0];k++)check(edges[i],edges[j],edges[k]);
 for(i=0;i<20000;i++){i16 a=random16(),b=random16(),c=random16();check(a,b,c);}
 for(value=-32768;value<=32767;value++){
  check(30000,-12345,(i16)value);check((i16)value,3,-32768);
 }
 printf("Win16 GDI MulDiv: %lu exact signed input triples, widened products, ties, saturation and legacy minimum-divisor behavior passed\n",trials);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'t.c').write_text(code)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Wno-unused-parameter','-Werror',
                    '-fsanitize=address,undefined','-fno-pie','-no-pie',
                    str(p/'t.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
