#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os,re
root=pathlib.Path(__file__).resolve().parents[1]
g=(root/'src/gdi.c').read_text();g=g[g.index('u32 g_GetPixel('):]
start=g.index('{');level=1;end=start+1
while level:
    level+=(g[end]=='{')-(g[end]=='}');end+=1
g=g[:end]+'\n'
extra=(root/'src/gdi.c').read_text();extra=extra[extra.index('u32 g_PtVisible('):]
start=extra.index('{');level=1;end=start+1
while level:
    level+=(extra[end]=='{')-(extra[end]=='}');end+=1
g+=extra[:end]+'\n'
mapping=(root/'src/mapping.c').read_text();mapper=mapping[mapping.index('static int axis('):mapping.index('int gdi_map_rect(')]
clip=(root/'src/clip.c').read_text()
definition=clip[clip.index('struct dcclip {'):clip.index('void dc_clip_retain')]
functions=clip[clip.index('struct dcclip *dc_clip_active('):clip.index('void dc_clip_bind(')]+clip[clip.index('int dc_clip_paint_box('):clip.index('static int own_box(')]
pre='''#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int opt_trace;
void wlog(const char *fmt,...) {(void)fmt;}
typedef unsigned char GR_PIXELVAL;
typedef struct {unsigned gcid;int mode,region;} GR_GC_INFO;
typedef struct {unsigned char r,g,b;} RGB;
typedef struct {int count;RGB palette[256];} GR_PALETTE;
struct wnd{int cw,ch;};
struct dcclip;
struct dc{struct wnd*w;unsigned gc,wid;unsigned char paint;struct dcclip*clip,*paint_clip;
 int mapmode; i16 wx,wy,vx,vy,wex,wey,vex,vey;};
static struct wnd w={100,80};static struct dc d={&w,4,5,0,0,0,1,0,0,0,0,1,1,1,1};
static int expect_x=17, expect_y=5, memcalls;
static int cap=0x1000,region,gccalls,readcalls,palcalls,pixel=12,palcount=16;
#if W16_RM_CLIP
#define MWREGION_NULL 1
#define MWREGION_SIMPLE 2
#define MWREGION_COMPLEX 3
typedef unsigned GR_REGION_ID;
typedef struct { int x,y,width,height; } GR_RECT;
static int kind, boxcalls, pointcalls, inexact;
static GR_RECT server_box;
static int GrGetRegionBox(GR_REGION_ID id,GR_RECT *r)
{ assert(id>0); boxcalls++; *r=server_box; return kind; }
static int GrPointInRegion(GR_REGION_ID id,int x,int y)
{ assert(id>0&&x==expect_x&&y==expect_y); pointcalls++; return inexact; }
#endif
u8 w16_scratch[W16_SCRATCH],host_mem[0x110000];
u8*host_ptr(u16 s,u16 o,u16 n){assert((u32)o+n<=65536);return host_mem+LIN(s,o);}
static u32 bitmap_getpixel(u16 h,i16 x,i16 y){if(h==0x201){assert(x==-2&&y==3);memcalls++;return 0x010203;}return 0xffffffffUL;}
struct dc*dc_get(u16 h){return h==0x200?&d:0;}
void GrGetGCInfo(unsigned gc,GR_GC_INFO*i){gccalls++;i->gcid=gc;i->mode=cap;i->region=region;}
void GrReadArea(unsigned wid,int x,int y,int width,int height,GR_PIXELVAL*p){assert(wid==5&&x==expect_x&&y==expect_y&&width==1&&height==1);readcalls++;*p=pixel;}
void GrGetSystemPalette(GR_PALETTE*p){int i;palcalls++;p->count=palcount;for(i=0;i<16;i++){p->palette[i].r=i;p->palette[i].g=2*i;p->palette[i].b=3*i;}}
#ifdef GR_MODE_HAVE_PALETTE16
typedef struct{int count;RGB palette[16];} GR_PALETTE16;
static int srv_palette16, compactcalls, tweak;
static void GrGetSystemPalette16(GR_PALETTE16*p){
 int i;compactcalls++;p->count=palcount;
 for(i=0;i<16;i++){p->palette[i].r=i+tweak;p->palette[i].g=2*i;p->palette[i].b=3*i;}
}
#endif
'''
test='''int main(void){int before;
wr16(0x1000,0,5);wr16(0x1000,2,17);wr16(0x1000,4,0x200);
assert(g_GetPixel(0x1000,0)==0x24180c);assert(readcalls==1&&palcalls==1);assert(g_PtVisible(0x1000,0)==1);
palcount=2;pixel=1;assert(g_GetPixel(0x1000,0)==0x030201);pixel=2;assert(g_GetPixel(0x1000,0)==0xffffffffUL);palcount=16;pixel=12;
before=readcalls;cap=0;assert(g_GetPixel(0x1000,0)==0xffffffffUL);assert(readcalls==before);assert(!g_PtVisible(0x1000,0));assert(readcalls==before);cap=0x1000;
region=1;assert(g_GetPixel(0x1000,0)==0xffffffffUL);assert(readcalls==before);assert(!g_PtVisible(0x1000,0));assert(readcalls==before);region=0;
wr16(0x1000,2,100);assert(g_GetPixel(0x1000,0)==0xffffffffUL);assert(readcalls==before);
wr16(0x1000,2,0xffff);assert(g_GetPixel(0x1000,0)==0xffffffffUL);assert(readcalls==before);wr16(0x1000,2,17);
pixel=255;assert(g_GetPixel(0x1000,0)==0xffffffffUL);assert(!g_PtVisible(0x1000,0));pixel=12;palcount=0;assert(g_GetPixel(0x1000,0)==0xffffffffUL);
assert(g_GetPixel(0x1000,0xfffb)==0xffffffffUL);
/* Exact mapped device coordinate, no change to owned-memory dispatch. */
{
 int calls,reads;
 palcount=16;pixel=12;
 d.wx=1;d.wy=2;d.vx=10;d.vy=14;
 wr16(0x1000,2,2);wr16(0x1000,0,3);expect_x=11;expect_y=15;
 assert(g_GetPixel(0x1000,0)==0x24180c&&g_PtVisible(0x1000,0));
 d.wx=d.wy=0;d.vx=d.vy=10;wr16(0x1000,2,(u16)-2);wr16(0x1000,0,(u16)-3);expect_x=8;expect_y=7;
 assert(g_GetPixel(0x1000,0)==0x24180c&&g_PtVisible(0x1000,0));
 d.mapmode=8;d.wex=d.wey=2;d.vex=-4;d.vey=6;d.vx=30;d.vy=3;
 wr16(0x1000,2,2);wr16(0x1000,0,2);expect_x=26;expect_y=9;
 assert(g_GetPixel(0x1000,0)==0x24180c&&g_PtVisible(0x1000,0));
 d.mapmode=1;d.wex=d.wey=d.vex=d.vey=1;d.vx=32760;d.vy=0;wr16(0x1000,2,20);
 calls=gccalls;reads=readcalls;assert(g_GetPixel(0x1000,0)==0xffffffffUL&&!g_PtVisible(0x1000,0));assert(calls==gccalls&&reads==readcalls);
 d.vx=-10;wr16(0x1000,2,1);assert(g_GetPixel(0x1000,0)==0xffffffffUL&&!g_PtVisible(0x1000,0));assert(calls==gccalls&&reads==readcalls);
 d.vx=99;assert(g_GetPixel(0x1000,0)==0xffffffffUL&&!g_PtVisible(0x1000,0));assert(calls==gccalls&&reads==readcalls);
 wr16(0x1000,4,0x201);wr16(0x1000,2,(u16)-2);wr16(0x1000,0,3);
 assert(g_GetPixel(0x1000,0)==0x010203&&memcalls==1&&calls==gccalls&&reads==readcalls);
 wr16(0x1000,4,0x200);d.vx=d.vy=d.wx=d.wy=0;expect_x=17;expect_y=5;
 wr16(0x1000,2,17);wr16(0x1000,0,5);
}

#if W16_RM_CLIP
{
 struct dcclip damaged={1,1,0,{0}}, next={2,1,0,{0}}, empty={3,1,0,{0}};
 int rpc=gccalls, reads=readcalls;
 d.paint=1; d.clip=&damaged; region=1; palcount=16; pixel=12;
 server_box=(GR_RECT){2,0,15,20}; kind=MWREGION_SIMPLE;
 assert(g_GetPixel(0x1000,0)==0xffffffffUL);
 assert(g_GetPixel(0x1000,0)==0xffffffffUL);
 assert(boxcalls==1&&gccalls==rpc&&pointcalls==0&&readcalls==reads);
 /* A different snapshot uses a fresh box. Its complex hole still goes
  * through the ordinary exact region query. */
 d.clip=&next; server_box.width=16; kind=MWREGION_COMPLEX;
 /* Logical (7,-5) maps to (17,5); both cached bounds and exact complex
  * region must receive the device point, not the raw logical point. */
 d.vx=d.vy=10;wr16(0x1000,2,7);wr16(0x1000,0,(u16)-5);
 assert(g_GetPixel(0x1000,0)==0xffffffffUL);
 assert(boxcalls==2&&gccalls==rpc+1&&pointcalls==1&&readcalls==reads);
 inexact=1;
 assert(g_GetPixel(0x1000,0)==0x24180c);
 assert(boxcalls==2&&gccalls==rpc+2&&pointcalls==2&&readcalls==reads+1);
 /* Restored immutable snapshot gets the original, not current bounds. */
 d.clip=&damaged;
 assert(g_GetPixel(0x1000,0)==0xffffffffUL&&gccalls==rpc+2&&boxcalls==2);
 /* A transport/error result is never cached as an empty region. */
 d.clip=&empty; kind=0;
 assert(g_GetPixel(0x1000,0)==0x24180c);
 assert(boxcalls>2&&readcalls==reads+2);
 kind=MWREGION_NULL; rpc=gccalls; reads=readcalls;
 assert(g_GetPixel(0x1000,0)==0xffffffffUL&&gccalls==rpc&&readcalls==reads);
 d.vx=d.vy=0;wr16(0x1000,2,17);wr16(0x1000,0,5);
}
#endif
#ifdef GR_MODE_HAVE_PALETTE16
{
 int old=palcalls;
 d.paint=0; d.clip=0; region=0;
 srv_palette16=1; palcount=16; pixel=12;
 assert(g_GetPixel(0x1000,0)==0x24180c&&compactcalls==1&&palcalls==old);
 tweak=1;assert(g_GetPixel(0x1000,0)==0x24180d&&compactcalls==2&&palcalls==old);
 palcount=17;assert(g_GetPixel(0x1000,0)==0xffffffffUL&&compactcalls==3);
 srv_palette16=0;palcount=16;
 assert(g_GetPixel(0x1000,0)==0x24180c&&compactcalls==3&&palcalls==old+1);
}
#endif
puts("GetPixel mapped readback and PtVisible, palette RGB, oldserver refusal, clipping and bounds checks passed");return 0;}
'''
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td);(p/'test.c').write_text(pre+'\n#if W16_RM_CLIP\n'+definition+functions+'\n#endif\n'+mapper+g+test)
    for mode,defs in ((0,[]),(0,['-DGR_MODE_HAVE_PALETTE16=0x0800']),(1,[]),(1,['-DGR_MODE_HAVE_PALETTE16=0x0800'])):
        subprocess.run(['cc','-DW16_HOST',f'-DW16_RM_CLIP={mode}',*defs,'-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
        subprocess.run([str(p/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
