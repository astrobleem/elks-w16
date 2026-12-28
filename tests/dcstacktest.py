#!/usr/bin/env python3
import pathlib,re,subprocess,tempfile,os
root=pathlib.Path(__file__).resolve().parents[1]
s=(root/'src/gdi.c').read_text();h=(root/'src/wapi.h').read_text()
def func(name):
 m=re.search(r'^(?:static )?(?:struct dc \*|u32 |u16 |void |int )'+name+r'\(',s,re.M);assert m,name
 p=s.index('{',m.start());e=p+1;n=1
 while n:n+=(s[e]=='{')-(s[e]=='}');e+=1
 return s[m.start():e]+'\n'
code='''#include "w16.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#define MAXDC 6
#define HSTOCK 0x300
#define HDC_BASE 0x200
#define HOBJ_BASE 0x400
#define DC_SAVE_DEPTH 4
typedef int GR_WINDOW_ID;typedef int GR_GC_ID;
struct wnd{GR_WINDOW_ID client;u16 hwnd;int cls,ctl,invalid,erase,ul,ut,ur,ub;u32 order;};
#define MAXCLASS 2
#define CS_OWNDC 0x20
#define DESKTOP_HWND 1
#define WM_ERASEBKGND 0x14
static struct {int used,style;} classes[MAXCLASS]={{1,CS_OWNDC},{1,0}};
static struct wnd wins[3]={{12,0x100,0,0,1,0,0,0,100,100,1},
 {13,0x102,0,0,1,0,0,0,100,100,2},{15,0x104,1,0,1,0,0,0,100,100,3}};
static struct wnd *win_get(u16 h){int i;for(i=0;i<3;i++)if(wins[i].hwnd==h)return &wins[i];return 0;}
static void caret_paint(u16 h,int begin){(void)h;(void)begin;}
static void paint_done(struct wnd *w){(void)w;}
static void win_invalidate_all(struct wnd*w,int erase){w->invalid=1;w->erase=erase;}
void dc_destroy_owned(struct wnd*w);
static int erase_destroy;
static u32 win_send(struct wnd*w,u16 msg,u16 h,u32 lp){
 (void)msg;(void)h;(void)lp;
 if(erase_destroy){dc_destroy_owned(w);w->hwnd=0;w->order++;}
 return 1;
}
typedef int GR_SIZE;
'''
code+=re.search(r'struct text_justify \{.*?\};',h,re.S)[0]+'\n'
code+=re.search(r'struct dc \{.*?\n\};',h,re.S)[0]
code+='''
static struct dc dcs[MAXDC],dc_saved[MAXDC][DC_SAVE_DEPTH];
static u8 dc_saved_count[MAXDC];
static struct {int known,gc;} gcs[MAXDC];
#define GS(d) (&gcs[((d)->hdc-HDC_BASE)>>1])
static int nocache;
#define GR_ROOT_WINDOW_ID 1
#define R2_COPYPEN 13
#define OPAQUE 2
int GrNewGC(void){return 9;}
void gdi_map_init(struct dc*d){d->mapmode=1;}
void GrDestroyGC(int g){(void)g;}
u16 bitmap_savedc(u16 h){(void)h;return 0;}
u16 bitmap_restoredc(u16 h,i16 l){(void)h;(void)l;return 0;}
u16 bitmap_rop2(u16 h,u16 m){(void)h;(void)m;return 0;}
u8 host_mem[0x110000];
u8 *host_ptr(u16 s,u16 o,u16 n){assert((u32)o+n<=65536);return host_mem+LIN(s,o);}
void fcopy_in(void*d,u16 s,u16 o,u16 n){memcpy(d,host_ptr(s,o,n),n);}
void fzero(u16 s,u16 o,u16 n){memset(host_ptr(s,o,n),0,n);}
void gdi_text_size(const char*s,int n,GR_SIZE*w,GR_SIZE*h,GR_SIZE*b){(void)s;*w=6*n;*h=13;*b=11;}
struct text_justify *bitmap_justification(u16 h){(void)h;return 0;}
#define MAXOBJ 1
#define OBJ_BRUSH 2
#define BS_PATTERN 3
struct gobj {int used,type,style,width;} object={1,0,0,0},objs[1];static struct{int used;}bmps[1];
struct gobj*obj_get(u16 h){return h==0x400?&object:0;}
int clipboard_owns_gdi(u16 h){(void)h;return 0;}
int bitmap_deletedc(u16 h){(void)h;return -1;}
int ic_handle(u16 h,int del){(void)h;(void)del;return -1;}
int bitmap_delete(u16 h){(void)h;return -1;}
int bitmap_object_used(u16 h){(void)h;return 0;}
int palette_valid(u16 h){return h==0xe00||h==0x31e;}
u16 bitmap_object(u16 dc,u16 type,u16 h){(void)dc;(void)type;(void)h;return 0;}
int palette_delete(u16 h){return h==0xe00;}
#define vlog(...) ((void)0)
#define wlog(...) ((void)0)
'''
j=(root/'src/justify.c').read_text()
code+=j[j.index('int justify_step('):j.index('u32 g_SetTextJustification(')]
code+=''.join(func(n) for n in ('dc_get','dc_create','dc_create_owned','dc_guest_span','dc_text_measure','g_GetTextExtent','saved_object','g_SaveDC','g_RestoreDC','g_GetROP2','dc_release','dc_finish_paint','dc_destroy_owned','g_DeleteDC','g_DeleteObject','u_SelectPalette','u_RealizePalette'))
u=(root/'src/user.c').read_text()
code+=u[u.index('static u16 window_dc('):u.index('static int find_class(',u.index('static u16 window_dc('))]
code+=u[u.index('u32 u_GetDC('):u.index('/* GetSysColor(',u.index('u32 u_ReleaseDC('))]
code+='''
static u32 extent(u16 h){
 wr16(0x1000,0,3);wr16(0x1000,2,40);wr16(0x1000,4,0x1000);wr16(0x1000,6,h);
 memcpy(host_ptr(0x1000,40,3),"A A",3);return g_GetTextExtent(0x1000,0);
}
static u32 extent_n(u16 h,u16 n,u16 off){
 wr16(0x1000,0,n);wr16(0x1000,2,off);wr16(0x1000,4,0x1000);wr16(0x1000,6,h);
 return g_GetTextExtent(0x1000,0);
}
static u32 release_common(u16 h,u16 win){wr16(0x1000,0,h);wr16(0x1000,2,win);return u_ReleaseDC(0x1000,0);}
static u16 get(u16 win){wr16(0x1000,0,win);return u_GetDC(0x1000,0);}
static u16 paint(u16 win){wr16(0x1000,0,100);wr16(0x1000,2,0x1000);wr16(0x1000,4,win);return u_BeginPaint(0x1000,0);}
static u16 end(u16 win){wr16(0x1000,0,100);wr16(0x1000,2,0x1000);wr16(0x1000,4,win);return u_EndPaint(0x1000,0);}
static u32 save(u16 h){wr16(0x1000,0,h);return g_SaveDC(0x1000,0);}
static u32 restore(u16 h,i16 l){wr16(0x1000,0,l);wr16(0x1000,2,h);return g_RestoreDC(0x1000,0);}
int main(void){
 struct dc old;int i;
 dcs[0].used=1;dcs[0].palette=0xe00;dcs[0].hdc=HDC_BASE;dcs[0].gc=99;dcs[0].pen=0x400;dcs[0].rop2=13;
 dcs[0].brush=0x401;dcs[0].font=0x402;dcs[0].brushx=-3;dcs[0].curx=55;dcs[0].bkcolor=0x123456;
 wr16(0x1000,0,0);wr16(0x1000,2,0x31e);wr16(0x1000,4,HDC_BASE);assert(u_SelectPalette(0x1000,0)==0xe00);
 wr16(0x1000,2,0xe00);assert(u_SelectPalette(0x1000,0)==0x31e);
 wr16(0x1000,2,0xdead);assert(!u_SelectPalette(0x1000,0)&&dcs[0].palette==0xe00);
 wr16(0x1000,0,HDC_BASE);assert(!u_RealizePalette(0x1000,0));
 old=dcs[0];assert(save(HDC_BASE)==1);
 wr16(0x1000,0,0xe00);assert(!g_DeleteObject(0x1000,0));dcs[0].palette=0x31e;assert(!g_DeleteObject(0x1000,0));
 dcs[0].pen=0x403;dcs[0].brushx=72;dcs[0].rop2=7;dcs[0].textcolor=333;assert(save(HDC_BASE)==2);
 wr16(0x1000,0,0x400);assert(!g_DeleteObject(0x1000,0));
 assert(saved_object(0x400));assert(!restore(HDC_BASE,0)&&!restore(HDC_BASE,-3)&&!restore(HDC_BASE,3));
 gcs[0].known=255;assert(restore(HDC_BASE,-2));assert(!memcmp(&old,&dcs[0],sizeof old));assert(!gcs[0].known);
 assert(!restore(HDC_BASE,-1));
 for(i=0;i<4;i++)assert(save(HDC_BASE)==(u32)i+1);assert(!save(HDC_BASE));
 assert(restore(HDC_BASE,2));assert(dc_saved_count[0]==1);
 dc_release(HDC_BASE);assert(!dc_saved_count[0]&&!saved_object(0x400));
 dcs[0].used=1;assert(!restore(HDC_BASE,-1));dcs[0].pen=0;
 wr16(0x1000,0,0x400);assert(g_DeleteObject(0x1000,0));assert(!object.used);
 object.used=1;object.type=OBJ_BRUSH;object.style=BS_PATTERN;object.width=0;bmps[0].used=1;
 dcs[0].brush=0x400;wr16(0x1000,0,0x400);assert(!g_DeleteObject(0x1000,0)&&bmps[0].used);
 dcs[0].brush=0;assert(g_DeleteObject(0x1000,0)&&!bmps[0].used);
 assert(!save(HDC_BASE+1));assert(!save(0xffff));assert(!restore(0xffff,-1));
 {u16 dc;struct wnd win={.client=12};memset(dcs,0,sizeof(dcs));
  dc=dc_create(0,0);assert(dc==HDC_BASE);dcs[0].justify.whole=2;dcs[0].justify.count=1;
  assert(extent(dc)==0x000d0014ul&&release_common(dc,0));assert(!dc_get(dc)&&!save(dc));
  assert(extent(dc)==0x000d0014ul&&extent(dc)==0x000d0014ul);
  {int k;struct text_justify *j=&dcs[0].justify;
   for(k=0;k<257;k++)wr8(0x1000,64+k,(k&3)==2?' ':'A');
   j->whole=0;j->count=64;j->rem=37;j->error=32;
   assert(extent_n(dc,257,64)==0x000d062bul&&extent_n(dc,257,64)==0x000d062bul&&j->error==32);
   j->whole=-1;j->rem=27;
   assert(extent_n(dc,257,64)==0x000d05e1ul&&j->error==32);
   j->count=0;
   assert(extent_n(dc,128,64)==0x000d0300ul&&extent_n(dc,129,64)==0x000d0306ul);
   assert(!extent_n(dc,257,65500u)); /* full requested span, not the first chunk */
   memset(host_ptr(0x1000,64,6000),'A',6000);assert(!extent_n(dc,6000,64));
  }
  assert(!extent(dc+1)&&!extent(dc+2)&&!extent(0xc00)&&!release_common(dc,0));
  assert(dc_create(&win,0)==dc&&!dcs[0].screen_measure&&extent(dc)==0x000d0012ul);
  assert(release_common(dc,0x100)&&!dc_get(dc)&&!extent(dc));
  assert(dc_create(0,1)==dc&&!release_common(dc,0));dc_release(dc);assert(!extent(dc));
 }
 /* Same class does not imply same DC; release and paint retain private
    mapping, color and object attributes. The common DC still resets. */
 {u16 a=get(0x100),b,c;struct dc *da=dc_get(a);assert(a&&da&&da->owned);
  da->mapmode=8;da->vx=11;da->vy=23;da->textcolor=0x1e140a;
  da->pen=0x400;assert(save(a)==1&&release_common(a,0x100));
  assert(get(0x100)==a&&dc_get(a)->mapmode==8&&dc_get(a)->textcolor==0x1e140a);
  assert(!release_common(a,0x102));
  wr16(0x1000,0,a);assert(!g_DeleteDC(0x1000,0)&&dc_get(a));
  b=get(0x102);assert(b&&b!=a&&dc_get(b)->mapmode==1);assert(release_common(b,0x102));
  c=get(0x104);assert(c&&c!=a&&c!=b&&!dc_get(c)->owned);
  dc_get(c)->mapmode=8;assert(release_common(c,0x104)&&!dc_get(c));
  c=get(0x104);assert(dc_get(c)->mapmode==1&&release_common(c,0x104));
  assert(paint(0x100)==a&&da->paint&&da->mapmode==8);
  assert(get(0x100)==a&&release_common(a,0x100)&&da->paint);
  assert(!end(0x102)&&da->paint);
  da->mapmode=4;assert(restore(a,-1)&&da->mapmode==8&&da->paint);
  assert(save(a)==1);da->textcolor=0;
  assert(end(0x100)&&dc_get(a)==da&&!da->paint);
  assert(restore(a,-1)&&!da->paint&&da->textcolor==0x1e140a);
  assert(!end(0x100));assert(dc_get(b)->mapmode==1);
  dc_destroy_owned(&wins[0]);assert(!dc_get(a)&&dc_get(b)&&!dc_saved_count[(a-HDC_BASE)>>1]&&!saved_object(0x400));
  dc_destroy_owned(&wins[1]);assert(!dc_get(b));
  a=get(0x100);wins[0].invalid=wins[0].erase=1;erase_destroy=1;
  assert(!paint(0x100)&&!dc_get(a));erase_destroy=0;wins[0].hwnd=0x100;
  for(i=0;i<3*MAXDC;i++){a=get(0x100);assert(a&&dc_get(a)->mapmode==1&&dc_get(a)->textcolor==0);
      assert(release_common(a,0x100));dc_destroy_owned(&wins[0]);assert(!dc_get(a));}
 }
 puts("CS_OWNDC client mapping/color/selection persistence, distinct windows, paint lifecycle, saved state and teardown passed");
 puts("DC save/restore full state, object lifetime, limits and handle reuse passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=pathlib.Path(td);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Wno-misleading-indentation','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
