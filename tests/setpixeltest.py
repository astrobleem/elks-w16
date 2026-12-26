#!/usr/bin/env python3
"""SetPixel uses actual native palette values, coordinates and failure results."""
from pathlib import Path
import subprocess,tempfile,os
root=Path(__file__).resolve().parents[1]
s=(root/'src/gdi.c').read_text();a=s.index('u32 g_SetPixel(');e=s.index('{',a)+1;n=1
while n:
 n+=(s[e]=='{')-(s[e]=='}');e+=1
mapping=(root/'src/mapping.c').read_text()
mapper=mapping[mapping.index('static int axis('):mapping.index('int gdi_map_rect(')]
code=r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef uint8_t u8;typedef uint16_t u16;typedef int16_t i16;typedef uint32_t u32;
typedef struct{u8 r,g,b,pad;}GR_PALENTRY;
typedef struct{int count;GR_PALENTRY palette[256];}GR_PALETTE;
typedef struct{int cols,rows;}GR_SCREEN_INFO;
struct win{int cw,ch;};struct dc{struct win*w;int wid,gc,mapmode;i16 wx,wy,vx,vy,wex,wey,vex,vey;};
static struct win win={71,96};static struct dc dcs[2]={{&win,1,2,1,0,0,0,0,1,1,1,1},{0,3,4,1,0,0,0,0,1,1,1,1}};
static GR_PALETTE scratch,palette;
#define w16_scratch (&scratch)
static u16 args[5];
#define AW(n) args[(n)/2]
#define AL(n) ((u32)AW(n)|((u32)AW((n)+2)<<16))
#define GS(d) (d)
#define GR_MODE_COPY 0
static int draws,palettecalls,mode=-1,fg,xout,yout,widout,gcout;
static u32 bitmap_setpixel(u16 h,i16 x,i16 y,u32 c){return 0xffffffffUL;}
static struct dc*dc_get(u16 h){return h==9?&dcs[0]:h==10?&dcs[1]:0;}
static void GrGetScreenInfo(GR_SCREEN_INFO*i){i->cols=640;i->rows=480;}
#if W16_RM_CLIP
static int clip_on;
static int dc_clip_point(struct dc*d,int x,int y){return !clip_on||(x>=10&&x<20&&y>=10&&y<20);}
#endif

