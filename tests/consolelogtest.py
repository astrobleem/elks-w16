#!/usr/bin/env python3
"""Ensure W16 cannot block on a locked ELKS virtual-console output queue."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
code = (root / 'src/mem.c').read_text().split('void w16_graphics_active', 1)[1]
code = 'void w16_graphics_active' + code.split('/* Private prototype', 1)[0]
prefix = r'''
#include <assert.h>
#include <sys/stat.h>
#define MAJOR(dev) ((dev)>>8)
#define MINOR(dev) ((dev)&255)
#define TTY_MAJOR 4
#define DEV_TTY4 0x403
static int w16_pm, quiet_graphics_console, tty;
static int staterr, mode, dev;
static int fake_isatty(int fd){assert(fd==2);return tty;}
static int fake_fstat(int fd,struct stat *st)
{
    assert(fd==2);
    if(staterr)return -1;
    st->st_mode=mode;
    st->st_rdev=dev;
    return 0;
}
#define fstat fake_fstat
#define isatty fake_isatty
'''
test = r'''
int main(void)
{
    mode=S_IFCHR; tty=1;
    for (int i=0;i<4;i++) {
        dev=0x400+i; w16_graphics_active(1); assert(quiet_graphics_console);
        w16_graphics_active(0); assert(!quiet_graphics_console);
    }
    dev=0x4fe; w16_graphics_active(1); assert(quiet_graphics_console);
    dev=0x440; w16_graphics_active(1); assert(!quiet_graphics_console); /* RM serial */
    w16_pm=1; w16_graphics_active(1); assert(quiet_graphics_console); /* prior PM rule */
    tty=0; mode=S_IFREG; dev=0x400;
    w16_graphics_active(1); assert(!quiet_graphics_console); /* file stays live */
    staterr=1; w16_graphics_active(1); assert(!quiet_graphics_console);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    c = Path(tmp) / 'consolelog.c'
    out = Path(tmp) / 'consolelog'
    c.write_text(prefix + code + test)
    subprocess.run(['cc','-Wall','-Wextra','-Werror',
                    '-fsanitize=address,undefined','-fno-pie','-no-pie',c,'-o',out],check=True)
    subprocess.run([out],check=True,env=dict(os.environ,ASAN_OPTIONS="detect_leaks=0"))
print('Locked virtual consoles are quiet; file and real-mode serial logs stay available')
