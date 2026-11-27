#!/usr/bin/env python3
"""Exercise USER.249 transitions, queue limits and tty press-only input."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
user = (root / "src/user.c").read_text()
bits = user[user.index('static u8 async_down'):user.index('static void translate_event')]
entry = re.search(r'^u32 u_GetAsyncKeyState\(.+?^}', user, re.M | re.S)[0]
pre = r'''
#include "w16.h"
#include <assert.h>
#include <string.h>
enum {GR_EVENT_TYPE_NONE, GR_EVENT_TYPE_TIMEOUT, GR_EVENT_TYPE_KEY_DOWN, GR_EVENT_TYPE_KEY_UP,
      GR_EVENT_TYPE_BUTTON_DOWN, GR_EVENT_TYPE_BUTTON_UP, GR_EVENT_TYPE_FOCUS_OUT};
enum {MWKMOD_SHIFT=1, MWKMOD_CTRL=2, MWKMOD_ALT=4, MWBUTTON_L=1, MWBUTTON_R=2, MWBUTTON_M=4};
typedef struct {int type; struct {u16 scancode,modifiers,ch;} keystroke; struct {u16 buttons;} button;} GR_EVENT;
static GR_EVENT stream[16];
static int at,end,focus=1,qcount;
static u16 argument;
#undef AW
#define AW(n) argument
#define QSIZE 24
#define GR_TIMEOUT_POLL 0
static void translate_event(GR_EVENT *);
static int GrGetFocus(void){return focus;}
static int win_by_nx(int w,int *client){*client=1;return w;}
static void GrGetNextEventTimeout(GR_EVENT *e,int timeout){
 assert(!timeout);
 if(at<end)*e=stream[at++];else e->type=GR_EVENT_TYPE_NONE;
}
static u16 vk_from_key(u16 ch,u8 *ascii){*ascii=0;return ch;}
'''
post = r'''
static void translate_event(GR_EVENT *ev){async_observe(ev);qcount++;}
static void event(int type,u16 key,u16 scan,u16 mod,u16 buttons){
 stream[end++]=(GR_EVENT){type,{scan,mod,key},{buttons}};
}
static u32 get(u16 key){argument=key;return u_GetAsyncKeyState(0,0);}
int main(void){
 event(GR_EVENT_TYPE_KEY_DOWN,'A',30,MWKMOD_SHIFT,0);
 assert(get('A')==0x8001 && qcount==1);
 assert(get('A')==0x8000 && get(0x10)==0x8001);
 event(GR_EVENT_TYPE_KEY_DOWN,'A',30,MWKMOD_SHIFT,0);
 assert(get('A')==0x8000);
 event(GR_EVENT_TYPE_KEY_UP,'A',30,0,0);
 assert(get('A')==0 && get(0x10)==0);
 event(GR_EVENT_TYPE_KEY_DOWN,'B',48,0,0);
 event(GR_EVENT_TYPE_KEY_UP,'B',48,0,0);
 assert(get('B')==1 && get('B')==0);
 event(GR_EVENT_TYPE_KEY_DOWN,'C',0,0,0);
 assert(get('C')==1 && get('C')==0);
 event(GR_EVENT_TYPE_BUTTON_DOWN,0,0,0,MWBUTTON_R);
 assert(get(2)==0x8001);
 event(GR_EVENT_TYPE_BUTTON_UP,0,0,0,0);
 assert(get(2)==0);
 event(GR_EVENT_TYPE_KEY_DOWN,'D',32,0,0);
 qcount=QSIZE-2; assert(get('D')==0 && at==end-1);
 qcount=0;assert(get('D')==0x8001 && at==end);
 event(GR_EVENT_TYPE_FOCUS_OUT,0,0,0,0);
 focus=0;assert(get('D')==0);focus=1;assert(get('D')==0);
 assert(get(256)==0 && get(0)==0);
}
'''
with tempfile.TemporaryDirectory() as d:
    src = Path(d) / 'state.c'
    out = Path(d) / 'state'
    src.write_text(pre + bits + entry + '\n' + post)
    subprocess.run(['cc', '-DW16_HOST', '-Wall', '-Wextra', '-Werror',
                    '-Wno-unused-parameter', '-fsanitize=address,undefined', '-no-pie',
                    '-I'+str(root/'src'), str(src), '-o', str(out)], check=True)
    subprocess.run([str(out)], check=True, env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
