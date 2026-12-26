#!/usr/bin/env python3
import pathlib,tempfile,subprocess
root=pathlib.Path(__file__).resolve().parents[1]
s=(root/'src/gdi.c').read_text()
def function(name):
 a=s.index(name);b=s.index('\n}',a)+2
 return s[a:b]
pre='''#include "w16.h"
#include <assert.h>
#include <string.h>
typedef struct{int cols,rows;}GR_SCREEN_INFO;
typedef unsigned long GR_COLOR;
typedef unsigned int GR_PIXELVAL;
typedef int GR_GC_ID;
static struct wnd{int cw,ch;}win={4,3};
static struct dc{struct wnd *w;int gc,wid;}dc={&win,1,2};
static struct dc*dc_get(u16 h){return h==7?&dc:0;}
static void GrGetScreenInfo(GR_SCREEN_INFO *s){s->cols=4;s->rows=3;}
#define GR_MODE_XOR 1
#define GR_MODE_INVERT 2
#define GR_MODE_EXCLUDEENDPOINT 0x100
#define GR_RGB(r,g,b) ((GR_COLOR)((r)|((g)<<8)|((unsigned long)(b)<<16)))
static int draw_mode,raw,fg_calls,raw_calls,mode_calls;
static GR_COLOR draw_fg;
static GR_PIXELVAL invert_mask,screen_mask;
static u8 nocache,srv_exclend;
static void GrSetGCMode(int gc,int mode){assert(gc==1);draw_mode=mode;mode_calls++;}
static void GrSetGCForeground(int gc,GR_COLOR c){assert(gc==1);draw_fg=c;raw=0;fg_calls++;}
static void GrSetGCForegroundPixelVal(int gc,GR_PIXELVAL c){assert(gc==1);draw_fg=c;raw=1;raw_calls++;}
static u8 bits[3][4],mem[128];
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1050&&o+n<=128);return mem+o;}
static void GrFillRect(int w,int gc,int l,int t,int dx,int dy){
 int x,y;assert(w==2&&gc==1);
 if(invert_mask){
   assert((draw_mode&~GR_MODE_EXCLUDEENDPOINT)==GR_MODE_XOR);
   assert(raw&&draw_fg==screen_mask);
 }else{
   assert((draw_mode&~GR_MODE_EXCLUDEENDPOINT)==GR_MODE_INVERT);
   assert(!raw&&draw_fg==GR_RGB(255,255,255));
 }
 for(y=t;y<t+dy;y++)for(x=l;x<l+dx;x++){
   assert(y>=0&&y<3&&x>=0&&x<4);
   bits[y][x]^=screen_mask;
 }
}
'''
state=s[s.index('struct gcstate {'):s.index('static struct gcstate gcs')]
poststate='''
static struct gcstate gs={1,0,0,0,0,0};
#define GS(d) (&gs)
'''
post='''static void check(GR_PIXELVAL mask,int indexed){
 u16 s=0x1050;
 unsigned y,x;
 u8 original[3][4];
 invert_mask=indexed?mask:0;screen_mask=mask;
 memset(&gs,0,sizeof gs);gs.gc=1;
 fg_calls=raw_calls=mode_calls=0;raw=0;srv_exclend=indexed;
 dc.w=&win;
 for(y=0;y<3;y++)for(x=0;x<4;x++) bits[y][x]=(x+3*y)&mask;
 memcpy(original,bits,sizeof bits);
 wr16(s,0,32);wr16(s,2,s);wr16(s,4,7);
 wr16(s,32,0x8000);wr16(s,34,1);wr16(s,36,32767);wr16(s,38,32767);
 assert(u_InvertRect(s,0));
 for(y=0;y<3;y++)for(x=0;x<4;x++)
   assert(bits[y][x]==(y?original[y][x]^mask:original[y][x]));
 assert(u_InvertRect(s,0));assert(!memcmp(bits,original,sizeof bits));
 assert(mode_calls==1);
 assert(indexed?(raw_calls==1&&fg_calls==0):(raw_calls==0&&fg_calls==1));
 /* Desktop clipping uses screen bounds. */
 dc.w=0;assert(u_InvertRect(s,0));
 wr16(s,0,0xfffa);assert(!u_InvertRect(s,0));
 /* A later RGB request with the same numeric value must discard raw state. */
 if(indexed){gs_fg(&gs,mask);assert(!raw&&fg_calls==1);
   gs_invert(&gs);assert(raw&&raw_calls==2&&draw_fg==mask);}
}
int main(void){
 check(1,1);check(3,1);check(15,1);check(255,1);check(15,0);return 0;
}'''
with tempfile.TemporaryDirectory() as td:
 p=pathlib.Path(td);(p/'t.c').write_text(pre+state+poststate+
     function('static void gs_mode(')+function('static void gs_fg(')+
     function('static void gs_xor_pixel(')+function('static void gs_invert(')+function('u32 u_InvertRect(')+post)
 subprocess.run(['cc','-DW16_HOST','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env={'ASAN_OPTIONS':'detect_leaks=0'})
