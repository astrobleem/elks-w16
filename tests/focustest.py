#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os
r=pathlib.Path(__file__).resolve().parents[1];s=(r/'src/user.c').read_text()
# Match the definition, not the forward declaration; isolate this function.
a=s.index('static u16 set_focus(struct wnd *w)\n{');b=s.index('\n}',a)+2
defs=[]
for name in ('IsChild','IsWindowEnabled','GetCapture','GetFocus'):
 start=s.index('u32 u_'+name+'(');end=s.index('\n}',start)+2
 defs.append(s[start:end])
start=s.index('static int window_child_of(');end=s.index('\n}',start)+2
defs.insert(0,s[start:end])
for name,tag in (('top_window','static struct wnd *'),('user_menu_restore_focus','void '),('modal_edit_handoff','static void ')):
 start=s.index(tag+name+'(');end=s.index('\n}',start)+2
 defs.append(s[start:end])
c=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef uint16_t u16;typedef uint32_t u32;
#define WM_SETFOCUS 7
#define CTL_EDIT 4
#define WM_COMMAND 0x111
#define WS_DISABLED 0x08000000UL
#define DESKTOP_HWND 0xffff
#define MAXWIN 5
#define AW(x) (args[(x)/2]+0*ss)
#define WS_MINIMIZE 0x20000000UL
struct wnd {u16 hwnd;int ctl,frame,client,visible,used,ended;u32 style;u16 parent,mdi_active,procseg,procoff,id;void*multiedit;u32 order;} wins[MAXWIN]={
 {.hwnd=1,.frame=10,.client=11,.used=1},{.hwnd=2,.frame=20,.client=21,.used=1},
 {.hwnd=3,.ctl=1,.frame=30,.client=31,.used=1}};
static u16 focus_hwnd,capture_hwnd,native,redirect,args[2];static int count;static u16 msgs[8],owners[8],params[8];static u32 lparams[8];
static u16 set_focus(struct wnd*);
static struct wnd*win_get(u16 h){return h>=1&&h<=MAXWIN&&wins[h-1].used?&wins[h-1]:0;}
/* These focus cases are nonmodal, non-MDI windows. MDI transitions have
 * their own fixture; keep dependencies explicit rather than extracting it. */
static int blocked(struct wnd*w){return (w->style&WS_DISABLED)!=0;}
static struct wnd*mdi_child(struct wnd*w){(void)w;return 0;}
static int mdi_activate(struct wnd*c,u16 h){(void)c;(void)h;assert(0);return 0;}
static void GrSetFocus(u16 n){native=n;}
static void win_send(struct wnd*w,u16 msg,u16 wp,u32 lp){lparams[count]=lp;owners[count]=w->hwnd;msgs[count]=msg;params[count++]=wp;if(redirect==1&&msg==7&&w->hwnd==1){redirect=0;set_focus(&wins[1]);}
 if(msg==WM_COMMAND&&(lp>>16)==0x0200){
  if(redirect==2)wins[2].used=0;
  if(redirect==3)++wins[4].order;
  if(redirect==4)++wins[3].order;
  if(redirect==5)focus_hwnd=2;
  if(redirect==6)wins[3].ended=1;
 }}
static u16 GrGetFocus(void){return native;}
static struct wnd*win_by_nx(u16 n,int *client){unsigned i;for(i=0;i<MAXWIN;i++){
 if(n==wins[i].frame||n==wins[i].client){*client=n==wins[i].client;return &wins[i];}}
 return 0;}
