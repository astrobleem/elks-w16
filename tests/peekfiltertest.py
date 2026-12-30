#!/usr/bin/env python3
"""Exercise the native PeekMessage filter's queue and timer ownership invariants."""
from pathlib import Path
import os, subprocess, tempfile

root = Path(__file__).resolve().parents[1]
source = (root/'src/user.c').read_text()
start = source.index('static int peek_match(')
end = source.index('/* PeekMessage(lpMsg', start)
fixture = r'''
#include "w16.h"
#include <assert.h>
#include <string.h>
#define QSIZE 8
#define MAXWIN 4
#define MAXTIMER 8
#define WM_QUIT 0x12
#define WM_PAINT 0x0f
#define WM_TIMER 0x113
#define GR_EVENT_TYPE_NONE 0
#define GR_EVENT_TYPE_TIMEOUT 1
typedef struct { int type; } GR_EVENT;
struct qmsg {u16 hwnd,msg,wp;u32 lp,time;int x,y;u8 input;};
struct wnd {int used,visible,invalid,ctl;u16 hwnd,parent;};
static struct wnd wins[MAXWIN]={{1,1,0,0,0x100,0},{1,1,0,0,0x104,0x100},{1,1,0,0,0x108,0}};
static struct qmsg queue[QSIZE];
static struct {u8 used;u16 hwnd,id,procoff,procseg;u32 period,due;} timers[MAXTIMER];
static int qhead,qcount,quit_pending,keyup_pending,key_state,remembered,painted;
static u16 quit_code;
static u32 last_msg_time,last_msg_pos,clock_ms,w16_t0;
static struct wnd *win_get(u16 h) {
 int i;for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].hwnd==h)return &wins[i];
 return 0;
}
static int window_child_of(struct wnd *w,u16 h) {return w&&w->parent==h;}
static void launch_poll(void){}
static void GrCheckNextEvent(GR_EVENT *e){e->type=0;}
static void translate_event(GR_EVENT *e){(void)e;}
static void queue_key_state(struct qmsg *m){key_state+=m->input;}
static void remember_key(struct qmsg *m){remembered+=m->input;}
static void dequeue(struct qmsg *m){
 *m=queue[qhead];qhead=(qhead+1)%QSIZE;qcount--;queue_key_state(m);remember_key(m);
}
static void post_tty_keyup(void){keyup_pending=0;}
static void paint_control(struct wnd *w){(void)w;painted++;}
static u32 now_ms(void){return clock_ms;}
static u32 pointer_message_position(void){return 0;}
static void synthetic_msg(struct qmsg *m,u16 msg,u32 t,u32 p){
 memset(m,0,sizeof(*m));m->msg=msg;m->time=t;m->x=(u16)p;m->y=(u16)(p>>16);
}
static void push(u16 h,u16 msg,u16 wp,u8 input) {
 struct qmsg *m=&queue[(qhead+qcount++)%QSIZE];memset(m,0,sizeof(*m));
 m->hwnd=h;m->msg=msg;m->wp=wp;m->input=input;m->time=clock_ms;
}
'''
checks = r'''
int main(void){
 struct qmsg m,n,before[QSIZE];int i;
 qhead=QSIZE-2;clock_ms=17;
 push(0x100,0x100,1,1);push(0x108,WM_TIMER,2,0);
 push(0x104,WM_TIMER,3,0);push(0x100,0x400,4,0);push(0x100,0x400,5,0);
 memcpy(before,queue,sizeof(before));
 assert(peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,0)&&m.hwnd==0x104&&m.wp==3);
 assert(qcount==5&&qhead==QSIZE-2&&!key_state&&!memcmp(before,queue,sizeof(before)));
 assert(peek_filtered(&n,0x100,WM_TIMER,WM_TIMER,1)&&n.wp==3&&n.time==m.time);
 assert(qcount==4&&!key_state);
 for(i=0;i<4;i++)assert(queue[(qhead+i)%QSIZE].wp==(i<2?i+1:i+2));
 assert(!peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,1)&&qcount==4);
 assert(peek_filtered(&m,0x100,0x400,0x400,1)&&m.wp==4);
 assert(peek_filtered(&m,0x100,0x400,0x400,1)&&m.wp==5);
 assert(peek_filtered(&m,0x108,WM_TIMER,WM_TIMER,1)&&m.wp==2);
 assert(peek_filtered(&m,0x100,0x100,0x100,0)&&m.wp==1&&!key_state&&qcount==1);
 assert(peek_filtered(&m,0x100,0x100,0x100,1)&&m.wp==1&&key_state==1&&!qcount);
 push(0x100,0x401,6,0);wins[0].invalid=1;wins[0].ctl=1;
 timers[0].used=1;timers[0].hwnd=0x100;timers[0].id=7;timers[0].due=20;timers[0].period=100;
 clock_ms=20;
 assert(peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,0)&&m.wp==7&&qcount==2&&timers[0].due==120);
 assert(!painted&&wins[0].invalid);
 clock_ms=21;
 assert(peek_filtered(&n,0x100,WM_TIMER,WM_TIMER,1)&&n.wp==7&&n.time==m.time&&qcount==1);
 assert(peek_filtered(&m,0x100,0x401,0x401,1)&&m.wp==6&&!qcount);
 for(i=0;i<QSIZE;i++)push(0x100,0x401,i,0);
 memcpy(before,queue,sizeof(before));clock_ms=120;
 assert(!peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,0)&&qcount==QSIZE&&timers[0].due==120);
 assert(!memcmp(before,queue,sizeof(before)));
 assert(peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,1)&&m.wp==7&&qcount==QSIZE);
 assert(!memcmp(before,queue,sizeof(before)));
 assert(!peek_filtered(&m,0x999,WM_TIMER,WM_TIMER,1)&&qcount==QSIZE);
 quit_pending=1;quit_code=9;
 assert(peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,0)&&m.msg==WM_QUIT&&m.wp==9&&quit_pending);
 assert(peek_filtered(&m,0x100,WM_TIMER,WM_TIMER,1)&&m.msg==WM_QUIT&&!quit_pending&&qcount==QSIZE);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as temp:
    path = Path(temp)
    (path/'test.c').write_text(fixture + source[start:end] + checks)
    subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),
                    str(path/'test.c'),'-o',str(path/'test')],check=True)
    subprocess.run([str(path/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
print("PeekMessage filters preserve wraparound queue order, input state, elapsed timer and quit")