static void GrGetSystemPalette(GR_PALETTE*p){*p=palette;palettecalls++;}
#ifdef GR_MODE_HAVE_PALETTE16
typedef struct{int count;GR_PALENTRY palette[16];}GR_PALETTE16;
static int srv_palette16, compactcalls;
static void GrGetSystemPalette16(GR_PALETTE16*p){
 p->count=palette.count;memcpy(p->palette,palette.palette,sizeof(p->palette));compactcalls++;
}
#endif
static int rgb_to_gr(u32 c){return c;}
static void gs_mode(struct dc*d,int m){mode=m;}
static void gs_fg(struct dc*d,int c){fg=c;}
static void GrPoint(int w,int g,int x,int y){draws++;widout=w;gcout=g;xout=x;yout=y;}
""" + mapper+s[a:e]+r"""
static u32 call(u16 dc,int x,int y,u32 c){args[0]=c;args[1]=c>>16;args[2]=y;args[3]=x;args[4]=dc;return g_SetPixel(0,0);}
static u32 oracle(u32 c){
 uint64_t best=UINT64_MAX;u32 answer=0;int i;
 for(i=0;i<16;i++){int r=(c&255)-palette.palette[i].r;
 int g=((c>>8)&255)-palette.palette[i].g,b=((c>>16)&255)-palette.palette[i].b;
 uint64_t d=(int64_t)r*r+(int64_t)g*g+(int64_t)b*b;
 if(d<best){best=d;answer=palette.palette[i].r|((u32)palette.palette[i].g<<8)|((u32)palette.palette[i].b<<16);}}
 return answer;
}
static void refuse(u16 dc,int x,int y,u32 c){
 int olddraws=draws,oldmode=mode,oldfg=fg;
 assert(call(dc,x,y,c)==0xffffffffUL);
 assert(draws==olddraws&&mode==oldmode&&fg==oldfg);
}
static void reset_map(struct dc*d){
 d->mapmode=1;d->wx=d->wy=d->vx=d->vy=0;d->wex=d->wey=d->vex=d->vey=1;
}
static void refuse_map(u16 d,int x,int y,u32 c){
 int prior=palettecalls;
#ifdef GR_MODE_HAVE_PALETTE16
 int compactprior=compactcalls;
#endif
 refuse(d,x,y,c);assert(palettecalls==prior);
#ifdef GR_MODE_HAVE_PALETTE16
 assert(compactcalls==compactprior);
#endif
}
int main(void){
 int i,r,g,b,tests=0;u32 c,got;
 palette.count=16;
 for(i=0;i<16;i++){palette.palette[i].r=(i*43)%256;palette.palette[i].g=(i*67)%256;palette.palette[i].b=(i*109)%256;}
 palette.palette[1].r=87;palette.palette[1].g=0;palette.palette[1].b=0;
 palette.palette[2].r=0;palette.palette[2].g=128;palette.palette[2].b=0;
 assert(call(9,3,4,0x00008000)==0x00008000&&fg==0x00008000);
 assert(call(9,3,4,87)==87&&fg==87); /* not hardcoded EGA128/170 */
 for(r=0;r<256;r+=17)for(g=0;g<256;g+=17)for(b=0;b<256;b+=17){
 c=r|((u32)g<<8)|((u32)b<<16);got=call(9,70,95,c);
 assert(got==oracle(c)&&fg==(int)got&&mode==GR_MODE_COPY);
 assert(xout==70&&yout==95&&widout==1&&gcout==2);tests++;
 }
 assert(call(10,639,479,87)==87&&widout==3&&gcout==4&&xout==639&&yout==479);
 /* Exercise the actual existing checked mapping routine before palette
  * queries, frame bounds and clip. Compare independent physical points. */
 dcs[0].wx=1;dcs[0].wy=2;dcs[0].vx=10;dcs[0].vy=14;
 assert(call(9,2,3,87)==87&&xout==11&&yout==15&&widout==1&&gcout==2);
 reset_map(&dcs[0]);dcs[0].vx=dcs[0].vy=10;
 assert(call(9,-2,-3,87)==87&&xout==8&&yout==7);
 reset_map(&dcs[0]);dcs[0].mapmode=8;dcs[0].wex=dcs[0].wey=2;
 dcs[0].vex=-4;dcs[0].vey=6;dcs[0].vx=30;dcs[0].vy=3;
 assert(call(9,2,2,87)==87&&xout==26&&yout==9);
 reset_map(&dcs[0]);dcs[0].vx=dcs[0].vy=-10;refuse_map(9,1,1,87);
 dcs[0].vx=70;dcs[0].vy=0;refuse_map(9,1,1,87);
 dcs[0].vx=32760;refuse_map(9,20,1,87);
 dcs[0].vx=dcs[0].vy=10;refuse_map(9,1,1,0x01000002UL);
#if W16_RM_CLIP
 clip_on=1;assert(call(9,1,1,87)==87&&xout==11&&yout==11);
 refuse_map(9,15,15,87);clip_on=0;
#endif
 reset_map(&dcs[0]);dcs[1].vx=1;refuse_map(10,639,479,87);reset_map(&dcs[1]);
 refuse(9,-1,0,0);refuse(9,0,-32768,0);refuse(9,71,0,0);refuse(9,0,96,0);
 refuse(10,640,0,0);refuse(10,0,480,0);refuse(10,32767,32767,0);
 refuse(0,0,0,0);refuse(0xc00,0,0,0);refuse(999,0,0,0);
 refuse(9,0,0,0x01000002);refuse(9,0,0,0x02000000);refuse(9,0,0,0xff000000);
 for(i=0;i<256;i+=15){if(i<=16&&i>0)continue;palette.count=i;refuse(9,0,0,0);}
 palette.count=2;assert(call(9,0,0,87)==87);
 palette.count=16;
 /* Equidistant but distinct entries must choose the first, not last. */
 for(i=0;i<16;i++)palette.palette[i].r=palette.palette[i].g=palette.palette[i].b=255;
 palette.palette[0].r=0;palette.palette[0].g=palette.palette[0].b=0;
 palette.palette[1].r=2;palette.palette[1].g=palette.palette[1].b=0;
 assert(call(9,0,0,1)==0&&fg==0);
#ifdef GR_MODE_HAVE_PALETTE16
 {
  int old=palettecalls;
  srv_palette16=1;
  assert(call(9,0,0,1)==0&&compactcalls==1&&palettecalls==old);
  palette.palette[0].r=9;
  assert(call(9,0,0,1)==2&&compactcalls==2&&palettecalls==old);
  palette.count=17;refuse(9,0,0,0);
  assert(compactcalls==3&&palettecalls==old);
  palette.count=16;srv_palette16=0;
  assert(call(9,0,0,1)==2&&compactcalls==3&&palettecalls==old+1);
 }
#endif
 printf("SetPixel: %d nearest-native-palette colors, mapped coordinates, tie, bounds and refusals passed\n",tests);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(code)
 for defs in ([],['-DGR_MODE_HAVE_PALETTE16=0x0800'],['-DW16_RM_CLIP=1'],['-DW16_RM_CLIP=1','-DGR_MODE_HAVE_PALETTE16=0x0800']):
  subprocess.run(['cc','-O1','-fsanitize=address,undefined','-fno-pie','-no-pie',*defs,str(p/'t.c'),'-o',str(p/'t')],check=True)
  subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
