#!/usr/bin/env python3
"""Real display DC clip lifecycle with a rectangular region-server test double."""
import pathlib,re,subprocess,tempfile,os
root=pathlib.Path(__file__).resolve().parents[1]
clip=(root/'src/clip.c').read_text()
gdi=(root/'src/gdi.c').read_text()
h=(root/'src/wapi.h').read_text()
def func(name):
 m=re.search(r'^(?:static )?(?:struct dc \*|u32 |u16 |void |int )'+name+r'\(',gdi,re.M);assert m,name
 p=gdi.index('{',m.start());e=p+1;n=1
 while n:n+=(gdi[e]=='{')-(gdi[e]=='}');e+=1
 return gdi[m.start():e]+'\n'
code=r'''#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int GR_WINDOW_ID,GR_GC_ID,GR_REGION_ID;
typedef struct {int x,y,width,height;} GR_RECT;
typedef struct {int cols,rows;} GR_SCREEN_INFO;
struct wnd {GR_WINDOW_ID frame;int w,h,cw,ch;};
#define MAXDC 6
#define HDC_BASE 0x200
#define DC_SAVE_DEPTH 4
#define MWREGION_NULL 1
#define MWREGION_SIMPLE 2
#define MWREGION_COMPLEX 3
'''
code+=re.search(r'struct text_justify \{.*?\};',h,re.S)[0]+'\n'
code+=re.search(r'struct dc \{.*?\n\};',h,re.S)[0]+'\n'
code+=r'''
static struct dc dcs[MAXDC],dc_saved[MAXDC][DC_SAVE_DEPTH];
static u8 dc_saved_count[MAXDC];
static struct {int known,gc;} gcs[MAXDC];
#define GS(d) (&gcs[((d)->hdc-HDC_BASE)>>1])
static int nocache;
static struct {int used;GR_RECT r;} regions[64];
static int live,bound,fail;
void GrGetScreenInfo(GR_SCREEN_INFO*s){s->cols=640;s->rows=480;}
int GrNewRegion(void){int i;if(fail)return 0;for(i=1;i<64;i++)if(!regions[i].used){regions[i].used=1;memset(&regions[i].r,0,sizeof(GR_RECT));live++;return i;}assert(0);return 0;}
void GrDestroyRegion(int i){assert(i>0&&regions[i].used);regions[i].used=0;live--;}
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
void GrUnionRectWithRegion(int i,GR_RECT*r){assert(regions[i].used);regions[i].r=*r;}
void GrUnionRegion(int d,int a,int b){assert(regions[d].used&&regions[a].used&&a==b);regions[d].r=regions[a].r;}
void GrIntersectRegion(int d,int a,int b){
 GR_RECT x=regions[a].r,y=regions[b].r,r;
 assert(regions[d].used&&regions[a].used&&regions[b].used);
 r.x=max(x.x,y.x);r.y=max(x.y,y.y);r.width=max(0,min(x.x+x.width,y.x+y.width)-r.x);
 r.height=max(0,min(x.y+x.height,y.y+y.height)-r.y);regions[d].r=r;
}
void GrSetGCRegion(int gc,int r){assert(gc==1&&(!r||regions[r].used));bound=r;}
int GrGetRegionBox(int i,GR_RECT*r){assert(regions[i].used);*r=regions[i].r;return r->width&&r->height?MWREGION_SIMPLE:MWREGION_NULL;}
int GrPointInRegion(int i,int x,int y){GR_RECT r=regions[i].r;assert(regions[i].used);return x>=r.x&&y>=r.y&&x<r.x+r.width&&y<r.y+r.height;}
void GrDestroyGC(int g){(void)g;}
u16 bitmap_savedc(u16 h){(void)h;return 0;}
u16 bitmap_restoredc(u16 h,i16 l){(void)h;(void)l;return 0;}
static u8 mem[65536];
u8*host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&(u32)o+n<=65536);return mem+o;}
'''
# Real implementation, excluding unrelated region-object and polygon APIs.
code+=clip[clip.index('static void dc_bounds('):clip.index('static int rect_pointer(')]
code+=clip[clip.index('struct dcclip {'):clip.index('static u32 clip_rect(')]
code+=''.join(func(n) for n in ('dc_get','dc_release','dc_finish_paint','g_SaveDC','g_RestoreDC'))
code+=r'''
static void rect_is(struct dc*d,int x,int y,int wid,int ht){
 GR_RECT r;int n=own_box(d,&r);assert(n==MWREGION_SIMPLE);
 assert(r.x==x&&r.y==y&&r.width==wid&&r.height==ht);
 if(dc_clip_active(d))assert(bound==dc_clip_active(d)->region);
}
static int save(void){wr16(0x1000,0,HDC_BASE);return g_SaveDC(0x1000,0);}
static int restore(void){wr16(0x1000,0,0xffff);wr16(0x1000,2,HDC_BASE);return g_RestoreDC(0x1000,0);}
int main(void){
 struct wnd w={10,100,100,100,100};struct dc*d=&dcs[0];GR_RECT r={10,12,70,70};GR_REGION_ID id;
 d->used=d->owned=1;d->hdc=HDC_BASE;d->gc=1;d->wid=11;d->w=&w;
 assert(install(d,new_rect(&r)));rect_is(d,10,12,70,70);assert(live==1&&save()==1);
 d->paint=1;assert(dc_clip_paint(d,20,0,45,60));rect_is(d,20,12,25,48);
 assert(!dc_clip_point(d,15,20)&&dc_clip_point(d,22,20)&&live==3);
 r=(GR_RECT){23,15,8,8};assert(install(d,new_rect(&r)));rect_is(d,23,15,8,8);
 /* A failed restore must keep current effective region, saved user clip and update. */
 fail=1;assert(!restore()&&dc_saved_count[0]==1);rect_is(d,23,15,8,8);fail=0;
 assert(restore()&&d->paint);rect_is(d,20,12,25,48);assert(live==3);
 assert(save()==1);
 dc_finish_paint(HDC_BASE);assert(!d->paint&&live==1);rect_is(d,10,12,70,70);
 /* SaveDC inside paint stores only user clip, never the old update fence. */
 r=(GR_RECT){0,0,40,40};assert(install(d,new_rect(&r)));assert(restore()&&!d->paint);
 rect_is(d,10,12,70,70);assert(live==1);
 d->paint=1;assert(dc_clip_paint(d,0,0,100,100)&&live==1);
 dc_finish_paint(HDC_BASE);rect_is(d,10,12,70,70);
 assert(save()==1);d->paint=1;assert(dc_clip_paint(d,0,0,5,5));
 assert(!dc_clip_point(d,1,1));dc_release(HDC_BASE);
 assert(!live&&!bound&&!dc_saved_count[0]&&!dc_get(HDC_BASE));
 /* Common paint still owns one ephemeral clip and releases normally. */
 memset(d,0,sizeof(*d));d->used=d->paint=1;d->gc=1;d->hdc=HDC_BASE;d->w=&w;d->wid=11;
 assert(dc_clip_paint(d,3,4,6,8)&&live==1&&!d->paint_region);
 rect_is(d,3,4,3,4);dc_finish_paint(HDC_BASE);assert(!dc_get(HDC_BASE)&&!bound&&!live);
 /* Allocation failure establishing paint clip does not discard user region. */
 memset(d,0,sizeof(*d));d->used=d->owned=d->paint=1;d->gc=1;d->hdc=HDC_BASE;d->w=&w;d->wid=11;
 id=new_rect(&r);assert(install(d,id));fail=1;
 assert(!dc_clip_paint(d,0,0,10,10)&&live==1&&!d->paint_region);
 dc_finish_paint(HDC_BASE);rect_is(d,0,0,40,40);fail=0;dc_release(HDC_BASE);
 assert(!live&&!bound);
 puts("Private DC user clip vs paint intersection, full/empty updates, SaveDC/RestoreDC, failure rollback, common paint and teardown passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=pathlib.Path(td);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-DW16_RM_CLIP=1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS="detect_leaks=0"))
