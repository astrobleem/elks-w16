#!/usr/bin/env python3
"""Actual SetWindowText routing with controlled custom/native window doubles."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/user.c').read_text()
fn=s[s.index('u32 u_SetWindowText('):s.index('/* POINT/RECT outputs',s.index('u32 u_SetWindowText('))]
code=r'''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef uint16_t u16;typedef uint32_t u32;typedef uint8_t u8;
#define CTL_EDIT 2
#define vlog(...) ((void)0)
struct wnd{int ctl,isdialog,multiedit,visible;u16 procseg,procoff;char title[100];u8 edit_cursor,edit_anchor,edit_left;};
static struct wnd win;
static u16 args[3];
#define AW(n) args[(n)/2]
#define AL(n) ((u32)AW(n)|((u32)AW((n)+2)<<16))
static int sends,directs,paints,captions,edits;
static struct wnd*win_get(u16 h){return h==0x100?&win:0;}
static void fstrncpy_in(char *d,u16 seg,u16 off,int len){assert(seg==0x1234&&off==0x5678&&len==100);directs++;strcpy(d,"direct");}
static u32 win_send(struct wnd*w,u16 msg,u16 wp,u32 lp){assert(w==&win&&msg==0x000c&&wp==0&&(lp==0x12345678UL||!lp));sends++;return 0;}
static u32 editmulti_message(struct wnd *w,u16 m,u16 wp,u32 lp){assert(w==&win&&m==0xc&&!wp&&lp==0x12345678UL);edits++;return 9;}
static void paint_control(struct wnd*w){assert(w==&win);paints++;}
static void draw_nc(struct wnd*w){assert(w==&win);captions++;}
'''+fn+r'''
int main(void){
 args[0]=0x5678;args[1]=0x1234;args[2]=0x100;
 win.procseg=0x6000;win.procoff=1;strcpy(win.title,"unchanged");
 assert(!u_SetWindowText(0,0)&&sends==1&&!directs&&!strcmp(win.title,"unchanged"));
 win.visible=1;assert(!u_SetWindowText(0,0)&&sends==2&&!captions&&!paints);
 args[0]=args[1]=0;assert(!u_SetWindowText(0,0)&&sends==3);
 args[0]=0x5678;args[1]=0x1234;args[2]=0xffff;assert(!u_SetWindowText(0,0)&&sends==3);
 args[2]=0x100;assert(!u_SetWindowText(0,0xfffb)&&sends==3);
 win.isdialog=1;assert(!u_SetWindowText(0,0)&&directs==1&&captions==1&&sends==3);
 win.isdialog=0;win.ctl=CTL_EDIT;assert(!u_SetWindowText(0,0)&&directs==2&&paints==1&&sends==3);
 assert(win.edit_cursor==6&&win.edit_anchor==6&&!win.edit_left);
 win.multiedit=1;assert(u_SetWindowText(0,0)==9&&edits==1&&directs==2&&sends==3);
 puts("SetWindowText: registered callback, original far pointer, rejection/no overwrite, invalid handling and unchanged built-in paths passed");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(code)
 subprocess.run(['cc','-fsanitize=address,undefined','-fno-pie','-no-pie',str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
