#!/usr/bin/env python3
"""Actual USER key-event, translation and default paths with a focused MDI child."""
from pathlib import Path
import re,subprocess,tempfile,os
root=Path(__file__).resolve().parents[1];u=(root/'src/user.c').read_text()
def fn(name):
 m=re.search(r'^(?:static )?(?:u32|u16|u8|void|int) '+name+r'\([^;]*?\)\n\{',u,re.M);assert m,name
 a=u.index('{',m.start());b=a+1;n=1
 while n:n+=(u[b]=='{')-(u[b]=='}');b+=1
 return u[m.start():b]+'\n'
pre=r"""
#include "w16.h"
typedef unsigned GR_KEY;
typedef struct {int type;struct{unsigned wid,ch,modifiers,scancode;}keystroke;} GR_EVENT;
struct wnd{u16 hwnd,parent,hmenu;u32 style;};
#define MWKMOD_ALT 1
#define MWKMOD_CTRL 2
#define MWKMOD_SHIFT 4
#define MWKMOD_CAPS 8
#define MWKMOD_NUM 16
#define MWKMOD_SCR 32
#define MWBUTTON_L 1
#define MWBUTTON_R 2
#define MWBUTTON_M 4
#define GR_EVENT_TYPE_KEY_DOWN 1
#define GR_EVENT_TYPE_KEY_UP 2
enum{MWKEY_LEFT=256,MWKEY_UP,MWKEY_RIGHT,MWKEY_DOWN,MWKEY_DELETE,MWKEY_INSERT,MWKEY_HOME,MWKEY_END,MWKEY_PAGEUP,MWKEY_PAGEDOWN,MWKEY_F1=0xF81B,MWKEY_F10=0xF824,MWKEY_F11=0xF825,MWKEY_F12=0xF827, MWKEY_CAPSLOCK,MWKEY_NUMLOCK,MWKEY_SCROLLOCK,MWKEY_LSHIFT,MWKEY_RSHIFT,MWKEY_LCTRL,MWKEY_RCTRL,MWKEY_LALT,MWKEY_RALT};
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#define QSIZE 24
struct qmsg {u16 hwnd,msg,wp;u32 lp;i16 x,y;u32 time;u8 ch,input,buttons;u16 mods;};
static struct qmsg queue[QSIZE];static int qhead,qcount,kcnext,keyup_pending;
static struct qmsg keychars[8];static u32 msgclock,keyup_lp;
static u16 keyup_hwnd,keyup_vk,f10_default,key_mods,keyup_mods;
static u16 args[5];static u8 ram[512];
#undef AW
#define AW(n) args[(n)/2]
#undef AL
#define AL(n) ((u32)AW(n)|((u32)AW((n)+2)<<16))
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==1&&(unsigned)o+n<=sizeof(ram));return ram+o;}
static struct wnd nodes[3];static int menus,systems,closes,intercept,callbacks;static u16 lastchar;
int opt_verbose, opt_debugport;
void wlog(const char *f,...){(void)f;}
struct wnd *win_get(u16 h){return h>=1&&h<=3?nodes+h-1:0;}
static struct wnd *win_by_nx(unsigned h,int *client){*client=1;return win_get(h);}
static int blocked(struct wnd*w){(void)w;return 0;}
#define WM_USER 0x0400
static int post(u16,u16,u16,u32,int,int);
static u32 w16_t0;
static u32 now_ms(void){return ++msgclock;}
static u32 pointer_message_position(void){return 0x00020001UL;}
static int menu_sys_allows_close(struct wnd *w){(void)w;return 1;}
int menu_key(struct wnd*w,GR_KEY ch,u32 mods){assert(w==nodes&&w->hmenu==9);assert((mods&MWKMOD_ALT)||ch==MWKEY_F10);menus++;lastchar=ch;return 1;}
int menu_sys_open(struct wnd*w,int keyboard,u32 hilite){assert(w==nodes&&keyboard&&!hilite);systems++;return 1;}
static int cancels;
static int claimed;
static struct wnd *mnemonic_button(struct wnd *w,u16 wp){(void)wp;return claimed?w:0;}
#define IDCANCEL 2
static void dlg_command(struct wnd*w,u16 id){assert(w==nodes&&id==IDCANCEL);cancels++;}
static u32 default_system_key(struct wnd*,u16,u16,u32);
u32 win_send(struct wnd*w,u16 msg,u16 key,u32 lp){callbacks++;if(intercept&&w==nodes+2)return 77;if(msg==WM_SYSCOMMAND){assert(w==nodes&&key==SC_CLOSE);closes++;return 1;}return default_system_key(w,msg,key,lp);}
"""
keys=u[u.index('    case GR_EVENT_TYPE_KEY_DOWN: {'):u.index('    case GR_EVENT_TYPE_BUTTON_DOWN:',u.index('    case GR_EVENT_TYPE_KEY_DOWN: {'))]
pre='\n'.join(x for x in (root/'src/wapi.h').read_text().splitlines() if x.startswith(('#define WM_','#define WS_','#define SC_')))+'\n'+pre
state=u[u.index('#define INPUT_KEY'):u.index('/* MSG.time is a real clock tick')]
code=pre+state+(root/'src/keyscan.c').read_text().replace('#include "w16.h"','').split('u32 k_VkKeyScan(')[0]+fn('post')+fn('u_PostMessage')+fn('valid_coords')+fn('u_GetKeyState')+fn('u_GetKeyboardState')+fn('vk_from_key')+fn('remember_key')+fn('key_message_char')+fn('dequeue')+fn('read_msg')+fn('char_before_input')+fn('u_TranslateMessage')+fn('default_system_key')
modal_end=u.index('    case WM_KEYDOWN:                    /* the dialog manager')
modal=u[u.rfind('    case WM_SYSKEYDOWN:',0,modal_end):modal_end]
code+='static void modal_down(struct wnd*d,u16 key,u8 ch,u32 lp){struct{u16 msg,wp;u32 lp;u8 ch;}m={WM_SYSKEYDOWN,key,lp,ch};switch(m.msg){'+modal+'case WM_KEYDOWN:break;}}\n'
code+='static void event(GR_EVENT *ev){struct wnd*w;int isclient;switch(ev->type){'+keys+'}}\n'
code+=r"""
static void scankey(int type,int ch,unsigned mods,unsigned scan){GR_EVENT e;memset(&e,0,sizeof(e));e.type=type;e.keystroke.wid=3;e.keystroke.ch=ch;e.keystroke.modifiers=mods;e.keystroke.scancode=scan;event(&e);}
static void key(int type,int ch,unsigned mods){scankey(type,ch,mods,17);}
static void ttykey(int type,int ch,unsigned mods){GR_EVENT e={type,{3,ch,mods,0}};event(&e);}
static u16 state(u16 k){args[0]=k;return u_GetKeyState(0,0);}
static int translate_msg(struct qmsg*m){wr16(1,64,m->hwnd);wr16(1,66,m->msg);wr16(1,68,m->wp);wr32(1,70,m->lp);wr32(1,74,m->time);wr16(1,78,m->x);wr16(1,80,m->y);args[0]=64;args[1]=1;return u_TranslateMessage(0,0);}
static void translate(struct qmsg*m){assert(translate_msg(m));}
static void posted(u16 wp){args[0]=args[1]=0;args[2]=wp;args[3]=WM_USER;args[4]=3;assert(u_PostMessage(0,0));}
static void expect_message(u16 msg,u16 wp)
{
 struct qmsg m;assert(qcount);dequeue(&m);
 if(m.msg!=msg||m.wp!=wp)fprintf(stderr,"expected %04x/%04x, got %04x/%04x\n",msg,wp,m.msg,m.wp);
 assert(m.msg==msg&&m.wp==wp);
}
static void translate_order(int head,unsigned mods)
{
 struct qmsg x,y;
 u16 down=mods?WM_SYSKEYDOWN:WM_KEYDOWN,ch=mods?WM_SYSCHAR:WM_CHAR,up=mods?WM_SYSKEYUP:WM_KEYUP;
 assert(!qcount&&!state('X')&&!state('Y'));
 qhead=head;
 /* Only X has left the queue when it is translated. Y is still waiting. */
 key(GR_EVENT_TYPE_KEY_DOWN,'x',mods);key(GR_EVENT_TYPE_KEY_DOWN,'y',mods);
 dequeue(&x);assert(x.msg==down&&x.wp=='X'&&state('X')==0x8000&&!state('Y'));
 translate(&x);expect_message(ch,'x');assert(!state('Y'));
 dequeue(&y);assert(y.msg==down&&y.wp=='Y'&&state('Y')==0x8000);
 translate(&y);expect_message(ch,'y');
 key(GR_EVENT_TYPE_KEY_UP,'x',mods);key(GR_EVENT_TYPE_KEY_UP,'y',mods);
 expect_message(up,'X');expect_message(up,'Y');
 assert(!qcount&&!state('X')&&!state('Y'));
 /* Posts on either side of pending hardware must keep their original
    order among themselves, and all precede the later translated post. */
 qhead=head;
 key(GR_EVENT_TYPE_KEY_DOWN,'x',mods);
 dequeue(&x);assert(x.msg==down&&x.wp=='X');
 posted(101);
 key(GR_EVENT_TYPE_KEY_DOWN,'y',mods);
 posted(102);
 assert(post(3,WM_MBUTTONDOWN,16,0,0,0));queue_input(INPUT_MOUSE,mods,MWBUTTON_M);
 posted(103);
 translate(&x);
 expect_message(WM_USER,101);expect_message(WM_USER,102);expect_message(WM_USER,103);
 expect_message(ch,'x');assert(!state('Y')&&!state(4));
 dequeue(&y);assert(y.msg==down&&y.wp=='Y'&&state('Y')==0x8000);
 translate(&y);expect_message(ch,'y');assert(!state(4));
 expect_message(WM_MBUTTONDOWN,16);assert(state(4)==0x8000);
 assert(post(3,WM_MBUTTONDOWN+1,0,0,0,0));queue_input(INPUT_MOUSE,mods,0);
 expect_message(WM_MBUTTONDOWN+1,0);
 key(GR_EVENT_TYPE_KEY_UP,'x',mods);key(GR_EVENT_TYPE_KEY_UP,'y',mods);
 expect_message(up,'X');expect_message(up,'Y');
 assert(!qcount&&!state('X')&&!state('Y')&&!state(4));
}
static void translate_full(void)
{
 struct qmsg x;
 int i;assert(!qcount);
 key(GR_EVENT_TYPE_KEY_DOWN,'x',0);key(GR_EVENT_TYPE_KEY_DOWN,'y',0);
 dequeue(&x);
 for(i=0;i<QSIZE-1;++i)posted(200+i);
 assert(qcount==QSIZE&&!translate_msg(&x)&&qcount==QSIZE);
 expect_message(WM_KEYDOWN,'Y');
 for(i=0;i<QSIZE-1;++i)expect_message(WM_USER,200+i);
 key(GR_EVENT_TYPE_KEY_UP,'x',0);key(GR_EVENT_TYPE_KEY_UP,'y',0);
 expect_message(WM_KEYUP,'X');expect_message(WM_KEYUP,'Y');assert(!qcount);
}
int main(void){struct qmsg m,c;
 assert(keyscan_us('a')==0x41&&keyscan_us('A')==0x141&&keyscan_us('!')==0x131);
 assert(keyscan_us('_')==0x1bd&&keyscan_us('+')==0x1bb&&keyscan_us('>')==0x1be);
 assert(keyscan_us('?')==0x1bf&&keyscan_us(':')==0x1ba&&keyscan_us(0xff)==0xffff);
 nodes[0].hwnd=1;nodes[0].hmenu=9;nodes[1].hwnd=2;nodes[1].style=WS_CHILD;nodes[1].parent=1;nodes[2].hwnd=3;nodes[2].style=WS_CHILD;nodes[2].parent=2;
 key(GR_EVENT_TYPE_KEY_DOWN,'w',MWKMOD_ALT);dequeue(&m);assert(m.hwnd==3&&m.msg==WM_SYSKEYDOWN&&m.wp=='W'&&(m.lp&0x20000000UL)&&!menus);
 translate(&m);dequeue(&c);assert(c.msg==WM_SYSCHAR&&c.wp=='w'&&c.lp==m.lp);
 assert(win_send(nodes+2,c.msg,c.wp,c.lp)&&menus==1&&lastchar=='w'&&callbacks==3);
 intercept=1;assert(win_send(nodes+2,c.msg,c.wp,c.lp)==77&&menus==1);intercept=0;
 key(GR_EVENT_TYPE_KEY_UP,'w',0);dequeue(&m);assert(m.msg==WM_SYSKEYUP&&(m.lp&0xe0000000UL)==0xe0000000UL);
 key(GR_EVENT_TYPE_KEY_DOWN,'a',0);dequeue(&m);assert(m.msg==WM_KEYDOWN&&!(m.lp&0x20000000UL));translate(&m);dequeue(&c);assert(c.msg==WM_CHAR&&c.wp=='a');
 key(GR_EVENT_TYPE_KEY_UP,'a',0);dequeue(&m);assert(m.msg==WM_KEYUP&&!(m.lp&0x20000000UL));
 ttykey(GR_EVENT_TYPE_KEY_DOWN,'f',MWKMOD_ALT);dequeue(&m);ttykey(GR_EVENT_TYPE_KEY_DOWN,'a',0);dequeue(&m);assert(m.msg==WM_SYSKEYUP&&(m.lp&0x20000000UL));dequeue(&m);assert(m.msg==WM_KEYDOWN);keyup_pending=0;
 assert(win_send(nodes+2,WM_SYSCHAR,' ',0x20000001UL)&&systems==1);
 win_send(nodes+2,WM_SYSKEYDOWN,0x73,0x20000001UL);assert(closes==1);
 win_send(nodes+2,WM_SYSKEYDOWN,0x73,1);assert(closes==1);
 win_send(nodes+2,WM_SYSKEYUP,0x79,0xc0000001UL);assert(menus==1); /* handled down never armed default */
 win_send(nodes+2,WM_SYSKEYDOWN,0x79,1);assert(menus==1);win_send(nodes+2,WM_SYSKEYUP,0x79,0xc0000001UL);assert(menus==2&&lastchar==MWKEY_F10);
 nodes[0].hmenu=0;modal_down(nodes,0x79,0,1);win_send(nodes,WM_SYSKEYUP,0x79,0xc0000001UL);assert(systems==2);modal_down(nodes,0x73,0,0x20000001UL);assert(cancels==1);
 /* Multiple keys can have identical real millisecond stamps. Match the full MSG. */
 key(GR_EVENT_TYPE_KEY_DOWN,'x',0);dequeue(&m);msgclock--;
 key(GR_EVENT_TYPE_KEY_DOWN,'y',0);dequeue(&c);
 assert(m.time==c.time);translate(&m);dequeue(&c);assert(c.wp=='x');
 key(GR_EVENT_TYPE_KEY_UP,'x',0);dequeue(&c);key(GR_EVENT_TYPE_KEY_UP,'y',0);dequeue(&c);
 assert(!state('W'));
 key(GR_EVENT_TYPE_KEY_DOWN,'w',MWKMOD_CAPS|MWKMOD_SHIFT);
 key(GR_EVENT_TYPE_KEY_UP,'w',MWKMOD_CAPS);
 assert(queue[qhead].wp=='W' && !state('W')); /* observation without removal */
 dequeue(&m); assert(state('W')==0x8000 && state(0x14)==1 && state(0x10)==0x8000);
 ram[0]=0xef;ram[257]=0xbe;args[0]=1;args[1]=1;
 assert(!u_GetKeyboardState(0,0) && ram[1+'W']==0x80 && ram[1+0x14]==1 && ram[1+0x10]==0x80);
 assert(ram[0]==0xef && ram[257]==0xbe);
 args[0]=0xff01;assert(!u_GetKeyboardState(0,0));
 args[0]=args[1]=0;assert(!u_GetKeyboardState(0,0));
 dequeue(&m);assert(state('W')==0 && state(0x14)==1 && state(0x10)==0);
 post(3,WM_KEYDOWN,'W',1,0,0);dequeue(&m);assert(state('W')==0); /* posted, not input */
 post(3,WM_MBUTTONDOWN,16,0,0,0);queue_input(INPUT_MOUSE,MWKMOD_NUM,MWBUTTON_M);
 assert(!state(4));dequeue(&m);assert(state(4)==0x8000 && state(0x90)==1);
 post(3,WM_MBUTTONDOWN+1,0,0,0,0);queue_input(INPUT_MOUSE,0,0);
 dequeue(&m);assert(!state(4) && !state(0x90));
 ttykey(GR_EVENT_TYPE_KEY_DOWN,'j',MWKMOD_CTRL);
 dequeue(&m);assert(state('J')==0x8000 && state(0x11)==0x8000);
 post_tty_keyup();dequeue(&m);assert(state('J')==0 && state(0x11)==0 && !keyup_pending);
 nodes[0].hmenu=9;
 modal_down(nodes+1,'F','f',0x20000001UL);assert(menus==3&&lastchar=='f');
 claimed=1;modal_down(nodes+1,'A','a',0x20000001UL);assert(menus==3);
 modal_down(nodes+1,0x73,0,0x20000001UL);assert(closes==2&&cancels==1);
 /* Use the actual Nano-X noncontiguous F-key values and actual set-1
  * scan codes. The legacy ELKS tty ESC-l emits F1+11 with no scan. */
 {
  int i;unsigned scan;
  for(i=0;i<11;i++){
   scan=i<10?0x3b+i:0x57;
   scankey(GR_EVENT_TYPE_KEY_DOWN,MWKEY_F1+i,0,scan);dequeue(&m);
   assert(m.msg==(i==9?WM_SYSKEYDOWN:WM_KEYDOWN)&&m.wp==0x70+i&&!m.ch&&state(m.wp)==0x8000);
   scankey(GR_EVENT_TYPE_KEY_UP,MWKEY_F1+i,0,scan);dequeue(&m);
   assert(m.msg==(i==9?WM_SYSKEYUP:WM_KEYUP)&&m.wp==0x70+i&&!m.ch&&!state(m.wp));
  }
  scankey(GR_EVENT_TYPE_KEY_DOWN,MWKEY_F12,0,0x58);dequeue(&m);
  assert(m.msg==WM_KEYDOWN&&m.wp==0x7b&&!m.ch&&state(0x7b)==0x8000&&!state(0x7c));
  scankey(GR_EVENT_TYPE_KEY_UP,MWKEY_F12,0,0x58);dequeue(&m);
  assert(m.msg==WM_KEYUP&&m.wp==0x7b&&!m.ch&&!state(0x7b)&&!state(0x7c));
  ttykey(GR_EVENT_TYPE_KEY_DOWN,MWKEY_F1+11,0);dequeue(&m);
  assert(m.msg==WM_KEYDOWN&&m.wp==0x7b&&!m.ch&&state(0x7b)==0x8000&&!state(0x7c));
  post_tty_keyup();dequeue(&m);
  assert(m.msg==WM_KEYUP&&m.wp==0x7b&&!state(0x7b)&&!state(0x7c)&&!keyup_pending);
  ttykey(GR_EVENT_TYPE_KEY_DOWN,MWKEY_F12,0);dequeue(&m);
  assert(m.msg==WM_KEYDOWN&&m.wp==0x7b&&!m.ch&&state(0x7b)==0x8000&&!state(0x7c));
  post_tty_keyup();dequeue(&m);
  assert(m.msg==WM_KEYUP&&m.wp==0x7b&&!state(0x7b)&&!state(0x7c)&&!keyup_pending&&!qcount);
 }
 translate_order(0,0);translate_order(QSIZE-2,MWKMOD_ALT);translate_full();
 puts("USER system keys and keyboard state: actual F1-F12 encodings, real/synthetic releases, translation, MDI default routing, interception, normal characters and posted/input FIFO ordering passed");
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Wno-unused-parameter','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
