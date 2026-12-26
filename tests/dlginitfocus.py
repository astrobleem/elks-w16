#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os,re
root=pathlib.Path(__file__).resolve().parents[1]
u=(root/'src/user.c').read_text();h=(root/'src/wapi.h').read_text()
a=u.index('        if (it->style & WS_TABSTOP) {',u.index('static u16 run_dialog(struct dlg_tmpl *tmpl, struct dlg_stream *stream, const char *name, u16 procoff, u16 procseg, u16 hinst, int pixels, const char *text0, u16 owner, int modeless)\n{'))
b=u.index('\n    }\n    if(k!=tmpl->nitems)',a)
branch=u[a:b]
finish=re.search(r'^    if \(!pixels && htab\) hfocus = htab;$',u,re.M)[0]
defines='\n'.join(l for l in h.splitlines() if l.startswith(('#define WS_VISIBLE','#define WS_TABSTOP','#define WS_DISABLED','#define CTL_BUTTON'))) + '\n'
code='''#include "w16.h"
#include <assert.h>
#include <stdio.h>
'''+defines+'''
struct item {u32 style;u16 id;};
struct wnd {u16 hwnd,ctl,defid;};
static u16 select_default(const struct item *items,const u16 *classes,int count,int pixels)
{
    struct wnd dlg={0,0,1},*d=&dlg;
    u16 hfocus=0,htab=0;int k;
    for(k=0;k<count;k++){
        const struct item *it=&items[k];
        struct wnd window={(u16)(256+4*k),classes[k],0},*w=&window;
'''+branch+'''
    }
'''+finish+'''
    return hfocus;
}
int main(void)
{
    struct item t[4]={{WS_TABSTOP|WS_VISIBLE|WS_DISABLED,100},
      {WS_TABSTOP,101},{WS_TABSTOP|WS_VISIBLE,102},{WS_TABSTOP|WS_VISIBLE|1,1}};
    u16 cls[4]={0,0,0,CTL_BUTTON};
    int a,b,c,d;u32 flags[8]={0,WS_DISABLED,WS_VISIBLE,WS_VISIBLE|WS_DISABLED,
        WS_TABSTOP,WS_TABSTOP|WS_DISABLED,WS_TABSTOP|WS_VISIBLE,WS_TABSTOP|WS_VISIBLE|WS_DISABLED};
    assert(select_default(t,cls,4,0)==264);
    assert(select_default(t,cls,4,1)==268);
    assert(select_default(t,cls,2,0)==256); /* unchanged legacy fallback */
    for(a=0;a<8;a++)for(b=0;b<8;b++)for(c=0;c<8;c++)for(d=0;d<8;d++){
        int codes[4]={a,b,c,d},first=-1,valid=-1,i;
        for(i=0;i<4;i++){
            t[i].style=flags[codes[i]];
            if(codes[i]>=4&&first<0)first=i;
            if(codes[i]==6&&valid<0)valid=i;
        }
        assert(select_default(t,cls,4,0)==(valid>=0?256+4*valid:first>=0?256+4*first:0));
        assert(select_default(t,cls,4,1)==(first>=0?256+4*first:0));
    }
    puts("4096 initial focus permutations and synthetic MessageBox fallback passed");return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);(p/'t.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
