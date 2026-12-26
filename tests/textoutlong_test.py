#!/usr/bin/env python3
"""Actual short and long screen TextOut branches against an independent clipped raster model."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/gdi.c').read_text();j=(root/'src/justify.c').read_text()
def extract(name):
 a=s.index(name);p=s.index('{',a)+1;depth=1
 while depth:
  depth+=(s[p]=='{')-(s[p]=='}');p+=1
 return s[a:p]+'\n'
code=r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define TA_UPDATECP 1
#define TA_RIGHT 2
#define TA_CENTER 6
#define TA_BOTTOM 8
#define TA_BASELINE 24
#define ETO_OPAQUE 2
#define GR_MODE_COPY 0
#define GR_TFASCII 1
#define GR_TFTOP 2
#define OPAQUE 2
#define COLS 60
#define ROWS 24
typedef int GR_SIZE;
struct text_justify {i16 whole;u16 rem,count,error;};
struct dc {int mapmode,wx,wy,vx,vy,wid,gc,curx,cury,bkmode,textalign;u32 textcolor,bkcolor;struct text_justify justify;} dc;
static int fm_h=5,fm_asc=4;
#define GS(d) (d)
static u8 hostmem[0x100000],raster[ROWS][COLS],want[ROWS][COLS];
static int fg,bg,usebg,draws,reads,memcalls;
static unsigned long checks;
static u16 ss=0x1000,seg=0x2000;
u8 *host_ptr(u16 s,u16 o,u16 n){assert((u32)o+n<=65536UL&&LIN(s,o)+n<=sizeof hostmem);return hostmem+LIN(s,o);}
void fcopy_in(void*d,u16 s,u16 o,u16 n){reads++;assert(n<=128);memcpy(d,host_ptr(s,o,n),n);}
static int glyph_width(int c){return c==' '?3:c=='W'?7:c=='i'?2:5;}
static u16 gdi_char_width(u8 c){return glyph_width(c);}
static void gdi_text_size(const char*s,int n,GR_SIZE*w,GR_SIZE*h,GR_SIZE*b){int i;*w=0;for(i=0;i<n;i++)*w+=glyph_width(s[i]);*h=5;*b=4;}
static struct dc*dc_get(u16 h){return h==1?&dc:0;}
static int bitmap_text(u16 h,int x,int y,u16 s,u16 o,int n,u16 opts,const int*rc){assert(h==2&&n==129&&!opts&&!rc);(void)x;(void)y;(void)s;(void)o;memcalls++;return 0;}
static int rgb_to_gr(u32 c){return c;}
static void gs_mode(struct dc*d,int mode){assert(d==&dc&&mode==GR_MODE_COPY);}
static void gs_fg(struct dc*d,int c){assert(d==&dc);fg=c;}
static void gs_bg(struct dc*d,int c){assert(d==&dc);bg=c;}
static void gs_usebg(struct dc*d,int u){assert(d==&dc);usebg=u;}
/* The stand-in raster clips drawing exactly to its tiny active screen. */
static void set_pixel(u8 out[ROWS][COLS],int x,int y,int c){if(x>=0&&x<COLS&&y>=0&&y<ROWS)out[y][x]=c;}
static void glyph(u8 out[ROWS][COLS],int x,int y,int c,int f,int b,int opaque){int a,v;
 for(v=0;v<5;v++)for(a=0;a<glyph_width(c);a++){
  int ink=c!=' '&&((c+a+v)&1);if(ink||opaque)set_pixel(out,x+a,y+v,ink?f:b);
 }}
static void GrFillRect(int wid,int gc,int x,int y,int w,int h){int a,b;assert(wid==1&&gc==2&&w>0&&h==5);draws++;
 for(b=0;b<h;b++)for(a=0;a<w;a++)set_pixel(raster,x+a,y+b,fg);}
static void GrText(int wid,int gc,int x,int y,char*buf,int n,int flags){int i;assert(wid==1&&gc==2&&n>0&&n<=128&&flags==(GR_TFASCII|GR_TFTOP));draws++;
 for(i=0;i<n;i++){glyph(raster,x,y,buf[i],fg,bg,usebg);x+=glyph_width(buf[i]);}}
'''+j[j.index('int justify_step('):j.index('u32 g_SetTextJustification(')]+extract('static int dc_guest_span(')+''.join(extract(name) for name in ('static void text_colors(','static long text_justified(') if name in s)+extract('static int text_out(')+extract('static int text_out_long(')+extract('u32 g_TextOut(')+r'''
static int invoke(int h,int x,int y,u16 s,u16 o,int n){
 wr16(ss,0,n);wr16(ss,2,o);wr16(ss,4,s);wr16(ss,6,y);wr16(ss,8,x);wr16(ss,10,h);
 return g_TextOut(ss,0);
}
static int extra_for(struct text_justify j,int spaces){
 if(!j.count)return 0;
 return spaces*j.whole+(int)(((long)j.error+spaces*(long)j.rem)/j.count);
}
static void init(int align,int opaque){int a,b;memset(&dc,0,sizeof dc);dc.mapmode=1;dc.wid=1;dc.gc=2;dc.textcolor=1;dc.bkcolor=0;
 dc.textalign=align;dc.bkmode=opaque?OPAQUE:1;draws=reads=memcalls=0;
 for(b=0;b<ROWS;b++)for(a=0;a<COLS;a++)raster[b][a]=want[b][a]=(a^b)&1;}
static void reference(const char*p,int n,int x,int y,int align,struct text_justify j,int cpx,int cpy,int opaque){
 int i,spaces=0,width=0,one=0,pad,k;
 for(i=0;i<n;i++){width+=glyph_width(p[i]);spaces+=p[i]==' ';}width+=extra_for(j,spaces);
 if(align&TA_UPDATECP){x=cpx;y=cpy;}
 if((align&TA_CENTER)==TA_CENTER)x-=width/2;else if(align&TA_RIGHT)x-=width;
 if((align&TA_BASELINE)==TA_BASELINE)y-=4;else if(align&TA_BOTTOM)y-=5;
 for(i=0;i<n;i++){
  if(p[i]==' '&&j.count){pad=glyph_width(' ')+extra_for(j,one+1)-extra_for(j,one);one++;
    if(opaque&&pad>0)for(k=0;k<pad;k++)for(int v=0;v<5;v++)set_pixel(want,x+k,y+v,0);x+=pad;
  }else{glyph(want,x,y,p[i],1,0,opaque);x+=glyph_width(p[i]);}
 }
 if(align&TA_UPDATECP)assert(dc.curx==cpx+((align&TA_RIGHT)?-width:width)&&dc.cury==cpy);
 else assert(dc.curx==cpx&&dc.cury==cpy);
 assert(dc.justify.error==(j.count?((long)j.error+spaces*(long)j.rem)%j.count:j.error));
 assert(dc.justify.count==j.count&&dc.justify.whole==j.whole&&dc.justify.rem==j.rem&&dc.textalign==align);
 assert(!memcmp(want,raster,sizeof raster));checks+=COLS*ROWS;
}
int main(void){char text[257];int a,o,k,t,z;struct text_justify j;
 int lengths[]={1,63,128,129,257};
 int aligns[]={0,TA_UPDATECP,TA_RIGHT,TA_CENTER,TA_RIGHT|TA_BOTTOM,TA_CENTER|TA_BASELINE,TA_RIGHT|TA_UPDATECP};
 for(k=0;k<257;k++)text[k]="Wi ."[k&3];
 for(z=0;z<5;z++)for(a=0;a<7;a++)for(o=0;o<2;o++)for(t=0;t<3;t++){
  int n=lengths[z],x=z==0?10:-110,y=10,cpx=z==0?20:-120;
  init(aligns[a],o);dc.curx=cpx;dc.cury=y;
  if(t){dc.justify.count=64;dc.justify.error=32;dc.justify.whole=t==1?0:-1;dc.justify.rem=t==1?37:27;}
  j=dc.justify;memcpy(host_ptr(seg,0,257),text,257);
  assert(invoke(1,x,y,seg,0,n));reference(text,n,x,y,aligns[a],j,cpx,y,o);
 }
 /* Valid negative intermediate chunk width, but a positive complete line.
  * It must render correctly rather than inherit a per-chunk width refusal. */
 init(TA_UPDATECP,1);dc.curx=200;dc.cury=2;dc.justify.count=128;dc.justify.whole=-6;
 memset(text,' ',128);memset(text+128,'W',129);j=dc.justify;
 memcpy(host_ptr(seg,0,257),text,257);assert(invoke(1,0,0,seg,0,257));reference(text,257,0,0,TA_UPDATECP,j,200,2,1);
 /* Full invalid span, output coordinate overflow, width overflow and
  * unsupported map origins must refuse before issuing a draw. */
 init(0,1);assert(!invoke(1,0,0,seg,65500,257)&&!reads&&!draws);
 assert(!invoke(1,0,0,0xfff0,0,257)&&!reads&&!draws);
 assert(!invoke(1,32767,0,seg,0,257)&&!draws);
 memset(host_ptr(seg,0,6000),'W',6000);assert(!invoke(1,0,0,seg,0,6000)&&!draws);
 dc.vx=1;reads=0;assert(!invoke(1,0,0,seg,0,129)&&!reads&&!draws);dc.vx=0;
 dc.mapmode=8;assert(!invoke(1,0,0,seg,0,129)&&!reads&&!draws);dc.mapmode=1;
 dc.textalign=TA_UPDATECP;dc.curx=32767;assert(!invoke(1,0,0,seg,0,129)&&!draws&&dc.curx==32767);
 assert(!invoke(2,0,0,seg,0,129)&&memcalls==1&&!draws);
 /* The shared guard must preserve exact segment and linear boundaries,
  * including equality at either end; the zero far pointer stays refused. */
 assert(!dc_guest_span(0,0,1));
 assert(dc_guest_span(seg,65407u,129)&&!dc_guest_span(seg,65408u,129));
 assert(dc_guest_span(0xffff,0,16)&&!dc_guest_span(0xffff,0,17));
 assert(dc_guest_span(0xf000,65407u,129)&&!dc_guest_span(0xf000,65408u,129));
 init(0,1);
 {int rect[4]={2,3,9,8};int x,y;
  /* Empty ExtTextOut still fills its opaque rectangle before returning,
   * and short justified text still follows the same shared run path. */
  assert(text_out(&dc,0,0,seg,0,0,ETO_OPAQUE,rect)&&draws==1);
  for(y=3;y<8;y++)for(x=2;x<9;x++)want[y][x]=0;
  assert(!memcmp(want,raster,sizeof raster));checks+=COLS*ROWS;
  dc.justify.count=2;dc.justify.rem=1;dc.justify.error=1;j=dc.justify;
  memcpy(host_ptr(seg,0,3),"W i",3);
  assert(text_out(&dc,10,12,seg,0,3,ETO_OPAQUE,rect));
  reference("W i",3,10,12,0,j,0,0,1);
 }
 assert(!g_TextOut(ss,0xfff5));
 printf("Short/long/opaque TextOut: %lu independent clipped raster pixels, full span/geometry refusals, alignment and rounding passed\n",checks);return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Wno-misleading-indentation','-Werror','-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