'''+s[s.index('static void focus_notice('):a]+s[a:b]+'\n'+'\n'.join(defs)+r'''
int main(void){
 assert(set_focus(&wins[0])==0);assert(focus_hwnd==1&&native==11&&count==1&&msgs[0]==7&&params[0]==0);
 assert(set_focus(&wins[0])==1&&count==1);
 assert(set_focus(&wins[2])==1);assert(count==3&&msgs[1]==8&&owners[1]==1&&params[1]==3&&msgs[2]==7&&params[2]==1&&native==30);
 set_focus(0);assert(focus_hwnd==0&&count==4&&msgs[3]==8&&params[3]==0);
 count=0;redirect=1;set_focus(&wins[0]);assert(focus_hwnd==2&&native==21&&count==3&&msgs[0]==7&&msgs[1]==8&&msgs[2]==7);
 assert(u_GetFocus(0,0)==2);
 native=90;assert(!u_GetFocus(0,0));native=21;assert(u_GetFocus(0,0)==2);
 capture_hwnd=3;assert(u_GetCapture(0,0)==3);capture_hwnd=9;assert(!u_GetCapture(0,0));
 wins[2].parent=2;wins[1].parent=1;args[0]=3;args[1]=1;assert(u_IsChild(0,0));
 args[1]=3;assert(!u_IsChild(0,0));args[1]=0;assert(!u_IsChild(0,0));
 assert(!u_IsChild(0,0xfffe));assert(u_IsWindowEnabled(0,0));
 wins[2].style|=WS_DISABLED;assert(!u_IsWindowEnabled(0,0));args[0]=9;assert(!u_IsWindowEnabled(0,0));
 wins[2].visible=1;wins[2].style=0;focus_hwnd=3;native=99;count=0;
 user_menu_restore_focus(&wins[0]);assert(native==30&&u_GetFocus(0,0)==3&&count==0);
 wins[2].style=WS_DISABLED;user_menu_restore_focus(&wins[0]);assert(native==11);
 wins[2].style=0;wins[2].visible=0;user_menu_restore_focus(&wins[0]);assert(native==11);
 wins[2].visible=1;wins[2].parent=0;user_menu_restore_focus(&wins[0]);assert(native==11);
 wins[2].ctl=CTL_EDIT;wins[2].parent=1;wins[2].id=100;wins[2].visible=1;
 focus_hwnd=0;count=0;assert(set_focus(&wins[2])==0);
 assert(focus_hwnd==3&&native==30&&count==1&&msgs[0]==WM_COMMAND&&owners[0]==1&&params[0]==100&&lparams[0]==0x01000003UL);
 assert(set_focus(&wins[2])==3&&count==1);
 assert(set_focus(&wins[1])==3&&focus_hwnd==2&&count==3&&native==21);
 assert(msgs[1]==WM_COMMAND&&owners[1]==1&&params[1]==100&&lparams[1]==0x02000003UL&&msgs[2]==WM_SETFOCUS&&owners[2]==2);
 /* Exact nested modal entry: owner 1 -> note parent 2 -> plain multiline 3;
  * mapped modal 4 -> default edit 5. Notify the direct parent, not owner. */
 wins[1].parent=1;wins[2].parent=2;wins[2].multiedit=(void*)1;wins[2].order=10;
 wins[3].hwnd=4;wins[3].used=wins[3].visible=1;wins[3].order=20;
 wins[4].hwnd=5;wins[4].used=wins[4].visible=1;wins[4].order=30;
 wins[4].parent=4;wins[4].ctl=CTL_EDIT;wins[4].id=102;focus_hwnd=5;
 assert(window_child_of(&wins[2],1)&&window_child_of(&wins[2],2));
 assert(!window_child_of(&wins[2],3)&&!window_child_of(&wins[2],4)&&!window_child_of(&wins[2],0));
 count=0;modal_edit_handoff(&wins[3],3,10,5);
 assert(count==2&&owners[0]==2&&params[0]==100&&lparams[0]==0x02000003UL);
 assert(owners[1]==4&&params[1]==102&&lparams[1]==0x01000005UL);
 count=0;modal_edit_handoff(&wins[3],3,9,5);assert(count==0);
 wins[4].style=WS_DISABLED;modal_edit_handoff(&wins[3],3,10,5);assert(count==0);wins[4].style=0;
 for(redirect=2;redirect<=6;redirect++){
  wins[2].used=1;wins[3].ended=0;wins[3].order=20;wins[4].order=30;focus_hwnd=5;count=0;
  modal_edit_handoff(&wins[3],3,10,5);
  /* Outgoing control destruction is allowed, but a different target/dialog
   * or redirected focus must never receive a stale notification. */
  assert(count==(redirect==2?2:1)&&owners[0]==2&&params[0]==100);
 }
 puts("focus: normal transitions, nested modal commit and callback lifetime passed");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);(p/'t.c').write_text(c)
 subprocess.run(['cc','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie',str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
