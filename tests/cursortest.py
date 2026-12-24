#!/usr/bin/env python3
"""Exercise actual cursor loading with bounded synthetic Win16 resources."""
import os
import re
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
source = (root / 'src/cursor.c').read_text().split('/* ---------------------------------------------------------------- accelerators */')[0]
source = source.replace('#include "wapi.h"', '').replace('#include "dib.h"', '')
dib_header=(root/'src/dib.h').read_text().split('#include "w16.h"',1)[1].rsplit('#endif',1)[0]
dib_source=(root/'src/dib.c').read_text().replace('#include "dib.h"','')
gdi=(root/'src/gdi.c').read_text();icon_source=gdi[gdi.index('static int draw_icon_gc('):gdi.index('/* ---------------------------------------------------------------- text extents')]
user=(root/'src/user.c').read_text()
icon_objects=user[user.index('/* Resource images share'):user.index('/* GetDC(hWnd)')]
start=user.index('static u8 *load_icon(const char *name,');end=user.index('{',start);level=1;end+=1
while level:
    level+=(user[end]=='{')-(user[end]=='}');end+=1
icon_loader=user[start:end]
kernel=(root/'src/kernel.c').read_text()
resource_table=kernel[kernel.index('struct resource_ref {'):kernel.index('/* FindResource(hInstance')]
resource_view=kernel[kernel.index('int resource_view('):kernel.index('/* GlobalLock(hMem)')]
drag_types=re.search(r'struct drag_cursor \{.*?\};',(root/'src/wapi.h').read_text(),re.S)[0]
setup = r'''
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8;
typedef uint16_t u16, GR_BITMAP;
typedef int16_t i16;
typedef uint32_t u32;
typedef unsigned GR_CURSOR_ID, GR_WINDOW_ID;
#define GR_RGB(r,g,b) (((unsigned)(r)<<16)|((unsigned)(g)<<8)|(b))
#define HCURSOR_BASE 0x500
#define MAXWIN 2
#define RT_CURSOR 1
#define RT_GROUP_CURSOR 12
#define RT_GROUP_ICON 14
#define RT_ICON 3
#define HICON 0x0590
static struct {u16 dgroup;} app_module={1},*w16_mod=&app_module;
static u8 icon_resource[744];static u16 icon_resource_len;
static int icon_missing;
static u16 args[9];
#define AW(n) args[(n)/2]
static u8 guest_resource[4096];static u16 guest_length,guest_locks;
static u32 global_size(u16 h){return h==0xf000?guest_length:0;}
static int global_pointer(u16 h,u32 *p){if(h!=0xf000)return 0;guest_locks++;*p=2UL<<16;return 1;}
static u32 global_unlock(u16 h){if(h==0xf000){assert(guest_locks);guest_locks--;}return 0;}
static void fcopy_in(void *p,u16 seg,u16 off,u16 n){assert((seg==2||seg==3)&&(unsigned)off+n<=guest_length);memcpy(p,guest_resource+off,n);}
static int native_cursor_image;
/* Rendering doubles retain DIB pixels; globaltest exercises real native storage. */
static struct {u8 *data;u16 len;int shared;} image_test[16];
static int image_slot(u16 h){unsigned i=(unsigned)(h-0xe000)/2;return h>=0xe000&&!(h&1)&&i<16&&image_test[i].data?(int)i:-1;}
static const u8 *test_image_data(u16 h,u16 *len){int i=image_slot(h);if(i<0)return NULL;*len=image_test[i].len;return image_test[i].data;}
static int global_image(u16 h,int set){(void)set;return (native_cursor_image&&h==0xf000)||image_slot(h)>=0;}
static u16 image_from_dib(u16 h,const u8 *p,u16 len){int i;if(h)return 0;for(i=0;i<16&&image_test[i].data;i++);if(i==16)return 0;image_test[i].data=malloc(len);assert(image_test[i].data);memcpy(image_test[i].data,p,len);image_test[i].len=len;image_test[i].shared=0;return 0xe000+2*i;}
static u16 image_copy(u16 h){int i=image_slot(h);return i<0?0:image_from_dib(0,image_test[i].data,image_test[i].len);}
static u16 image_destroy(u16 h){int i=image_slot(h);if(i<0||image_test[i].shared)return 0;free(image_test[i].data);image_test[i].data=NULL;return 1;}
static int global_shared_image(u16 h,int take){int i=image_slot(h);if(i<0)return 0;if(take){image_test[i].shared=1;return 1;}image_test[i].shared=0;return image_destroy(h);}
static u8 *image_snapshot(u16 h,u16 *len){u8*p;int i=image_slot(h);if(i>=0){*len=image_test[i].len;p=malloc(*len);memcpy(p,image_test[i].data,*len);return p;}if(!native_cursor_image||h!=0xf000)return NULL;*len=176;p=malloc(*len);memcpy(p,icon_resource,*len);return p;}
static u16 rd16(u16 seg,u16 off){u8 p[2];fcopy_in(p,seg,off,2);return p[0]|((u16)p[1]<<8);}
static int destroyed_cursors;
static u16 bound_cursor;
static int cursor_class_uses(u16 h){return h==bound_cursor;}
u32 u_DestroyCursor(u16 s,u16 a){(void)s;(void)a;return image_destroy(AW(0));}
static GR_BITMAP cursor_bits, cursor_mask;
static int cursor_hotx,cursor_hoty;

static void GrDestroyCursor(unsigned id){assert(id);destroyed_cursors++;}
static struct { int used, ctl; unsigned frame, client; } wins[MAXWIN];
static int new_calls, fail_new, short_data, missing, resource_reads, group_reads,bad_hot,bad_header,odd_height;
static unsigned last_cursor;
static const char *guest_name;
static void wlog(const char *s, ...) { (void)s; }
static void vlog(const char *s, ...) { (void)s; }
static void res_name(u16 off,u16 seg,char *name,u16 *id) {
    if(seg) { strcpy(name, guest_name); *id=0; }
    else { *name=0; *id=off; }
}
static u8 *res_load(u16 type,const char *name,u16 id,u16 *len) {
    u8 *p;
    if(missing) return NULL;
    if(type==RT_GROUP_ICON){
        if(icon_missing)return NULL;
        *len=20;p=calloc(1,20);p[2]=1;p[4]=1;p[6]=32;p[7]=32;p[10]=1;p[12]=icon_resource[14];p[14]=icon_resource_len;p[15]=icon_resource_len>>8;p[18]=9;return p;
    }
    if(type==RT_ICON){assert(id==9);*len=icon_resource_len;p=malloc(*len);memcpy(p,icon_resource,*len);return p;}
    if(type==RT_GROUP_CURSOR) {
        group_reads++; *len=20; p=calloc(1,*len);
        /* Named aliases and distinct group ordinals can identify one image. */
        p[18]=name ? 6 : id==106 ? 6 : id;
    } else {
        assert(type==RT_CURSOR); resource_reads++;
        *len=short_data ? 2 : 180; p=calloc(1,*len);
        if(!short_data) {p[4]=bad_header?108:40;p[8]=16;p[12]=odd_height?31:32;p[16]=1;p[18]=1;p[0]=bad_hot?16:0;p[48]=p[49]=p[50]=255;}
    }
    return p;
}
static unsigned GrNewCursor(int w,int h,int hx,int hy,unsigned fg,unsigned bg,
                            const GR_BITMAP *f,const GR_BITMAP *b) {
    (void)fg;(void)bg;cursor_hotx=hx;cursor_hoty=hy;cursor_bits=f[0];cursor_mask=b[0];
    assert((w==16&&h==16)||(w==1&&h==1)); new_calls++;
    return fail_new ? 0 : 100+new_calls;
}
static void GrSetWindowCursor(unsigned window,unsigned cursor) { (void)window;last_cursor=cursor; }
'''
render = r'''
typedef unsigned GR_SIZE;
#define MAXDC 2
#define GR_MODE_COPY 0
#define GR_MODE_XOR 1
struct gcstate {unsigned gc;};
static struct gcstate gcs[MAXDC+1];
static unsigned draw_calls,screen[32*32],gc_mode[3],gc_fg[3];
static int clip_l[3]={0,0,0},clip_r[3]={32,32,32},copy_fail,gc_copies,gc_destroys,map_bad,map_x,map_y;
struct dc {unsigned wid,gc;};static struct dc display_dc={1,1};
static struct dc *dc_get(u16 h){return h==0x200?&display_dc:NULL;}
static int gdi_map_point(struct dc*d,int*x,int*y){(void)d;*x+=map_x;*y+=map_y;return !map_bad;}
static unsigned GrCopyGC(unsigned gc){gc_copies++;if(copy_fail)return 0;gc_mode[2]=gc_mode[gc];gc_fg[2]=gc_fg[gc];clip_l[2]=clip_l[gc];clip_r[2]=clip_r[gc];return 2;}
static void GrDestroyGC(unsigned gc){assert(gc==2);gc_destroys++;}
static void gs_usebg(struct gcstate*g,int use){(void)g;assert(!use);}
static void gs_mode(struct gcstate*g,int mode){gc_mode[g->gc]=mode;}
static void gs_fg(struct gcstate*g,unsigned c){gc_fg[g->gc]=c;}
static void GrBitmap(unsigned wid,unsigned gc,int x,int y,unsigned w,unsigned h,const GR_BITMAP *bits){
 unsigned i,j;(void)wid;draw_calls++;
 for(j=0;j<h;j++)for(i=0;i<w;i++)if(x+(int)i>=clip_l[gc]&&x+(int)i<clip_r[gc]&&y+(int)j>=0&&y+(int)j<32&&bits[j*((w+15)/16)+(i>>4)]&(0x8000u>>(i&15))){
  unsigned *pixel=&screen[(y+j)*32+x+i];if(gc_mode[gc]==GR_MODE_COPY)*pixel=gc_fg[gc];else{assert(gc_mode[gc]==GR_MODE_XOR);*pixel^=gc_fg[gc];}}
}
'''
checks = r'''
static u16 load(u16 instance,u16 id,const char *name) {
    args[0]=id; args[1]=name ? 1 : 0; args[2]=instance; guest_name=name;
    return u_LoadCursor(0,0);
}
static void reset(void) {
    memset(cursors,0,sizeof(cursors)); memset(cur_std,0,sizeof(cur_std));
    new_calls=fail_new=short_data=missing=resource_reads=group_reads=bad_hot=bad_header=odd_height=0;
}
int main(void) {
    u16 arrow, wait, cross, handles[4], count, h;
    int i,j;
    reset();
    arrow=load(0,0x7f00,0); wait=load(0,0x7f02,0); cross=load(0,0x7f03,0);
    assert(arrow&&wait&&cross&&new_calls==2);
    for(i=0;i<4;i++) { handles[i]=load(1,6+i,0); assert(handles[i]); }
    assert(new_calls==6&&resource_reads==4);
    for(j=0;j<500;j++) {
        for(i=0;i<4;i++) assert(load(1,6+i,0)==handles[i]);
        assert(load(0,0x7f00,0)==arrow&&load(0,0x7f02,0)==wait&&load(0,0x7f03,0)==cross);
    }
    assert(load(1,106,0)==handles[0]);
    assert(load(1,0,"alias")==handles[0]);
    assert(new_calls==6&&resource_reads==4);
    cursor_census(&count); assert(count==6);
    wins[0].used=1; wins[0].frame=1; wins[0].client=2;
    args[0]=handles[2]; u_SetCursor(0,0); assert(last_cursor==cur_id(handles[2])&&last_cursor);
    h=load(1,10,0); assert(h&&h!=arrow&&new_calls==7);
    /* A full handle table must not leak either a resource or standard cursor. */
    assert(load(1,11,0)==arrow&&new_calls==7);
    assert(load(1,6,0)==handles[0]);
    reset();
    for(i=1;i<=MAXCUR;i++) assert(load(1,i,0));
    assert(!load(0,0x7f02,0)&&new_calls==MAXCUR);
    reset();
    arrow=load(0,0x7f00,0); short_data=1;
    assert(load(1,6,0)==arrow&&!new_calls); short_data=0;
    missing=1; assert(load(1,6,0)==arrow&&!new_calls); missing=0;
    fail_new=1; assert(load(1,6,0)==arrow); fail_new=0;
    h=load(1,6,0); assert(h&&h!=arrow&&new_calls==2);
    assert(load(1,6,0)==h&&new_calls==2);
    cursor_census(&count); assert(count==1);
    reset(); fail_new=1; assert(!load(0,0x7f02,0)); fail_new=0;
    assert(load(0,0x7f02,0)&&new_calls==2); cursor_census(&count); assert(count==1);
    reset(); arrow=load(0,0x7f00,0);bad_hot=1;assert(load(1,6,0)==arrow&&!new_calls);
    bad_hot=0;bad_header=1;assert(load(1,6,0)==arrow&&!new_calls);
    bad_header=0;odd_height=1;assert(load(1,6,0)==arrow&&!new_calls);
    /* Both resource DIB headers and supported depths use the same real draw
     * path. Transparent AND pixels have zero XOR, retaining their backdrop. */
    {u8 icon[160];unsigned header,depth,pal,entry,pixels,length,j;struct dib_info info;struct dib_memory memory;u32 mask;
     for(header=12;header<=40;header+=28)for(depth=1;depth<=4;depth+=3){
      memset(icon,0,sizeof(icon));entry=header==12?3:4;pal=1u<<depth;pixels=header+pal*entry;length=pixels+16;
      icon[0]=header;icon[4]=2;
      if(header==12){icon[6]=4;icon[8]=1;icon[10]=depth;}
      else {icon[8]=4;icon[12]=1;icon[14]=depth;}
      if(depth==1)icon[header+entry]=icon[header+entry+1]=icon[header+entry+2]=255;
      else icon[header+entry+1]=255;
      icon[pixels+4]=depth==1?0x80:0x10;icon[pixels+12]=0x40;
      memory.data=icon;memory.length=length;
      assert(dib_icon_open(&info,dib_read_memory,&memory,length,&mask)&&info.width==2&&info.height==2&&mask==pixels+8);
      for(j=0;j<32*32;j++)screen[j]=0xff0000;
      draw_calls=0;assert(!gdi_draw_icon(1,0,0,icon,length)&&draw_calls==3);
      assert(screen[0]==(depth==1?0xffffff:0xff00)&&screen[1]==0xff0000&&screen[32]==0&&screen[33]==0);
      draw_calls=0;assert(gdi_draw_icon(1,0,0,icon,length-1)==-1&&!draw_calls);
      if(header==40){
       icon[14]=32;assert(gdi_draw_icon(1,0,0,icon,length)==-1&&!draw_calls);icon[14]=depth;
       icon[6]=1;assert(gdi_draw_icon(1,0,0,icon,length)==-1&&!draw_calls);icon[6]=0;
       icon[8]=5;assert(gdi_draw_icon(1,0,0,icon,length)==-1&&!draw_calls);icon[8]=4;
      }
     }
     /* A wide 4-bpp XOR plane has a different stride from its 1-bpp mask. */
     memset(icon,0,sizeof(icon));icon[0]=40;icon[4]=32;icon[8]=4;icon[12]=1;icon[14]=4;
     memory.data=icon;memory.length=144;
     assert(dib_icon_open(&info,dib_read_memory,&memory,144,&mask)&&info.stride==16&&mask==136);
     assert(!dib_open(&info,dib_read_memory,&memory,144)); /* not four full XOR rows */
     draw_calls=0;assert(!gdi_draw_icon(1,0,0,icon,144)&&draw_calls==2);
     /* Reject an undeclared palette index atomically, before any request. */
     memset(icon,0,sizeof(icon));icon[0]=40;icon[4]=2;icon[8]=4;icon[12]=1;icon[14]=4;icon[32]=1;icon[44]=0xf0;
     draw_calls=0;assert(gdi_draw_icon(1,0,0,icon,60)==-1&&!draw_calls);
    }
    /* Real resource LoadIcon -> independently owned CopyIcon -> clipped
     * DrawIcon -> DestroyIcon, with all four AND/XOR combinations. */
    {u16 shared,owned,copies[7],len;unsigned j,px=48,mask=176;const u8 *image;
     memset(icon_resource,0,sizeof(icon_resource));icon_resource_len=304;
     icon_resource[0]=40;icon_resource[4]=32;icon_resource[8]=64;icon_resource[12]=1;icon_resource[14]=1;
     icon_resource[44]=icon_resource[45]=icon_resource[46]=255;
     icon_resource[px+31*4]=0x50;icon_resource[mask+31*4]=0x30;
     args[0]=10;args[1]=0;args[2]=1;shared=u_LoadIcon(0,0);assert(shared&&shared!=HICON);
     args[0]=11;assert(u_LoadIcon(0,0)==shared); /* different groups, same leaf image */
     args[0]=shared;args[1]=1;owned=u_CopyIcon(0,0);assert(owned&&owned!=shared);
     image=test_image_data(owned,&len);assert(image&&len==304&&image!=test_image_data(shared,&len));
     for(j=0;j<32*32;j++)screen[j]=0x123456;
     args[0]=owned;args[1]=0;args[2]=0;args[3]=0x200;gc_mode[1]=7;gc_fg[1]=0x010203;clip_l[1]=1;
     assert(u_DrawIcon(0,0));
     assert(screen[0]==0x123456&&screen[1]==0xffffff&&screen[2]==0x123456&&screen[3]==0xedcba9);
     assert(gc_mode[1]==7&&gc_fg[1]==0x010203&&clip_l[1]==1&&gc_copies==gc_destroys);
     clip_l[1]=0;assert(u_DrawIcon(0,0)&&screen[0]==0); /* opaque black */
     copy_fail=1;draw_calls=0;assert(!u_DrawIcon(0,0)&&!draw_calls);copy_fail=0;
     map_bad=1;assert(!u_DrawIcon(0,0));map_bad=0;
     args[3]=999;assert(!u_DrawIcon(0,0));args[3]=0x200;
     args[0]=shared;assert(!u_DestroyIcon(0,0)&&test_image_data(shared,&len));
     args[0]=owned;assert(u_DestroyIcon(0,0)&&!test_image_data(owned,&len)&&!u_DrawIcon(0,0));
     for(j=0;j<7;j++){args[0]=shared;args[1]=1;copies[j]=u_CopyIcon(0,0);assert(copies[j]);}
     args[0]=shared;{u16 extra=u_CopyIcon(0,0);assert(extra);args[0]=extra;assert(u_DestroyIcon(0,0));}
     for(j=0;j<7;j++){args[0]=copies[j];assert(u_DestroyIcon(0,0));}
     icon_missing=1;args[0]=10;args[1]=0;args[2]=1;assert(!u_LoadIcon(0,0));icon_missing=0;
     assert(!u_LoadIcon(0,0xffff)&&!u_CopyIcon(0,0xffff)&&!u_DestroyIcon(0,0xffff)&&!u_DrawIcon(0,0xffff));
     icon_shutdown();assert(!test_image_data(shared,&len));
     /* The stock 32x32 four-colour-bit resource format, including a coloured
      * XOR pixel on an AND-one backdrop, follows the same public API path. */
     memset(icon_resource,0,sizeof(icon_resource));icon_resource_len=744;
     icon_resource[0]=40;icon_resource[4]=32;icon_resource[8]=64;icon_resource[12]=1;icon_resource[14]=4;
     icon_resource[44]=255;icon_resource[100]=icon_resource[101]=icon_resource[102]=255;
     icon_resource[104+31*16]=0x1f;icon_resource[105+31*16]=0x01;icon_resource[616+31*4]=0x70;
     args[0]=10;args[1]=0;args[2]=1;shared=u_LoadIcon(0,0);assert(shared);
     args[0]=shared;args[1]=1;owned=u_CopyIcon(0,0);assert(owned);
     for(j=0;j<32*32;j++)screen[j]=0x123456;
     args[0]=owned;args[1]=0;args[2]=0;args[3]=0x200;assert(u_DrawIcon(0,0));
     assert(screen[0]==0xff&&screen[1]==0xedcba9&&screen[2]==0x123456&&screen[3]==0x1234a9);
     args[0]=owned;assert(u_DestroyIcon(0,0));icon_shutdown();
     args[0]=0x7f00;args[1]=0;args[2]=0;assert(!u_LoadIcon(0,0)); /* no fake predefined token */
    }
    /* Actual global/resource view and bounded Win3 group selection. */
    {u16 len,seg;
     guest_length=48;memset(guest_resource,0,48);
     guest_resource[2]=1;guest_resource[4]=3;
     guest_resource[6]=16;guest_resource[7]=16;guest_resource[12]=4;guest_resource[18]=7;
     guest_resource[20]=32;guest_resource[21]=32;guest_resource[26]=1;guest_resource[32]=8;
     guest_resource[34]=32;guest_resource[35]=32;guest_resource[40]=4;guest_resource[46]=9;
     args[0]=3;args[1]=0;args[2]=0xf000;assert(u_GetIconId(0,0)==9&&!guest_locks);
     guest_length=47;assert(!u_GetIconId(0,0)&&!guest_locks);guest_length=48;
     guest_resource[2]=2;assert(!u_GetIconId(0,0)&&!guest_locks);guest_resource[2]=1;
     args[0]=1;assert(!u_GetIconId(0,0)&&!guest_locks);args[0]=3;
     args[1]=1;assert(!u_GetIconId(0,0)&&!guest_locks);args[1]=0;
     args[2]=999;assert(!u_GetIconId(0,0));
     struct resource_ref test_r;memset(&test_r,0,sizeof(test_r));test_r.seg=3;test_r.len=48;test_r.refs=1;rsrc=&test_r;
     args[2]=3;assert(u_GetIconId(0,0)==9&&!guest_locks);
     /* The exact resource length, rather than rounded allocation, bounds it. */
     rsrc->len=47;assert(!u_GetIconId(0,0));rsrc->len=48;
     assert(!resource_view(999,&seg,&len));rsrc=0;
     assert(!u_GetIconId(0,0xffff));
     icon_shutdown();
    }
    {struct drag_cursor state;u16 old=cur_hcur;int count=cur_show,freed=destroyed_cursors;
     assert(cursor_drag_start(&state,arrow));cursor_drag_choose(&state,1);cursor_drag_choose(&state,0);cursor_drag_end(&state);
     assert(cur_hcur==old&&cur_show==count&&destroyed_cursors==freed+1);
     fail_new=1;assert(!cursor_drag_start(&state,arrow)&&cur_show==count);fail_new=0;
     memset(icon_resource,0,sizeof(icon_resource));icon_resource[0]=40;icon_resource[4]=16;icon_resource[8]=32;icon_resource[12]=1;icon_resource[14]=1;
     icon_resource[44]=icon_resource[45]=icon_resource[46]=255;
     guest_length=32;memset(guest_resource,0,32);guest_resource[0]=4;guest_resource[2]=5;native_cursor_image=1;
     assert(cursor_drag_start(&state,0xf000)&&!guest_locks);cursor_drag_choose(&state,1);cursor_drag_end(&state);
     assert(cur_hcur==old&&cur_show==count&&!guest_locks);
     /* Do not silently turn unsupported XOR-only native cursor pixels black. */
     icon_resource[48+15*4]=0x80;icon_resource[112+15*4]=0x80;
     assert(!cursor_drag_start(&state,0xf000)&&!guest_locks);native_cursor_image=0;
    }
    {u16 owned;int before,freed=destroyed_cursors;
     reset();cur_show=0;cur_hcur=0;cur_shown=(GR_CURSOR_ID)-1;
     guest_length=256;memset(guest_resource,0xff,128);memset(guest_resource+128,0,128);
     guest_resource[0]=0x77;guest_resource[128]=0x80; /* opaque white x0, opaque black x4 */
     args[0]=128;args[1]=2;args[2]=0;args[3]=2;args[4]=args[5]=32;
     args[6]=5;args[7]=7;args[8]=1;before=new_calls;
     owned=u_CreateCursor(0,0);assert(owned&&new_calls==before+1);
     assert(cursor_bits==0x8000&&cursor_mask==0xa000&&cursor_hotx==3&&cursor_hoty==2);
     args[0]=owned;u_SetCursor(0,0);assert(!u_DestroyCursorHandle(0,0)); /* selected */
     args[0]=0;assert(u_SetCursor(0,0)==owned);
     args[0]=owned;bound_cursor=owned;assert(!u_DestroyCursorHandle(0,0));
     bound_cursor=0;assert(u_DestroyCursorHandle(0,0)&&destroyed_cursors==freed+1);
     assert(!u_DestroyCursorHandle(0,0)); /* released */
     args[0]=128;guest_resource[128]=0xc0;before=new_calls;
     assert(!u_CreateCursor(0,0)&&new_calls==before); /* a true inverting pixel */
     guest_resource[128]=0x80;args[2]=0xfffd;assert(!u_CreateCursor(0,0)&&new_calls==before);
     args[2]=0;args[7]=32;assert(!u_CreateCursor(0,0)&&new_calls==before);
     args[7]=7;args[8]=2;assert(!u_CreateCursor(0,0)&&new_calls==before);
     args[8]=1;assert(!u_CreateCursor(0,0xffef)&&new_calls==before);
     fail_new=1;assert(!u_CreateCursor(0,0));fail_new=0;
     assert(u_CreateCursor(0,0)==owned); /* server allocation failure did not leak a slot */
     args[0]=owned;assert(u_DestroyCursorHandle(0,0));
    }
    puts("Shared icon/cursor DIB decoding, masked drawing, cursor reuse and failure checks passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    c=pathlib.Path(tmp)/'cursor.c'; exe=pathlib.Path(tmp)/'cursor'
    c.write_text(setup+drag_types+"\n"+resource_table+resource_view+dib_header+dib_source+source+icon_objects+icon_loader+render+icon_source+checks)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Wno-unused-parameter',
                    '-fsanitize=address,undefined','-fno-pie','-no-pie',str(c),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
