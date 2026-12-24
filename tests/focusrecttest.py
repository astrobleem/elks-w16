#!/usr/bin/env python3
"""Exercise the actual USER.466 display and selected-memory raster handlers."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
gdi = (root / "src/gdi.c").read_text()
bitmap = (root / "src/bitmap.c").read_text()
display = gdi[gdi.index("static void focus_edge("):gdi.index("/* FillRect(hdc,")]
memory = bitmap[bitmap.index("static void bitmap_focus_edge("):bitmap.index("static void memory_rop_pixel(")]
pre = r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define W 251
#define H 253
typedef int GR_GC_ID;
typedef unsigned short GR_BITMAP;
typedef struct {int cols,rows;} GR_SCREEN_INFO;
static struct wnd {int cw,ch;} win={W,H};
static struct dc {struct wnd *w;int wid,gc,mapmode,brushx,brushy;} dc={&win,1,2,1,0,0};
static struct bitmap {int w,h,bpp;} witness_bitmap={W,H,4};
static struct memory_dc {int bitmap;} memory[]={{17}};
#define BITMAP(i) witness_bitmap
#define GS(d) (d)
static u8 pix[H][W], initial[H][W],writes[H][W],ram[64];
static int invert, bg, packets, dx, dy, clip, writable=1;
static union {GR_BITMAP pad;u8 bytes[1280];} scratch;
#define w16_scratch scratch.bytes
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1050&&o+n<=sizeof ram);return ram+o;}
static struct dc*dc_get(u16 h){return h==7?&dc:0;}
static int di(u16 h){return h==8?0:-1;}
static int bi(u16 h){return h==17?0:-1;}
static int bitmap_writable(struct bitmap *b){assert(b==&witness_bitmap);return writable;}
static unsigned bitmap_index(struct bitmap *b,int x,int y){
 assert(b==&witness_bitmap&&x>=0&&x<W&&y>=0&&y<H);return pix[y][x];
}
static void bitmap_put(struct bitmap *b,int x,int y,unsigned out){
 assert(b==&witness_bitmap&&x>=0&&x<W&&y>=0&&y<H);pix[y][x]=out;writes[y][x]++;
}
static void GrGetScreenInfo(GR_SCREEN_INFO *s){s->cols=W;s->rows=H;}
static int gdi_map_point(struct dc *d,int *x,int *y){
 assert(d==&dc);*x+=dx;*y+=dy;return *x>=-32768&&*x<=32767&&*y>=-32768&&*y<=32767;
}
static int memory_point(int m,int*x,int*y){assert(m==0);return gdi_map_point(&dc,x,y);}
static void gs_invert(struct dc *d){assert(d==&dc);invert=1;}
static void gs_usebg(struct dc *d,int on){assert(d==&dc);bg=on;}
static void GrBitmap(int w,int gc,int x,int y,int width,int height,GR_BITMAP*bits){
 int j,k,n=(width+15)/16;assert(w==1&&gc==2&&invert&&!bg);
 assert(x>=0&&y>=0&&x+width<=W&&y+height<=H);
 assert(width>0&&height>0&&2*n*height<=448&&(width==1||height==1));
 packets++;
 for(j=0;j<height;j++)for(k=0;k<width;k++){
  if(clip&&(x+k<11||x+k>=245||y+j<9||y+j>=247))continue;
  if(bits[j*n+k/16]&(0x8000u>>(k&15))){
   pix[y+j][x+k]^=15;writes[y+j][x+k]++;
  }
 }
}
'''
post = r'''
static const u16 seg=0x1050;
static void setup(int h,int l,int t,int r,int b,int mask){
 int x,y;packets=0;bg=1;invert=0;
 memset(writes,0,sizeof writes);
 for(y=0;y<H;y++)for(x=0;x<W;x++)pix[y][x]=initial[y][x]=(x+3*y)&mask;
 wr16(seg,0,24);wr16(seg,2,seg);wr16(seg,4,h);
 wr16(seg,24,l);wr16(seg,26,t);wr16(seg,28,r);wr16(seg,30,b);
}
static void expect(int l,int t,int r,int b,int mask,int doubled){
 int x,y;
 for(y=0;y<H;y++)for(x=0;x<W;x++){
  int drawn=x>=l&&x<r&&y>=t&&y<b&&((x^y^dc.brushx^dc.brushy)&1)&&
   (x==l||x==r-1||y==t||y==b-1);
  if(clip&&(x<11||x>=245||y<9||y>=247))drawn=0;
  assert(pix[y][x]==(initial[y][x]^(drawn&&!doubled?mask:0)));
  assert(writes[y][x]==drawn*(doubled?2:1));
 }
}
static void twice(int h,int l,int t,int r,int b,int mask){
 setup(h,l,t,r,b,mask);
 u_DrawFocusRect(seg,0);expect(l+dx,t+dy,r+dx,b+dy,mask,0);
 u_DrawFocusRect(seg,0);expect(l+dx,t+dy,r+dx,b+dy,mask,1);
}
int main(void){
 int w,h;
 for(w=1;w<=7;w++)for(h=1;h<=7;h++)twice(7,3,5,3+w,5+h,15);
 twice(7,0,0,W,H,15);assert(packets==16);
 /* Original Win3.0 VGA root DC: shift of rectangle is not a phase shift;
    a one-pixel brush origin changes phase. */
 twice(7,3,3,11,10,15);twice(7,2,3,10,10,15);
 dc.brushx=-3;twice(7,3,3,11,10,15);dc.brushx=0;
 dc.brushy=5;twice(7,2,3,10,10,15);dc.brushy=0;
 twice(7,-3,-4,19,22,15);
 twice(7,-32768,-32768,32767,32767,15);assert(!packets);
 clip=1;twice(7,8,8,W-5,H-5,15);clip=0;
 dx=3;dy=-2;twice(7,4,6,60,70,15);
 dc.w=0;twice(7,-8,0,25,50,15);dc.w=&win;
 twice(8,4,5,31,62,15);
 witness_bitmap.bpp=1;twice(8,-4,1,22,12,1);witness_bitmap.bpp=4;dx=dy=0;
 setup(8,2,2,20,20,15);writable=0;u_DrawFocusRect(seg,0);writable=1;
 expect(0,0,0,0,15,0);
 setup(7,2,2,20,20,15);dc.mapmode=8;u_DrawFocusRect(seg,0);dc.mapmode=1;
 u_DrawFocusRect(seg,0xfffc);
 wr16(seg,0,0xfffa);u_DrawFocusRect(seg,0);
 wr16(seg,0,24);wr16(seg,2,0xffff);u_DrawFocusRect(seg,0);
 wr16(seg,0,0);wr16(seg,2,0);u_DrawFocusRect(seg,0);
 assert(!packets);expect(0,0,0,0,15,0);
 setup(7,20,12,8,30,15);u_DrawFocusRect(seg,0);assert(!packets);
 setup(99,2,2,30,30,15);u_DrawFocusRect(seg,0);assert(!packets);
 puts("DrawFocusRect: indexed XOR, clipped edges, 49 thin sizes, offsets, memory DCs and rejected calls passed");
}
'''
with tempfile.TemporaryDirectory() as td:
    p = Path(td)
    (p / "t.c").write_text(pre + memory + display + post)
    subprocess.run(["cc", "-DW16_HOST", "-O1", "-fsanitize=address,undefined",
                    "-no-pie", "-I" + str(root / "src"), str(p / "t.c"),
                    "-o", str(p / "t")], check=True)
    subprocess.run([str(p / "t")], check=True, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
