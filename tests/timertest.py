#!/usr/bin/env python3
from pathlib import Path
import tempfile,subprocess,os
root=Path(__file__).resolve().parents[1]
s=(root/'src/user.c').read_text()
a=s.index('#define MAXTIMER 8'); b=s.index('/* ---------------------------------------------------------------- measurements',a)
code=r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#define wlog(...) ((void)0)
#define vlog(...) ((void)0)
static void *win_get(u16 h){return h==0x100?(void*)1:0;}
static u32 now_ms(void){return 123;}
static u8 ram[65536];
u8 *host_ptr(u16 s,u16 o,u16 n){assert(s==0x1000&&(u32)o+n<=65536);return ram+o;}
'''+s[a:b]+r'''
int main(void){
 wr16(0x1000,0,0);wr16(0x1000,2,0);wr16(0x1000,4,1000);wr16(0x1000,6,0);wr16(0x1000,8,0x100);
 assert(u_SetTimer(0x1000,0)!=0&&timers[0].used&&timers[0].hwnd==0x100&&timers[0].id==0&&timers[0].due==1123);
 wr16(0x1000,4,2000);assert(u_SetTimer(0x1000,0)!=0&&timers[0].due==2123&&!timers[1].used&&timers[0].id==0);
 wr16(0x1000,0,0);wr16(0x1000,2,0x100);assert(u_KillTimer(0x1000,0)&&!timers[0].used);assert(!u_KillTimer(0x1000,0));
 wr16(0x1000,2,0);wr16(0x1000,8,0);assert(u_SetTimer(0x1000,0)==0x100&&timers[0].id==0x100);
 wr16(0x1000,8,0x999);assert(!u_SetTimer(0x1000,0)&&!timers[1].used);
 wr16(0x1000,8,0x100);assert(u_SetTimer(0x1000,0)!=0&&timers[1].id==0);kill_timers(0x100);assert(!timers[1].used&&timers[0].used);
 puts("Window-owned timer zero, repeat/reset, windowless ID, invalid window and cleanup pass");return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.c').write_text(code)
 subprocess.run(['cc','-DW16_HOST','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
