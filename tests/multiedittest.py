#!/usr/bin/env python3
"""Exercise real multiline editing against a bounded task-local heap double."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
pre = r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int GR_SIZE;
typedef unsigned GR_COLOR,GR_WINDOW_ID,GR_GC_ID;
struct multi_edit;
struct wnd{u16 hwnd,parent,hinst,id;u32 style;int w,h,visible;GR_WINDOW_ID frame;struct multi_edit*multiedit;int ctl;};
#define GR_RGB(r,g,b) ((u32)(r)*65536ul+(u32)(g)*256ul+(b))
#define GR_TFASCII 1
#define GR_TFTOP 2
#define CTL_EDIT 1
#define WS_BORDER 0x00800000ul
#define WS_HSCROLL 0x00100000ul
#define WS_VSCROLL 0x00200000ul
#define WM_COMMAND 0x111
#define WM_KEYDOWN 0x100
#define WM_CHAR 0x102
#define MWKMOD_SHIFT 1
int font_h=13;
GR_GC_ID gdi_gc;
static unsigned fills,painted,changes;
static struct ne_module mod;
static struct wnd owner,first,second;
static unsigned char task[4096],in[1024];
struct rec{u16 off,cap;int used;};
static struct rec allocs[64];
static unsigned count,next=128;
u8 *host_ptr(u16 s,u16 o,u16 n){
 if(s==mod.dgroup){
  unsigned j;
  for(j=0;j<count;++j)if(allocs[j].used && o>=allocs[j].off &&
        (u32)o+n<=(u32)allocs[j].off+allocs[j].cap)return task+o;
  assert(!"Access outside an allocated local buffer");
 }
 assert(s==0x4000 && (u32)o+n<=sizeof(in));return in+o;
}
void fcopy_in(void*d,u16 s,u16 o,u16 n){memcpy(d,host_ptr(s,o,n),n);}
void fcopy_out(u16 s,u16 o,const void*d,u16 n){memcpy(host_ptr(s,o,n),d,n);}
struct ne_module *task_instance_module(u16 i){return i==mod.dgroup?&mod:0;}
u16 local_alloc_for(struct ne_module*m,u16 n,u16 flags){
 u16 o=next;assert(m==&mod && n>0);
 if(next+n>sizeof(task)||count==64)return 0;
 next+=n;allocs[count++]=(struct rec){o,n,1};
 if(flags&0x40)memset(task+o,0,n);
 return o;
}
u16 local_resize_for(struct ne_module*m,u16 h,u16 n,u16 flags){(void)m;(void)h;(void)n;(void)flags;return 0;}
u16 local_offset_for(struct ne_module*m,u16 h){assert(m==&mod);return h;}
u16 local_size_for(struct ne_module*m,u16 h){unsigned j;assert(m==&mod);
 for(j=0;j<count;++j)if(allocs[j].used&&allocs[j].off==h)return allocs[j].cap;
 return 0;}
u16 local_free_for(struct ne_module*m,u16 h){unsigned j;assert(m==&mod);
 for(j=0;j<count;++j)if(allocs[j].used&&allocs[j].off==h){allocs[j].used=0;return 0;}
 return h;}
struct wnd *win_get(u16 h){return h==owner.hwnd?&owner:h==first.hwnd?&first:h==second.hwnd?&second:0;}
u32 win_send(struct wnd*w,u16 msg,u16 wp,u32 lp){
 assert(w==&owner&&msg==WM_COMMAND&&wp==15&&lp==0x03000104ul);++changes;return 0;
}
void gdi_fill(GR_WINDOW_ID w,GR_COLOR c,int x,int y,int a,int b){(void)w;(void)c;(void)x;(void)y;(void)a;(void)b;++fills;}
void GrLine(GR_WINDOW_ID w,GR_GC_ID g,int x,int y,int a,int b){(void)w;(void)g;(void)x;(void)y;(void)a;(void)b;}
void GrRect(GR_WINDOW_ID w,GR_GC_ID g,int x,int y,int a,int b){(void)w;(void)g;(void)x;(void)y;(void)a;(void)b;}
void GrText(GR_WINDOW_ID w,GR_GC_ID g,int x,int y,void *s,int n,int flags){
 (void)w;(void)g;(void)x;(void)y;(void)s;(void)flags;assert(n>0&&n<=64);++painted;
}
void gdi_fg(GR_COLOR c){(void)c;}
void gdi_usebg(int on){(void)on;}
void gdi_text_size(const char*s,int n,GR_SIZE*x,GR_SIZE*y,GR_SIZE*b){(void)s;*x=6*n;*y=13;*b=11;}
static u16 focused=0x104;static unsigned click_mode;
int user_window_focused(u16 h){return h==focused;}
static u16 click_set(struct wnd *w){
    if(click_mode==1)focused=owner.hwnd;
    else if(click_mode==2)w->frame++;
    else focused=w->hwnd;
    return 0;
}
u16 user_key_mods(void){return 0;}
int clipboard_copy_text(u16 h,u16 s,u16 o,u16 n){(void)h;(void)s;(void)o;(void)n;return 0;}
u16 clipboard_lock_text(u16*s,u16*n){(void)s;(void)n;return 0;}
u32 global_unlock(u16 h){(void)h;return 0;}
'''
test = r'''
static u32 msg(u16 id,u16 wp,u32 lp){return editmulti_message(&first,id,wp,lp);}
static void want(const char *text){
 u16 n=msg(0xd,128,0x40000200ul);
 assert(n==strlen(text)&&!strcmp(text,(char*)in+512));
}
int main(void){
 unsigned j;
 u16 prior,same,owned;
 mod.dgroup=0x3000;mod.local_start=128;
 owner.hwnd=0x100;
 first=(struct wnd){0x104,owner.hwnd,0x3000,15,0x80,180,80,1,1,0,CTL_EDIT};
 assert(edit_click_focus(&first,click_set)==&first);
 click_mode=1;assert(!edit_click_focus(&first,click_set));
 click_mode=2;assert(!edit_click_focus(&first,click_set));
 click_mode=0;first.frame=1;assert(edit_click_focus(&first,click_set)==&first);
 second=(struct wnd){0x108,owner.hwnd,0x3000,15,0x80,180,80,1,2,0,CTL_EDIT};
 assert(editmulti_init(&first,0,0)&&editmulti_init(&second,0,0));
 assert(msg(EM(10),0,0)==1);
 strcpy((char*)in,"abc\r\ndef\r\nxyz");
 assert(msg(0xc,0,0x40000000ul));want("abc\r\ndef\r\nxyz");
 assert(msg(EM(10),0,0)==3 && !msg(EM(8),0,0));
 fills=painted=0;
 assert(msg(WM_CHAR,'Q',1));
 assert(fills==1&&painted<=2&&changes==1);
 want("Qabc\r\ndef\r\nxyz");
 msg(EM(1),0,0x00010001ul);
 assert(msg(EM(18),0,((u32)mod.dgroup<<16)|(msg(EM(13),0,0)+1)));
 want("Qabc\r\ndef\r\nxyzabc\r\ndef\r\nxyz");
 memset(in,'x',220);in[220]=0;
 prior=(u16)msg(EM(13),0,0);
 assert(msg(0xc,0,0x40000000ul));
 same=(u16)msg(EM(13),0,0);
 assert(prior!=same&&!local_size_for(&mod,prior)&&msg(0xe,0,0)==220);
 assert(!editmulti_message(&second,EM(12),same,0));
 owned=local_alloc_for(&mod,16,0x40);strcpy((char*)task+owned,"one\r\ntwo");
 assert(msg(EM(12),owned,0)&&local_size_for(&mod,same));
 local_free_for(&mod,same);
 want("one\r\ntwo");
 assert(msg(EM(11),1,0)==5&&msg(EM(25),6,0)==1);
 in[0]=2;in[1]=0;in[2]=0x4c;
 assert(msg(EM(20),1,0x40000000ul)==2 && in[0]=='t' && in[1]=='w'&&in[2]==0x4c);
 msg(EM(21),4,0);msg(EM(1),0,0x00080008ul);
 assert(!msg(WM_CHAR,'3',1));
 assert(msg(WM_CHAR,8,1));want("one\r\ntw");
 assert(msg(EM(22),0,0));assert(msg(0x0304,0,0));want("one\r\ntwo");
 assert(msg(EM(0),0,0)==0x00080007ul && msg(EM(8),0,0)); /* restored selection */
 assert(msg(EM(23),0,0));want("one\r\ntw"); /* undo toggles */
 msg(EM(29),0,0);assert(!msg(EM(22),0,0)&&!msg(EM(23),0,0));
 msg(EM(21),0,0);
 strcpy((char*)in,"one\r\ntwo");assert(msg(0xc,0,0x40000000ul));
 msg(EM(1),0,0x00010001ul);
 assert(msg(WM_CHAR,'X',1)&&msg(WM_CHAR,'Y',1));want("oXYne\r\ntwo");
 assert(msg(0x0304,0,0));want("one\r\ntwo");assert(msg(EM(0),0,0)==0x00010001ul);
 assert(msg(EM(23),0,0));want("oXYne\r\ntwo");assert(msg(EM(0),0,0)==0x00030001ul);
 msg(EM(1),0,0x00030000ul);strcpy((char*)in,"T");assert(msg(EM(18),1,0x40000000ul));
 want("Tne\r\ntwo");assert(!msg(EM(22),0,0));
 strcpy((char*)in,"abc");assert(msg(0xc,0,0x40000000ul));msg(EM(1),0,0x00030003ul);
 assert(msg(WM_CHAR,8,1)&&msg(WM_CHAR,8,1));want("a");
 assert(msg(EM(23),0,0));want("abc");assert(msg(EM(0),0,0)==0x00030001ul);
 /* Wrapped lines are indexed visually without adding soft break bytes. */
 first.style=4;first.w=28;first.h=28;
 strcpy((char*)in,"AB CD EFG HI");
 assert(msg(0xc,0,0x40000000ul));want("AB CD EFG HI");
 assert(msg(EM(10),0,0)==4);
 assert(msg(EM(11),1,0)==3&&msg(EM(11),2,0)==6&&msg(EM(11),3,0)==10);
 assert(msg(EM(17),6,0)==4&&msg(EM(25),10,0)==3);
 in[0]=8;in[1]=0;
 assert(msg(EM(20),2,0x40000000ul)==4&&!memcmp(in,"EFG ",4));
 assert(msg(0xc,0,0));for(j=0;j<6;j++)assert(msg(WM_CHAR,"AB CD "[j],1));
 assert(msg(WM_CHAR,'E',1));assert(!msg(WM_CHAR,'F',1));want("AB CD E");
 assert(msg(0x0304,0,0));want("");
 assert(msg(0xc,0,0));assert(msg(WM_CHAR,'A',1));
 assert(msg(WM_CHAR,13,1)&&msg(WM_CHAR,'B',1));
 assert(!msg(WM_CHAR,13,1));want("A\r\nB");
 assert(msg(WM_CHAR,'C',1));want("A\r\nBC");
 first.w=128;
 assert(msg(EM(10),0,0)==2);
 first.w=28;first.h=80;
 strcpy((char*)in,"AB CD EFG HI");assert(msg(0xc,0,0x40000000ul));
 editmulti_click(&first,2,2+13*2);
 assert(msg(EM(0),0,0)==0x00060006UL);
 msg(WM_KEYDOWN,0x26,0);assert(msg(EM(0),0,0)==0x00030003UL);
 msg(WM_KEYDOWN,0x24,0);assert(msg(EM(0),0,0)==0x00030003UL);
 editmulti_free(&first);editmulti_free(&second);
 for(j=0;j<count;++j)assert(!allocs[j].used);
 puts("Multiline local ownership, growth, overlap, lines and single-row redraw passed");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    code = (root / "src/editmulti.c").read_text().replace('#include "wapi.h"', "")
    (p / "test.c").write_text(pre + code + test)
    subprocess.run(["cc", "-DW16_HOST", "-std=c99", "-Wall", "-Wextra",
                    "-fsanitize=address,undefined", "-fno-pie", "-no-pie",
                    "-I" + str(root / "src"), str(p / "test.c"), "-o", str(p / "test")], check=True)
    subprocess.run([str(p / "test")], env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"), check=True)
