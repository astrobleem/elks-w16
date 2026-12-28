#!/usr/bin/env python3
"""The real ordinary USER and KEYBOARD handlers, with inert Nano-X window calls."""
import pathlib,re,subprocess,tempfile,os
root=pathlib.Path(__file__).resolve().parents[1]
u=(root/'src/user.c').read_text();h=(root/'src/wapi.h').read_text()
def fn(name):
    m=re.search(r'^(?:static )?(?:struct wnd \*|u32 |int )'+name+r'\([^;{}]*\)\s*\{',u,re.M)
    assert m,name
    i=u.index('{',m.start());n=1;j=i+1
    while n:n+=(u[j]=='{')-(u[j]=='}');j+=1
    return u[m.start():j]+'\n'
code=r"""
#include "w16.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
typedef unsigned GR_WINDOW_ID;
typedef struct { GR_WINDOW_ID wid,parent; } GR_WINDOW_INFO;
#define CLASS_MDICLIENT (-2)
"""+'\n'.join(l for l in h.splitlines() if l.startswith(('#define MAXWIN','#define HWND_BASE','#define WS_')))+'\n'
code+=re.search(r'struct wnd \{.*?\n\};',h,re.S)[0]+r"""
static struct wnd wins[MAXWIN];
static unsigned moves,repaint,lastpar,lastx,lasty,fail;static GR_WINDOW_INFO ni;
static void GrReparentWindow(unsigned wid,unsigned parent,int x,int y){
    moves++;lastpar=parent;lastx=x;lasty=y;
    if(!fail){ni.wid=wid;ni.parent=parent;}
}
static void GrGetWindowInfo(unsigned wid,GR_WINDOW_INFO*i){assert(wid==ni.wid);*i=ni;}
static void win_invalidate_all(struct wnd*w,int erase){assert(w->used&&erase);repaint++;}
"""
code+=''.join(fn(x) for x in ('win_get','window_child_of','u_GetParent','u_SetParent','u_GetNextDlgGroupItem'))
code+=r"""
u32 u_GlobalAddAtom(u16,u16),u_GlobalFindAtom(u16,u16),u_GlobalDeleteAtom(u16,u16),u_GlobalGetAtomName(u16,u16),k_ToAscii(u16,u16);
extern int host_live;
static u16 ss,buf,keys;
static void arg(u16 o,u16 v){wr16(ss,o,v);}
static void node(int slot,u16 parent,u32 order,u32 style,int visible){
    struct wnd*w=&wins[slot];memset(w,0,sizeof(*w));w->used=1;w->visible=visible;
    w->hwnd=HWND_BASE+4*slot;w->parent=parent;w->order=order;w->style=style;
    w->frame=100+slot*2;w->client=w->frame+1;w->x=3;w->y=5;
}
static u16 group(int slot,int prev){
    arg(0,prev);arg(2,slot<0?0:wins[slot].hwnd);arg(4,wins[0].hwnd);
    return u_GetNextDlgGroupItem(ss,0);
}
static void group_tests(void){
    node(0,0,1,0,1);
    /* Interleaved table slots must not define tab/creation order. */
    node(4,wins[0].hwnd,2,WS_GROUP,1);
    node(1,wins[0].hwnd,3,0,1);
    node(5,wins[0].hwnd,4,WS_DISABLED,1);
    node(2,wins[0].hwnd,5,WS_GROUP,0);
    node(6,wins[0].hwnd,6,0,1);
    node(3,wins[0].hwnd,7,0,1);
    node(7,0,8,0,1);
    assert(group(4,0)==wins[1].hwnd&&group(1,0)==wins[4].hwnd);
    assert(group(4,1)==wins[1].hwnd&&group(1,1)==wins[4].hwnd);
    assert(group(5,0)==wins[4].hwnd&&group(5,1)==wins[1].hwnd);
    assert(group(2,0)==wins[6].hwnd&&group(2,1)==wins[3].hwnd);
    assert(group(6,0)==wins[3].hwnd&&group(3,0)==wins[6].hwnd);
    assert(group(6,1)==wins[3].hwnd&&group(3,1)==wins[6].hwnd);
    assert(group(-1,0)==wins[4].hwnd&&group(-1,1)==wins[3].hwnd&&!group(7,0));
    wins[3].visible=0;wins[6].style|=WS_DISABLED;
    assert(group(6,0)==wins[6].hwnd);
}
static void parent_tests(void){
    memset(wins,0,sizeof(wins));node(0,0,1,0,1);node(1,0,2,0,1);
    node(2,wins[0].hwnd,3,WS_CHILD,1);node(3,wins[2].hwnd,4,WS_CHILD,1);
    ni.wid=wins[2].frame;ni.parent=wins[0].client;
    arg(0,wins[1].hwnd);arg(2,wins[2].hwnd);
    fail=1;assert(!u_SetParent(ss,0)&&moves==1&&repaint==0&&wins[2].parent==wins[0].hwnd);
    fail=0;assert(u_SetParent(ss,0)==wins[0].hwnd&&moves==2&&repaint==3);
    assert(lastpar==wins[1].client&&lastx==3&&lasty==5&&ni.parent==lastpar);
    assert(u_SetParent(ss,0)==wins[1].hwnd&&moves==2);
    arg(0,wins[2].hwnd);assert(u_GetParent(ss,0)==wins[1].hwnd);
    arg(0,wins[3].hwnd);assert(!u_SetParent(ss,0)&&moves==2); /* descendant */
    arg(0,wins[2].hwnd);assert(!u_SetParent(ss,0)&&moves==2); /* self */
    arg(0,wins[0].hwnd);arg(2,wins[1].hwnd);assert(!u_SetParent(ss,0)&&moves==2); /* top-level */
}
static u16 getname(u16 a,u16 n){
    arg(0,n);arg(2,1);arg(4,buf);arg(6,a);return u_GlobalGetAtomName(ss,0);
}
static void atom_tests(void){
    u16 a;
    fcopy_out(buf,0,"MixedCase",10);arg(0,0);arg(2,buf);a=u_GlobalAddAtom(ss,0);assert(a>=0xc000);
    memset(host_ptr(buf,0,16),0x5a,16);
    assert(getname(a,16)==9&&!strcmp((char*)host_ptr(buf,1,10),"MixedCase"));
    assert(rd8(buf,0)==0x5a&&rd8(buf,11)==0x5a);
    assert(getname(a,5)==4&&!strcmp((char*)host_ptr(buf,1,5),"Mixe")&&rd8(buf,6)=='C');
    assert(getname(42,16)==3&&!strcmp((char*)host_ptr(buf,1,4),"#42"));
    assert(getname(0xbfff,16)==6&&!strcmp((char*)host_ptr(buf,1,7),"#49151"));
    assert(!getname(a,1)&&!rd8(buf,1));wr8(buf,1,0x5a);
    assert(!getname(0,16)&&rd8(buf,1)==0x5a&&!getname(a,0));
    arg(0,a);assert(!u_GlobalDeleteAtom(ss,0));assert(!getname(a,16));
    session_shutdown();
}
static void ascii_case(u16 vk,u16 scan,unsigned mods,int want){
    fzero(keys,0,256);wr8(keys,0x10,(mods&1)?0x80:0);wr8(keys,0x11,(mods&2)?0x80:0);
    wr8(keys,0x12,(mods&4)?0x80:0);wr8(keys,0x14,(mods&8)?1:0);
    wr32(buf,2,0x5a5aa5a5UL);
    arg(0,0);arg(2,2);arg(4,buf);arg(6,0);arg(8,keys);arg(10,scan);arg(12,vk);
    assert(k_ToAscii(ss,0)==(want>=0));
    assert(rd16(buf,2)==(want>=0?(u16)want:0xa5a5)&&rd16(buf,4)==0x5a5a);
}
static void keyboard_tests(void){
    int i;static const char shifted[]=")!@#$%^&*(";
    for(i=0;i<26;i++){
       ascii_case('A'+i,0,0,'a'+i);ascii_case('A'+i,0,1,'A'+i);
       ascii_case('A'+i,0,8,'A'+i);ascii_case('A'+i,0,9,'a'+i);
       ascii_case('A'+i,0,2,1+i);ascii_case('A'+i,0,3,1+i);
       ascii_case('A'+i,0x8000,0,-1);
    }
    for(i=0;i<10;i++){ascii_case('0'+i,0,0,'0'+i);ascii_case('0'+i,0,1,shifted[i]);ascii_case(0x60+i,0,0,'0'+i);}
    ascii_case(0xba,0,0,';');ascii_case(0xba,0,1,':');
    ascii_case(0xdc,0,0,'\\');ascii_case(0xdc,0,1,'|');
    ascii_case(0xdb,0,2,27);ascii_case(0x20,0,2,0);ascii_case('6',0,3,30);
    ascii_case(8,0,2,127);ascii_case('F',0,4,'f');ascii_case(0x70,0,0,-1);
    ascii_case('A',0,6,-1);ascii_case(0x61,0,4,-1);
}
int main(void){
    assert(!seg_alloc(2,&ss)&&!seg_alloc(32,&buf)&&!seg_alloc(16,&keys));
    group_tests();parent_tests();atom_tests();keyboard_tests();
    seg_free(ss);seg_free(buf);seg_free(keys);assert(!host_live);
    puts("ordinary USER group order, native-parent handoff, atom spelling and US keyboard state passed");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d);(d/'t.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie',
        '-I'+str(root/'src'),str(d/'t.c'),str(root/'src/mem.c'),str(root/'src/session.c'),str(root/'src/keyscan.c'),'-o',str(d/'t')],check=True)
    subprocess.run([str(d/'t')],check=True,cwd=d,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
