#!/usr/bin/env python3
"""Exercise the actual indexed-screen PDxn path and independent raster truth table."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'src/gdi.c').read_text()
mapping=(root/'src/mapping.c').read_text()
def extract(name,text=source):
 a=text.index(name);end=text.index('{',a)+1;depth=1
 while depth:
  depth+=(text[end]=='{')-(text[end]=='}');end+=1
 return text[a:end]
code=r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned int GR_PIXELVAL;
typedef unsigned long GR_COLOR;
typedef u16 GR_BITMAP;
typedef struct {int cols,rows;} GR_SCREEN_INFO;
#define GR_MODE_COPY 0
#define GR_MODE_XOR 1
#define BS_PATTERN 3
#define C 24
#define R 19
static GR_PIXELVAL invert_mask;
static struct gobj {u32 color;int style,null;} obj;
static struct wnd {int cw,ch;} win={C,R};
static struct dc {struct wnd*w;int wid,gc,brush;u32 bkcolor,textcolor;int brushx,brushy;u16 mapmode;i16 wx,wy,vx,vy,wex,wey,vex,vey;} dc={&win,1,2,1,0,0,1,2,1,0,0,0,0,1,1,1,1};
static struct {int w,h,mono;u16 rows[16];u32 colors[2];} bmps[1];
static u8 ram[64],pix[R][C],before[R][C];
static u16 scratch[640];
#define w16_scratch scratch
#define GS(d) (d)
static int drawmode,fg,bg,usebg,calls,memcalls,mask;
static unsigned long checks;
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&o+n<=64);return ram+o;}
static int rgb_to_gr(u32 c){return c;}
static struct dc*dc_get(u16 h){return h==1?&dc:0;}
static struct gobj*obj_get(u16 h){return h==1?&obj:0;}
static int bitmap_object(u16 h,int type,int unused){(void)type;(void)unused;return h==2?1:0;}
#define OBJ_BRUSH 2
static int bitmap_patblt(u16 h,int x,int y,int w,int ht,u32 rop,u32 c,int st,int null){
 (void)x;(void)y;(void)w;(void)ht;(void)rop;(void)c;(void)st;(void)null;assert(h==2);memcalls++;return 0;}
static int brush_pat(struct dc*d){assert(d==&dc);return obj.style==BS_PATTERN?0:-1;}
static int brush_of(struct dc*d,GR_COLOR*c){assert(d==&dc);*c=obj.color;return !obj.null;}
static void GrGetScreenInfo(GR_SCREEN_INFO*s){s->cols=C;s->rows=R;}
static void GrFindColor(int c,GR_PIXELVAL*p){*p=c;}
static void gs_xor_pixel(struct dc*d,GR_PIXELVAL p){assert(d==&dc&&p<=mask);drawmode=GR_MODE_XOR;fg=p;}
static void gs_mode(struct dc*d,int m){assert(d==&dc);drawmode=m;}
static void gs_fg(struct dc*d,int c){assert(d==&dc);fg=c;}
static void gs_bg(struct dc*d,int c){assert(d==&dc);bg=c;}
static void gs_usebg(struct dc*d,int c){assert(d==&dc);usebg=c;}
static void gs_invert(struct dc*d){gs_xor_pixel(d,mask);}
#define GR_RGB(r,g,b) ((r)?mask:0)
void wlog(const char*fmt,...){(void)fmt;assert(0);}
static void paint(int x,int y,int p){
 assert(x>=0&&x<C&&y>=0&&y<R&&p>=0&&p<=mask);
 if(drawmode==GR_MODE_XOR)pix[y][x]^=p;else pix[y][x]=p;
}
static void GrFillRect(int wid,int gc,int x,int y,int w,int h){int a,b;
 assert(wid==1&&gc==2&&w>0&&h>0);calls++;
 for(b=y;b<y+h;b++)for(a=x;a<x+w;a++)paint(a,b,fg);}
static void GrBitmap(int wid,int gc,int x,int y,int w,int h,GR_BITMAP*data){int a,b,bit;
 assert(wid==1&&gc==2&&w>0&&h>0&&16+2*((w+15)/16)*h<=512);calls++;
 for(b=0;b<h;b++)for(a=0;a<w;a++){
  bit=(data[b*((w+15)/16)+a/16]>>(15-a%16))&1;
  if(bit||usebg)paint(x+a,y+b,bit?fg:bg);
 }}
'''+extract('static int axis(',mapping)+extract('int gdi_map_point(',mapping)+extract('int gdi_map_rect(',mapping)+extract('static int pat_fill(')+extract('static int pat_mapped_rect(')+extract('static int pat_xnor(')+extract('u32 g_PatBlt(')+r'''
static u16 s=0x1000;
static void setup(int x,int y,int w,int h,int dcnum){int a,b;
 calls=memcalls=0;
 for(b=0;b<R;b++)for(a=0;a<C;a++)pix[b][a]=(a*5+b*11)&mask;
 memcpy(before,pix,sizeof pix);
 wr32(s,0,0x00a50065UL);wr16(s,4,h);wr16(s,6,w);wr16(s,8,y);wr16(s,10,x);wr16(s,12,dcnum);
}
static int mod(int x,int z){int v=x%z;return v<0?v+z:v;}
static void verify(int x,int y,int r,int b,int zero,int one,int pat){int a,j,bit,want;
 for(j=0;j<R;j++)for(a=0;a<C;a++){
  want=before[j][a];if(a>=x&&a<r&&j>=y&&j<b){
   bit=pat&&((bmps[0].rows[mod(j-dc.brushy,bmps[0].h)]>>(15-mod(a-dc.brushx,bmps[0].w)))&1);
   want^=mask^(bit?one:zero);
  }
  assert(pix[j][a]==want);checks++;
 }}
static void verify_regular(int x,int y,int r,int b,int zero,int one,int pat,u32 rop){
 int a,j,bit,want,p;
 for(j=0;j<R;j++)for(a=0;a<C;a++){
  want=before[j][a];if(a>=x&&a<r&&j>=y&&j<b){
   bit=pat&&((bmps[0].rows[mod(j-dc.brushy,bmps[0].h)]>>(15-mod(a-dc.brushx,bmps[0].w)))&1);
   p=bit?one:zero;
   switch(rop){case 0x00f00021UL:want=p;break;case 0x005a0049UL:want^=p;break;
   case 0x00550009UL:want^=mask;break;case 0x00000042UL:want=0;break;
   case 0x00ff0062UL:want=mask;break;default:assert(0);}
  }
  assert(pix[j][a]==want);checks++;
 }}
static void mapped_regular(void){
 static const u32 ops[]={0x00f00021UL,0x005a0049UL,0x00550009UL,0x00000042UL,0x00ff0062UL};
 int ms,c,k,one,zero;
 for(ms=1;ms<=15;ms=(ms<<1)|1){mask=invert_mask=ms;obj.style=obj.null=0;
  dc.mapmode=1;dc.wx=dc.wy=0;dc.vx=5;dc.vy=4;
  for(c=0;c<=ms;c++)for(k=0;k<5;k++){
   obj.color=c;setup(1,2,5,4,1);wr32(s,0,ops[k]);assert(g_PatBlt(s,0));
   verify_regular(6,6,11,10,c,c,0,ops[k]);
  }
  dc.mapmode=8;dc.wex=dc.wey=2;dc.vex=-4;dc.vey=6;dc.vx=18;dc.vy=0;
  obj.style=BS_PATTERN;bmps[0].mono=1;dc.brushx=-3;dc.brushy=2;
  for(zero=0;zero<=ms;zero++)for(one=0;one<=ms;one++){
   dc.textcolor=zero;dc.bkcolor=one;setup(2,2,3,4,1);wr32(s,0,ops[0]);
   assert(g_PatBlt(s,0));verify_regular(8,6,14,18,zero,one,1,ops[0]);
  }
  dc.mapmode=1;dc.vx=-2;dc.vy=-3;dc.textcolor=0;dc.bkcolor=ms;setup(0,0,7,9,1);wr32(s,0,ops[0]);assert(g_PatBlt(s,0));
  verify_regular(0,0,5,6,0,ms,1,ops[0]);
  obj.style=0;obj.color=ms;dc.vx=1;dc.vy=-2;setup(11,12,-3,-4,1);wr32(s,0,ops[0]);assert(g_PatBlt(s,0));
  verify_regular(9,6,12,10,ms,ms,0,ops[0]);
 }
 dc.vx=32760;dc.vy=0;setup(20,1,4,4,1);wr32(s,0,ops[0]);assert(!g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 dc.vx=-10;setup(0,0,2,2,1);wr32(s,0,ops[0]);assert(g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 dc.mapmode=8;dc.vx=0;dc.wex=dc.wey=4;dc.vex=dc.vey=1;setup(0,0,1,1,1);wr32(s,0,ops[0]);
 assert(g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
}
int main(void){int ms,z,o,i,mode;
 bmps[0].w=7;bmps[0].h=9;
 for(i=0;i<9;i++)bmps[0].rows[i]=(u16)(0xa591u^(0x3719u*i));
 for(ms=1;ms<=15;ms=(ms<<1)|1){mask=invert_mask=ms;
  obj.style=0;obj.null=0;
  for(z=0;z<=ms;z++){
   setup(3,4,6,9,1);obj.color=z;
   assert(g_PatBlt(s,0));verify(3,4,9,13,z,z,0);
   assert(g_PatBlt(s,0));assert(!memcmp(pix,before,sizeof pix));
  }
  obj.style=BS_PATTERN;
  for(mode=0;mode<2;mode++)for(z=0;z<=ms;z++)for(o=0;o<=ms;o++){
   bmps[0].mono=mode;bmps[0].colors[0]=dc.textcolor=z;bmps[0].colors[1]=dc.bkcolor=o;
   dc.brushx=-3;dc.brushy=2;dc.vx=1;dc.vy=-1;
   setup(11,12,-15,-9,1);assert(g_PatBlt(s,0));verify(-3,2,12,11,z,o,1);
   assert(g_PatBlt(s,0));assert(!memcmp(pix,before,sizeof pix));
   dc.vx=dc.vy=0;dc.brushx=5;dc.brushy=-4;
   setup(-3,-4,30,30,1);assert(g_PatBlt(s,0));verify(0,0,C,R,z,o,1);
  }
 }
 mask=invert_mask=15;obj.style=BS_PATTERN;bmps[0].mono=1;dc.textcolor=1;dc.bkcolor=16;
 setup(3,5,7,9,1);assert(!g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 dc.bkcolor=2;setup(32767,4,2,4,1);assert(!g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 setup(-6,-5,2,3,1);assert(g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 setup(3,5,7,9,2);assert(!g_PatBlt(s,0)&&!calls&&memcalls==1&&!memcmp(pix,before,sizeof pix));
 invert_mask=0;setup(3,5,7,9,1);assert(!g_PatBlt(s,0)&&!calls&&!memcmp(pix,before,sizeof pix));
 invert_mask=15;assert(!g_PatBlt(s,0xfff3)&&!calls);
 mapped_regular();
 printf("PDxn and mapped PatBlt: %lu independent indexed raster pixels and bounded refusals passed\n",checks);return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Wno-unused-parameter','-Wno-sign-compare','-Wno-misleading-indentation','-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
