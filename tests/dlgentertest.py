#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os,re
root=pathlib.Path(__file__).resolve().parents[1]
u=(root/'src/user.c').read_text();h=(root/'src/wapi.h').read_text()
start=u.index('        if (m.wp == 0x0D) {',u.index('static void dialog_message('))
end=u.index(' else if (m.wp == 0x1B)',start)
branch=u[start:end]
defines='\n'.join(l for l in h.splitlines() if l.startswith(('#define WM_KEYDOWN','#define WM_SYSKEYDOWN','#define CTL_','#define WS_DISABLED'))) + '\n'
code='''#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
'''+defines+re.search(r'^#define BUTTON_TYPE.*$',u,re.M)[0]+'''
typedef unsigned GR_WINDOW_ID;
'''+re.search(r'struct wnd \{.*?\n\};',h,re.S)[0]+'''
static struct wnd dialog,focus;
static u16 focus_hwnd,chosen;
static struct wnd *win_get(u16 h){return h==focus.hwnd?&focus:0;}
static void dlg_command(struct wnd*w,u16 id){assert(w==&dialog);chosen=id;}
static u16 enter(int pixels,u16 msg)
{
    struct {u16 wp,msg;}m={13,msg};struct wnd*d=&dialog;
    chosen=0;
'''+branch+'''
    return chosen;
}
int main(void)
{
    int k;
    dialog.hwnd=0x100;dialog.defid=1;focus.hwnd=0x104;focus.parent=dialog.hwnd;
    focus.ctl=CTL_BUTTON;focus.visible=1;focus.id=2;focus_hwnd=focus.hwnd;
    for(k=0;k<16;k++){
        focus.style=k;
        assert(enter(0,WM_KEYDOWN)==(k<2?2:1));
        /* Existing synthetic MessageBox behavior remains exactly intact. */
        assert(enter(1,WM_KEYDOWN)==2);
    }
    focus.style=0;
    assert(enter(0,WM_KEYDOWN)==2);
    assert(enter(0,WM_SYSKEYDOWN)==1);
    focus.style=WS_DISABLED;assert(enter(0,WM_KEYDOWN)==1&&enter(1,WM_KEYDOWN)==1);
    focus.style=0;focus.visible=0;assert(enter(0,WM_KEYDOWN)==1&&enter(1,WM_KEYDOWN)==1);
    focus.visible=1;focus.parent=0x200;assert(enter(0,WM_KEYDOWN)==1);
    focus.parent=dialog.hwnd;focus_hwnd=0;assert(enter(0,WM_KEYDOWN)==1);
    focus_hwnd=focus.hwnd;focus.ctl=CTL_EDIT;assert(enter(0,WM_KEYDOWN)==1);
    focus.ctl=CTL_BUTTON;focus.procseg=0x1234;assert(enter(0,WM_KEYDOWN)==1);
    focus.procseg=0;focus.procoff=0x1234;assert(enter(0,WM_KEYDOWN)==1);
    puts("Standard dialog focused Return, other controls, custom routing and MessageBox defaults passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);(p/'t.c').write_text(code)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
