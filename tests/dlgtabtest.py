#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os,re
root=pathlib.Path(__file__).resolve().parents[1]
u=(root/'src/user.c').read_text();h=(root/'src/wapi.h').read_text()
helper=re.search(r'static struct wnd \*dialog_tab_item\(u16 parent,struct wnd \*ctl,u16 prev\)\n\{.*?\n\}',u,re.S)[0]
a=u.index('        if(m.wp==9){',u.index('static void dialog_message('));b=u.index('\n        {struct wnd *e=win_get(focus_hwnd);',a)
branch=u[a:b].replace('            break;\n        }','            return;\n        }')
wrapper=re.search(r'u32 u_GetNextDlgTabItem\(u16 ss,u16 ap\)\n\{.*?\n\}',u,re.S)[0]
defines='\n'.join(l for l in h.splitlines() if l.startswith(('#define WS_TABSTOP','#define WS_DISABLED'))) + '\n'
code='''#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
'''+defines+'''
#define MAXWIN 8
#define HWND_BASE 256u
#define MWKMOD_SHIFT 1
struct wnd {u16 hwnd,parent,frame;u32 order,style;int used,visible;};
static struct wnd wins[MAXWIN];
static u16 focus_hwnd,key_mods,painted[2],npaint,nfocus,focusframe;
static struct wnd *win_get(u16 h){unsigned n=(h-HWND_BASE)/4u;return n<MAXWIN&&wins[n].used&&wins[n].hwnd==h?&wins[n]:0;}
static void GrSetFocus(u16 f){++nfocus;focusframe=f;}
static void paint_control(struct wnd*w){assert(npaint<2);painted[npaint++]=w->hwnd;}
'''+helper+'''
static u16 args[3];
#undef AW
#define AW(x) ((void)ss,args[(x)/2])
'''+wrapper+'''
static void tab(struct wnd*d,int pixels)
{
    struct {u16 wp;}m={9};npaint=nfocus=0;
'''+branch+'''
}
/* Independent caller oracle: sort creation positions conceptually, then
 * visit the next eligible sibling in that cyclic order. */
static struct wnd *by_order(unsigned order)
{
    unsigned k;for(k=0;k<MAXWIN;k++)if(wins[k].order==order)return &wins[k];return 0;
}
static struct wnd *oracle(struct wnd*start,int rev)
{
    unsigned j;for(j=1;j<=4;j++){
        unsigned order=1+((start->order-1+(rev?4-j:j))%4);
        struct wnd*w=by_order(order);
        if(w->used&&w->parent==wins[0].hwnd&&w->visible&&(w->style&WS_TABSTOP)&&!(w->style&WS_DISABLED))return w;
    }return 0;
}
int main(void)
{
    unsigned a,b,c,d,mask,j,rev,k;unsigned cases=0;
    for(k=0;k<MAXWIN;k++){wins[k].hwnd=HWND_BASE+4*k;wins[k].frame=10+k;}
    wins[0].used=1;wins[0].visible=1;
    for(a=1;a<=4;a++)for(b=1;b<=4;b++)for(c=1;c<=4;c++)for(d=1;d<=4;d++){
        if(a==b||a==c||a==d||b==c||b==d||c==d)continue;
        wins[1].order=a;wins[2].order=b;wins[3].order=c;wins[4].order=d;
        for(mask=0;mask<4096;mask++){
            for(k=1;k<=4;k++){
                unsigned f=(mask>>(3*(k-1)))&7;
                wins[k].used=1;wins[k].parent=wins[0].hwnd;wins[k].visible=!!(f&1);
                wins[k].style=(f&2?WS_TABSTOP:0)|(f&4?WS_DISABLED:0);
            }
            for(j=1;j<=4;j++)for(rev=0;rev<2;rev++){
                struct wnd*want=oracle(&wins[j],rev);focus_hwnd=wins[j].hwnd;key_mods=rev?MWKMOD_SHIFT:0;
                args[0]=rev;args[1]=focus_hwnd;args[2]=wins[0].hwnd;
                assert(u_GetNextDlgTabItem(0,0)==(want?want->hwnd:focus_hwnd));
                tab(&wins[0],0);
                assert(focus_hwnd==(want?want->hwnd:wins[j].hwnd));
                assert(npaint==!!want&&nfocus==!!want);
                if(want)assert(painted[0]==want->hwnd&&focusframe==want->frame);
                cases++;
            }
        }
    }
    for(k=1;k<=4;k++){wins[k].used=1;wins[k].visible=1;wins[k].style=WS_TABSTOP;wins[k].order=5-k;}
    focus_hwnd=wins[1].hwnd;key_mods=0;tab(&wins[0],1);
    assert(focus_hwnd==wins[2].hwnd&&nfocus==1&&npaint==2&&painted[0]==wins[1].hwnd&&painted[1]==wins[2].hwnd);
    focus_hwnd=wins[1].hwnd;key_mods=MWKMOD_SHIFT;tab(&wins[0],1);
    assert(focus_hwnd==wins[4].hwnd&&npaint==2&&painted[0]==wins[1].hwnd&&painted[1]==wins[4].hwnd);
    /* Foreign/current and invalid API cases retain legacy handling. */
    wins[7].used=1;wins[7].parent=0;focus_hwnd=wins[7].hwnd;key_mods=0;
    args[0]=0;args[1]=focus_hwnd;args[2]=wins[0].hwnd;assert(u_GetNextDlgTabItem(0,0)==0);
    tab(&wins[0],0);assert(focus_hwnd==wins[1].hwnd&&npaint==1);
    assert(u_GetNextDlgTabItem(0,0xffff)==0);
    printf("%u resource Tab directions and slot permutations; legacy MessageBox/foreign paths passed\\n",cases);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);(p/'t.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
