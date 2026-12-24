#!/usr/bin/env python3
"""Exercise the actual guest INT 21h dispatcher and confined file services."""
from pathlib import Path
import os
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
kernel=(root/'src/kernel.c').read_text()
dispatcher=kernel[kernel.index('#define R_AX 0'):]
pre=r'''
#include "w16.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
u16 w16_app_ss,w16_app_sp,w16_exit_code;
int opt_strict_dos;
static u16 dos_vectors[32];
static struct {u8 vec;u16 off,seg;} vtab[8];
static int nvtab;
void w16_exit16(u16 code){(void)code;abort();}
u32 k_lopen(u16,u16),k_lcreat(u16,u16),k_lclose(u16,u16),k_lread(u16,u16),k_lwrite(u16,u16),k_llseek(u16,u16),k_OpenFile(u16,u16);
'''
post=r'''
static u16 frame,args,data;
static void call(u16 ax,u16 bx,u16 ds,u16 dx,u16 flags)
{
    wr16(frame,R_AX,ax);wr16(frame,R_BX,bx);wr16(frame,R_CX,0);
    wr16(frame,R_DS,ds);wr16(frame,R_DX,dx);wr16(frame,R_FL,flags|0x200);
    w16_int21_dispatch();
}
static void error(u16 code,u16 detail,u16 locus)
{
    call(0x5900,0,0,0,1);
    assert(!(rd16(frame,R_FL)&1));
    assert(rd16(frame,R_AX)==code&&rd16(frame,R_BX)==detail&&rd16(frame,R_CX)==locus*256u);
}
static void io(u16 handle,u16 info)
{
    call(0x4400,handle,0,0,1);
    assert(!(rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==info&&rd16(frame,R_DX)==info);
}
static void bad(u16 fn,u16 handle,u16 code)
{
    call(fn,handle,0,0,0);
    assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==code);
}
static u16 open_guest(const char *name,u16 mode,int create)
{
    fcopy_out(data,0,name,strlen(name)+1);
    wr16(args,0,mode);wr16(args,2,0);wr16(args,4,data);
    return create?k_lcreat(args,0):k_lopen(args,0);
}
static u16 close_guest(u16 handle){wr16(args,0,handle);return k_lclose(args,0);}
static u16 write_guest(u16 handle)
{
    fcopy_out(data,0,"ABC",3);
    wr16(args,0,3);wr16(args,2,0);wr16(args,4,data);wr16(args,6,handle);
    return k_lwrite(args,0);
}
int main(void)
{
    u16 h,d;char b[4]={0};int fd;
    assert(!seg_alloc(32,&frame)&&!seg_alloc(16,&args)&&!seg_alloc(32,&data));
    w16_app_ss=frame;w16_app_sp=0;dos_init();
    error(0,0,0);
    io(1,0x0082);io(2,0x0082);
    bad(0x4400,0,6);bad(0x4400,3,6);bad(0x4400,4,6);bad(0x4400,5,6);
    error(6,0x0704,1);
    assert(open_guest("MISS/NO.DAT",0,0)==0xffff);error(3,0x0803,2);
    assert(open_guest("MISSING.DAT",0,0)==0xffff);error(2,0x0803,2);error(2,0x0803,2);
    call(0x3000,0,0,0,1);error(2,0x0803,2);
    call(0x0e00,0,0,2,1);assert(rd16(frame,R_FL)&1);error(2,0x0803,2);
    assert(open_guest("MISSING.DAT",3,0)==0xffff);error(12,0x0704,1);
    assert(close_guest(0x7fff)==0xffff);error(6,0x0704,1);
    h=open_guest("OWNED.DAT",0,1);assert(h>=0x4000&&h!=0xffff);
    io(h,0x0042);error(6,0x0704,1);
    assert(write_guest(h)==3);io(h,2);
    assert(!close_guest(h));bad(0x4400,h,6);error(6,0x0704,1);
    h=open_guest("OWNED.DAT",0,0);assert(h!=0xffff);io(h,0x0042);
    assert(write_guest(h)==0xffff);error(5,0x0303,1);io(h,0x0042);
    assert(!close_guest(h));error(5,0x0303,1);
    h=open_guest("OWNED.DAT",1,0);assert(h!=0xffff);
    wr16(args,0,3);wr16(args,2,0);wr16(args,4,data);wr16(args,6,h);
    assert(k_lread(args,0)==0xffff);error(5,0x0303,1);assert(!close_guest(h));
    fd=open("OWNED.DAT",O_RDONLY);assert(fd>=0&&read(fd,b,3)==3&&!close(fd));
    assert(!memcmp(b,"ABC",3));
    assert(!chmod("OWNED.DAT",0400));
    assert(open_guest("OWNED.DAT",2,0)==0xffff);error(5,0x0303,2);
    assert(open_guest("OWNED.DAT",0,1)==0xffff);error(5,0x0303,2);
    assert(!chmod("OWNED.DAT",0600));
    assert(!symlink("OWNED.DAT","ESCAPE.DAT"));
    assert(open_guest("ESCAPE.DAT",0,0)==0xffff);error(5,0x0303,2);
    assert(open_guest("../OUT.DAT",0,1)==0xffff);error(5,0x0303,2);
    h=open_guest("OWNED.DAT",2,0);assert(h!=0xffff);
    wr16(args,0,3);wr16(args,2,65535);wr16(args,4,data);wr16(args,6,h);
    assert(k_lread(args,0)==0xffff);error(87,0x0704,1);
    assert(!close_guest(h));
    fcopy_out(data,0,"MISSING.DAT",12);call(0x4300,0,data,0,0);
    assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==2);error(2,0x0803,2);
    bad(0x4401,1,1);error(1,0x0704,1);
    bad(0x5900,1,1);error(1,0x0704,1);
    /* A new task does not inherit prior DOS errors or file identities. */
    files_shutdown();dos_init();error(0,0,0);
    assert(files_device_info(h,&d)==6);
    assert(!unlink("ESCAPE.DAT")&&!unlink("OWNED.DAT"));
    seg_free(data);seg_free(args);seg_free(frame);
    puts("DOS AH44/AH59: native file failures, sticky errors, measured fields, real devices, refusal, reset and confinement passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'test.c').write_text(pre+dispatcher+post)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror',
        '-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(root/'src'),
        str(d/'test.c'),str(root/'src/files.c'),str(root/'src/session.c'),
        str(root/'src/mem.c'),'-o',str(d/'test')],check=True)
    subprocess.run([str(d/'test')],cwd=d,check=True,
                   env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
