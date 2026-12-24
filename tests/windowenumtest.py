from pathlib import Path
import subprocess,tempfile,os
root=Path(__file__).resolve().parents[1]
source=(root/'src/windowenum.c').read_text().replace('#include "wapi.h"','')
pre=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef uint16_t u16;typedef uint32_t u32;typedef uint32_t GR_WINDOW_ID;
#define MAXWIN 8
#define DESKTOP_HWND 0x00fe
static u16 args[5];
#define AW(n) args[(n)/2]
#define AL(n) ((u32)AW(n)|((u32)AW((n)+2)<<16))
struct wnd {u16 hwnd,parent;GR_WINDOW_ID frame;u32 order;int used;};
static struct wnd ws[MAXWIN];
#define wins ws
static u16 w16_app_ss=0x4000,w16_app_sp=2048;
static int calls,mode,nested,broken_walk;static u16 seen[32];
static struct wnd*win_get(u16 h){int i;for(i=0;i<MAXWIN;i++)if(ws[i].used&&ws[i].hwnd==h)return &ws[i];return 0;}
static u16 user_window_relative(u16 h,u16 cmd){int i,start=0;u16 parent=h==DESKTOP_HWND?0:h;
 if(broken_walk)return 0;
 if(cmd==2){struct wnd*w=win_get(h);if(!w)return 0;parent=w->parent;start=(int)(w-ws)+1;}
 else assert(cmd==5);
 for(i=start;i<MAXWIN;i++)if(ws[i].used&&ws[i].parent==parent)return ws[i].hwnd;return 0;}
static u16 task_current_handle(void){return 0x4100;}
static u16 task_callback_instance(u16 seg,u16 off){return seg==0x2000&&off==0x10?0x3000:0;}
static u32 w16_call16(u16,u16,u16,u16,const u16*);
'''
post=r'''
static u32 w16_call16(u16 off,u16 seg,u16 inst,u16 n,const u16*w){
 assert(off==0x10&&seg==0x2000&&inst==0x3000&&n==3&&w[1]==0x1234&&w[2]==0x5678);
 seen[calls++]=w[0];
 if(mode==1)return 0;
 if(mode==2&&calls==1){ws[3].frame=99;ws[3].order=99;ws[6]=(struct wnd){0x11c,0x100,55,55,1};}
 if(mode==3&&!nested){nested=1;assert(run_enum(0x104,1,0x10,0x2000,0x12345678,0)==0);nested=0;}
 return 7;}
static void reset(void){
 ws[0]=(struct wnd){0x104,0,1,1,1};ws[1]=(struct wnd){0x100,0,2,2,1};
 ws[2]=(struct wnd){0x108,0x100,3,3,1};ws[3]=(struct wnd){0x10c,0x100,4,4,1};
 ws[4]=(struct wnd){0x110,0x108,5,5,1};ws[5]=(struct wnd){0x114,0,6,6,1};ws[6].used=0;ws[7].used=0;
 args[0]=0x5678;args[1]=0x1234;args[2]=0x10;args[3]=0x2000;args[4]=0x100;calls=mode=nested=broken_walk=0;}
int main(void){
 reset();assert(u_EnumWindows(0,0)==7&&calls==3&&seen[0]==0x104&&seen[1]==0x100&&seen[2]==0x114);
 reset();assert(u_EnumChildWindows(0,0)==7&&calls==3&&seen[0]==0x108&&seen[1]==0x110&&seen[2]==0x10c);
 reset();args[4]=0x104;assert(!u_EnumChildWindows(0,0)&&!calls);
 reset();mode=1;assert(!u_EnumWindows(0,0)&&calls==1);
 reset();mode=2;assert(u_EnumChildWindows(0,0)==7&&calls==2&&seen[0]==0x108&&seen[1]==0x110);
 reset();mode=3;assert(u_EnumWindows(0,0)==7&&calls==3);
 reset();args[3]=0x1fff;assert(!u_EnumWindows(0,0)&&!calls);
 reset();args[4]=0x4100;assert(u_EnumTaskWindows(0,0)==1&&calls==3&&seen[0]==0x104&&seen[1]==0x100&&seen[2]==0x114);
 reset();args[4]=0x4100;mode=1;assert(!u_EnumTaskWindows(0,0)&&calls==1);
 reset();args[4]=0x4100;ws[0].used=ws[1].used=ws[5].used=0;assert(u_EnumTaskWindows(0,0)==1&&!calls);
 reset();args[4]=0;assert(u_EnumTaskWindows(0,0)==1&&!calls);
 reset();args[4]=0x4101;assert(!u_EnumTaskWindows(0,0)&&!calls);
 reset();args[4]=0x4100;args[3]=0x1fff;assert(!u_EnumTaskWindows(0,0)&&!calls);
 reset();args[4]=0x4100;assert(!u_EnumTaskWindows(0,0xfff8)&&!calls);
 reset();args[4]=0x4100;broken_walk=1;assert(!u_EnumTaskWindows(0,0)&&!calls);
 reset();args[4]=0x4100;mode=3;assert(u_EnumTaskWindows(0,0)==1&&calls==3);
 reset();args[4]=0x4100;w16_app_sp=10;assert(!u_EnumTaskWindows(0,0)&&!calls&&!u_EnumWindows(0,0));
 puts("Same-task enum order, return, snapshot identity, stop, nesting and callback scope passed");return 0;}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.c').write_text(pre+source+post)
 subprocess.run(['cc','-Wall','-Wextra','-Wno-unused-parameter','-fsanitize=address,undefined','-no-pie',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
