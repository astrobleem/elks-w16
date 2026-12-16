#!/usr/bin/env python3
"""Exercise the actual Win16 client double-click classifier and API entry points."""
from pathlib import Path
import os, subprocess, tempfile

root = Path(__file__).resolve().parents[1]
source = (root/'src/user.c').read_text()
start = source.index('#define DBLCLICK_DEFAULT')
end = source.index('/* Input to a system-modal', start)
fixture = r'''
#include "w16.h"
#include <assert.h>
#define MAXCLASS 2
#define MWBUTTON_L 1
#define MWBUTTON_R 2
#define MWBUTTON_M 4
#define MWKMOD_SHIFT 8
#define MWKMOD_CTRL 16
#define WM_LBUTTONDOWN 0x0201
#define WM_RBUTTONDOWN 0x0204
#define WM_MBUTTONDOWN 0x0207
static u16 key_mods;
#define INPUT_MOUSE 2
static void queue_input(int kind,u16 mods,u16 buttons){(void)kind;(void)mods;(void)buttons;}
static struct {u16 style;} classes[MAXCLASS];
typedef u16 GR_WINDOW_ID;
struct wnd{u16 hwnd; int cls;GR_WINDOW_ID frame;};
static u16 posted,flags;static u32 xy;
static int post(u16 hwnd,u16 msg,u16 mk,u32 lp,int rx,int ry){
 (void)hwnd;(void)rx;(void)ry;posted=msg;flags=mk;xy=lp;return 1;
}
'''
checks = r'''
static u32 btn(struct wnd *w,int d,u16 b,u32 t,int x,int y){
 if(d)click_seq++;
 post_button(w,d,b,d?b:0,-1,5,x,y,t,key_mods);return posted;
}
static u32 click(struct wnd *w,u16 b,u32 t,int x,int y){
 u32 result=btn(w,1,b,t,x,y);
 assert(btn(w,0,b,t+1,x,y)==(b==1?0x202:b==2?0x205:0x208));return result;
}
int main(void){
 u16 s;struct wnd w={3,1,10},other={7,1,12},plain={11,0,14};
 assert(seg_alloc(1,&s)==0);
 classes[1].style=CS_DBLCLKS;
 assert(u_GetDoubleClickTime(0,0)==500);
 key_mods=MWKMOD_SHIFT|MWKMOD_CTRL;
 assert(btn(&w,1,1,0,4,4)==0x201 && flags==13 && xy==0x0005ffffUL);
 assert(btn(&w,0,1,10,4,4)==0x202);
 assert(click(&w,1,500,6,2)==0x203);
 assert(click(&w,1,505,6,2)==0x201);
 assert(click(&w,1,506,9,2)==0x201);       /* outside click box */
 assert(click(&other,1,508,9,2)==0x201);   /* different HWND */
 assert(click(&w,2,510,9,2)==0x204);       /* right */
 assert(click(&w,2,512,9,2)==0x206);
 assert(click(&w,4,514,9,2)==0x207);       /* middle */
 assert(click(&w,4,516,9,2)==0x209);
 assert(click(&plain,1,518,9,2)==0x201);
 assert(click(&plain,1,520,9,2)==0x201);   /* class didn't opt in */
 assert(click(&w,1,522,9,2)==0x201);
 click_seq++;                             /* intervening click was consumed by a menu */
 assert(click(&w,1,524,9,2)==0x201);
 assert(btn(&w,1,1,525,9,2)==0x203);
 assert(btn(&w,1,1,526,9,2)==0x201);       /* new pair */
 assert(btn(&w,1,1,527,9,2)==0x201);       /* no release */
 wr16(s,0,100);assert(u_SetDoubleClickTime(s,0)==0 && u_GetDoubleClickTime(0,0)==100);
 assert(click(&w,1,1000,9,2)==0x201);
 assert(click(&w,1,1101,9,2)==0x201);     /* too late */
 assert(click(&w,1,1201,9,2)==0x203);     /* inclusive limit */
 wr16(s,0,0);assert(!u_SetDoubleClickTime(s,0)&&u_GetDoubleClickTime(0,0)==500);
 assert(click(&w,1,0xfffffff0UL,9,2)==0x201);
 assert(click(&w,1,20,9,2)==0x203);       /* timer wrap */
 assert(!u_SetDoubleClickTime(s,0xffff)&&u_GetDoubleClickTime(0,0)==500);
 seg_free(s);
}
'''
with tempfile.TemporaryDirectory() as temp:
    c=Path(temp)/'click.c'
    out=Path(temp)/'click'
    c.write_text(fixture+source[start:end]+checks)
    subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),
                    str(c),str(root/'src/mem.c'),'-o',str(out)],check=True)
    subprocess.run([str(out)],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
print("Win16 double-click ABI, timing, class opt-in, coordinates and message order passed")
