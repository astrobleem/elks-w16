#!/usr/bin/env python3
"""Real RectVisible geometry handlers with isolated host DC/region fixtures."""
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
def fn(path,name):
 s=(root/path).read_text()
 m=re.search(r'(?m)^(?:static )?(?:(?:u32|int|void) |struct dcclip \*)'+name+r'\s*\([^;{}]*\)\s*\{',s)
 assert m,name
 start=s.index('{',m.start());end=start+1;depth=1
 while depth:
  depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[m.start():end]+'\n'
pre=r'''
#include "w16.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef struct{int x,y,width,height;}GR_RECT;
typedef struct{int cols,rows;}GR_SCREEN_INFO;
static void GrGetScreenInfo(GR_SCREEN_INFO*s){s->cols=320;s->rows=200;}
struct wnd{int frame,w,h,cw,ch;};
struct dcclip{int region;};
struct dc{struct wnd*w;int wid;u16 mapmode;i16 wx,wy,vx,vy,wex,wey,vex,vey;
#if W16_RM_CLIP
 struct dcclip*clip,*paint_clip;
#endif
};
static struct dc display[2];
static struct wnd window={4,100,80,80,60};
static struct dc *dc_get(u16 h){return h==0x200?&display[0]:h==0x202?&display[1]:0;}
#if W16_RM_CLIP
#define MWRECT_OUT 0
#define MWRECT_ALLIN 1
#define MWRECT_PARTIN 2
static struct dcclip clip={1},paint_clip={2};
static int region_kind,region_calls,queried_region;
static GR_RECT queried;
static int GrRectInRegion(int id,int x,int y,int w,int h){
 assert(id==(display[0].paint_clip?2:1));queried_region=id;queried=(GR_RECT){x,y,w,h};region_calls++;return region_kind;
}
#endif
#define DEFAULT_BITMAP 0x0aff
#define BBASE 0x0a00
#define DBASE 0x0c00
#define BITMAP_LIMIT 1
#define ND 1
struct bm{int used,w,h;};
static struct bm bitmaps[1];
#define BITMAP(i) bitmaps[(i)]
#define BITMAP_PRESENT(i) bitmap[(i)].used
struct memory_dc{int used;u16 bitmap;i16 wx,wy,vx,vy;};
static struct memory_dc memory[1];
static u8 ram[65536];
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&(u32)o+n<=sizeof(ram));return ram+o;}
'''
pre=pre.replace('bitmap[(i)].used','bitmaps[(i)].used')
code=pre+''.join(fn('src/mapping.c',n) for n in ('gdi_map_init','axis','gdi_map_point','gdi_map_rect'))+''.join(fn('src/bitmap.c',n) for n in ('bi','di','memory_point','bitmap_rect_visible'))+'\n#if W16_RM_CLIP\n'+fn('src/clip.c','dc_clip_active')+'#endif\n'+''.join(fn('src/clip.c',n) for n in ('dc_bounds','bounded','rect_pointer','g_RectVisible'))
code+=r'''
static int visible(u16 h,int l,int t,int r,int b){
 wr16(0x1000,0,32);wr16(0x1000,2,0x1000);wr16(0x1000,4,h);
 wr16(0x1000,32,l);wr16(0x1000,34,t);wr16(0x1000,36,r);wr16(0x1000,38,b);
 return g_RectVisible(0x1000,0);
}
int main(void){
 struct dc*d=&display[0];gdi_map_init(d);gdi_map_init(&display[1]);
 assert(visible(0x200,0,0,1,1)&&visible(0x200,-2,-2,1,1));
 assert(visible(0x200,319,199,321,201)&&!visible(0x200,320,0,321,1));
 assert(!visible(0x200,0,200,1,201)&&!visible(0x200,-3,0,0,1));
 assert(!visible(0x200,0,0,0,1)&&!visible(0x200,3,0,2,1)&&!visible(0xdead,0,0,1,1));
 wr16(0x1000,0,0);wr16(0x1000,2,0);wr16(0x1000,4,0x200);assert(!g_RectVisible(0x1000,0));
 wr16(0x1000,0,0xfff9);wr16(0x1000,2,0x1000);assert(!g_RectVisible(0x1000,0));assert(!g_RectVisible(0x1000,0xfffb));
 display[1].w=&window;display[1].wid=5;
 assert(!visible(0x202,80,0,100,1)&&visible(0x202,79,59,81,61));
 display[1].wid=4;assert(visible(0x202,80,0,100,1)&&!visible(0x202,100,0,101,1));
 d->mapmode=8;d->wex=d->wey=10;d->vex=-10;d->vey=10;d->vx=10;
 assert(visible(0x200,9,0,10,1)&&!visible(0x200,10,0,11,1));
 gdi_map_init(d);d->vx=32767;assert(!visible(0x200,1,0,2,1));gdi_map_init(d);
#if W16_RM_CLIP
 d->clip=&clip;region_kind=MWRECT_OUT;assert(!visible(0x200,1,1,2,2));
 region_kind=MWRECT_PARTIN;assert(visible(0x200,-5,-5,5,5));
 assert(region_calls==2&&queried.x==0&&queried.y==0&&queried.width==5&&queried.height==5);
 region_kind=MWRECT_ALLIN;assert(visible(0x200,1,1,2,2));
 region_kind=-1;assert(!visible(0x200,1,1,2,2));
 /* BeginPaint uses its temporary clip, then the private DC resumes its persistent clip. */
 d->paint_clip=&paint_clip;region_kind=MWRECT_OUT;assert(!visible(0x200,1,1,2,2)&&queried_region==2);
 d->paint_clip=0;region_kind=MWRECT_ALLIN;assert(visible(0x200,1,1,2,2)&&queried_region==1);d->clip=0;
#endif
 memory[0].used=1;memory[0].bitmap=DEFAULT_BITMAP;
 assert(visible(DBASE,0,0,1,1)&&!visible(DBASE,1,0,2,1));
 bitmaps[0]=(struct bm){1,13,7};memory[0].bitmap=BBASE;
 assert(visible(DBASE,12,6,13,7)&&!visible(DBASE,13,6,14,7));
 assert(visible(DBASE,-1,-1,1,1)&&!visible(DBASE,0,7,1,8));
 memory[0].wx=20;memory[0].wy=10;memory[0].vx=2;memory[0].vy=3;
 assert(visible(DBASE,18,7,19,8)&&!visible(DBASE,31,7,32,8));
 memory[0].vx=32767;assert(!visible(DBASE,32766,7,32767,8));
 bitmaps[0].used=0;assert(!visible(DBASE,18,7,19,8));
 memory[0].used=0;assert(!visible(DBASE,0,0,1,1));
 puts("RectVisible bounds, origins, default/owned memory DC, mapping, far validation and region outcomes passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(code)
 for region in ('0','1'):
  subprocess.run(['cc','-DW16_HOST','-DW16_RM_CLIP='+region,'-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
  subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
