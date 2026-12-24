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
#include <errno.h>
#include <stdarg.h>
/* Inject a real kernel open() refusal after guest path validation, without
 * exhausting or exposing the host's own descriptor table. */
static int injected_open_error;
int __real_open(const char *,int,...);
int __wrap_open(const char *path,int flags,...)
{
    mode_t mode=0;
    if(injected_open_error){errno=injected_open_error;injected_open_error=0;return -1;}
    if(flags&O_CREAT){va_list ap;va_start(ap,flags);mode=(mode_t)va_arg(ap,int);va_end(ap);}
    return __real_open(path,flags,mode);
}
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
static void raw(u16 ax,u16 bx,u16 cx,u16 ds,u16 dx,u16 flags)
{
    wr16(frame,R_AX,ax);wr16(frame,R_BX,bx);wr16(frame,R_CX,cx);
    wr16(frame,R_DS,ds);wr16(frame,R_DX,dx);wr16(frame,R_FL,flags|0x200);
    w16_int21_dispatch();
}
static void call(u16 ax,u16 bx,u16 ds,u16 dx,u16 flags)
{raw(ax,bx,0,ds,dx,flags);}
static void error(u16 code,u16 detail,u16 locus)
{
    call(0x5900,0,0,0,1);
    assert(!(rd16(frame,R_FL)&1));
    if(rd16(frame,R_AX)!=code||rd16(frame,R_BX)!=detail||rd16(frame,R_CX)!=locus*256u)
        fprintf(stderr,"DOS AH59 expected %u/%04x/%u, actual %u/%04x/%u\n",
                code,detail,locus,rd16(frame,R_AX),rd16(frame,R_BX),rd16(frame,R_CX)>>8);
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
static void exhausted_open(void)
{
    struct stat st;u16 h;int errors[]={EMFILE,ENFILE},i;
    /* A live guest handle and the existing file survive either the process
     * descriptor limit or the kernel-wide file-table limit. */
    h=open_guest("OWNED.DAT",0,0);assert(h==5);
    for(i=0;i<2;i++){
        injected_open_error=errors[i];
        assert(open_guest("OWNED.DAT",0,0)==0xffff&&!injected_open_error);
        error(4,0x0d04,2);io(h,0x0042);
        injected_open_error=errors[i];
        assert(open_guest("OWNED.DAT",0,1)==0xffff&&!injected_open_error);
        error(4,0x0d04,2);
        assert(!stat("OWNED.DAT",&st)&&st.st_size==3);
        injected_open_error=errors[i];
        assert(open_guest("UNCREATED.DAT",0,1)==0xffff&&!injected_open_error);
        error(4,0x0d04,2);assert(stat("UNCREATED.DAT",&st)<0&&errno==ENOENT);
        fcopy_out(data,0,"OWNED.DAT",10);wr16(args,0,0);wr16(args,2,64);
        wr16(args,4,data);wr16(args,6,0);wr16(args,8,data);
        injected_open_error=errors[i];
        assert(k_OpenFile(args,0)==0xffff&&!injected_open_error);
        assert(rd16(data,66)==4);error(4,0x0d04,2);
    }
    assert(!close_guest(h));h=open_guest("OWNED.DAT",0,0);assert(h==5);
    assert(!close_guest(h));assert(!stat("OWNED.DAT",&st)&&st.st_size==3);
}
static u16 write_guest(u16 handle)
{
    fcopy_out(data,0,"ABC",3);
    wr16(args,0,3);wr16(args,2,0);wr16(args,4,data);wr16(args,6,handle);
    return k_lwrite(args,0);
}
static u32 seek_guest(u16 h,i32 pos,u16 whence)
{
    wr16(args,0,whence);wr32(args,2,(u32)pos);wr16(args,6,h);
    return k_llseek(args,0);
}
static void seek_dos(u16 h,int whence,i32 offset,u32 expected)
{
    raw(0x4200|whence,h,(u16)((u32)offset>>16),0,(u16)offset,1);
    assert(!(rd16(frame,R_FL)&1));
    assert((((u32)rd16(frame,R_DX)<<16)|rd16(frame,R_AX))==expected);
}
static void xfer_dos(u16 fn,u16 h,u16 seg,u16 off,u16 count,u16 expected)
{
    raw(fn,h,count,seg,off,1);
    assert(!(rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==expected);
}
static void mixed_io(void)
{
    u16 h,large;int fd,nfd;struct stat st;char b[6];
    h=open_guest("MIXIO.DAT",0,1);assert(h==5);
    assert(write_guest(h)==3);
    seek_dos(h,0,0,0);xfer_dos(0x3f00,h,data,0,3,3);
    fcopy_in(b,data,0,3);assert(!memcmp(b,"ABC",3));
    seek_dos(h,2,-1,2);
    fcopy_out(data,0,"ZFGH",4);xfer_dos(0x4000,h,data,0,4,4);
    assert(seek_guest(h,0,1)==6);assert(!seek_guest(h,0,0));
    wr16(args,0,6);wr16(args,2,0);wr16(args,4,data);wr16(args,6,h);
    assert(k_lread(args,0)==6);fcopy_in(b,data,0,6);assert(!memcmp(b,"ABZFGH",6));
    /* Grow in two bounded real operations; a DOS byte count of FFFF is
     * success, not a Win16 HFILE_ERROR when carry is clear. */
    seek_dos(h,0,0xfff0,0xfff0);xfer_dos(0x4000,h,0,0,0,0);
    seek_dos(h,0,0x10020,0x10020);xfer_dos(0x4000,h,0,0,0,0);
    assert(seek_guest(h,0,2)==0x10020);
    assert(!seg_alloc(4096,&large));fzero(large,0,0xffff);wr8(large,0xffff,0x7c);
    seek_dos(h,0,0,0);xfer_dos(0x3f00,h,large,0,0xffff,0xffff);
    fcopy_in(b,large,0,6);assert(!memcmp(b,"ABZFGH",6));
    assert(!rd8(large,6)&&!rd8(large,0xfffe)&&rd8(large,0xffff)==0x7c);
    seg_free(large);
    assert(seek_guest(h,0,1)==0xffff);xfer_dos(0x3f00,h,0,0,0,0);
    seek_dos(h,0,0,0);bad(0x4000,h,5);error(5,0x0303,1);
    assert(seek_guest(h,0,2)==0x10020);
    raw(0x3f00,h,2,data,0xffff,0);assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==87);
    bad(0x4203,h,87);error(87,0x0704,1);
    xfer_dos(0x3e00,h,0,0,0,0);bad(0x3f00,h,6);assert(close_guest(h)==0xffff);
    assert(!stat("MIXIO.DAT",&st)&&st.st_size==0x10020);
    h=open_guest("MIXIO.DAT",0,0);assert(h==5);
    raw(0x4000,h,1,data,0,0);assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==5);
    assert(!close_guest(h));bad(0x4200,h,6);
    h=open_guest("MIXIO.DAT",1,0);assert(h==5);
    raw(0x3f00,h,1,data,0,0);assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==5);
    assert(!close_guest(h));
    /* A raw host descriptor is not accessible by its numeric value. */
    fd=open("NATIVE.DAT",O_RDWR|O_CREAT|O_EXCL,0600);assert(fd>=0&&write(fd,"OWN",3)==3);
    nfd=fcntl(fd,F_DUPFD,19);assert(nfd>=19&&lseek(nfd,0,SEEK_SET)==0);
    raw(0x4000,nfd,1,data,0,0);assert((rd16(frame,R_FL)&1)&&rd16(frame,R_AX)==6);
    assert(lseek(nfd,0,SEEK_CUR)==0&&read(nfd,b,3)==3&&!memcmp(b,"OWN",3));
    assert(!close(nfd)&&!close(fd));bad(0x3f00,0x4000,6);bad(0x3e00,0x4000,6);
    bad(0x3f00,1,6);bad(0x4200,2,6);bad(0x3e00,3,6);
    assert(!unlink("NATIVE.DAT")&&!unlink("MIXIO.DAT"));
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
    h=open_guest("OWNED.DAT",0,1);assert(h==5);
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
    exhausted_open();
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
    mixed_io();
    /* A new task does not inherit prior DOS errors or file identities. */
    files_shutdown();dos_init();error(0,0,0);
    assert(files_device_info(h,&d)==6);
    assert(!unlink("ESCAPE.DAT")&&!unlink("OWNED.DAT"));
    seg_free(data);seg_free(args);seg_free(frame);
    puts("DOS AH44/AH59: native file failures, ENFILE/EMFILE mapping, sticky errors, shared Win16/DOS handles, 32-bit seeks, 65535-byte read, access mode, refusal, reset and confinement passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'test.c').write_text(pre+dispatcher+post)
    subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror',
        '-fsanitize=address,undefined','-fno-pie','-no-pie','-Wl,--wrap=open','-I'+str(root/'src'),
        str(d/'test.c'),str(root/'src/files.c'),str(root/'src/session.c'),
        str(root/'src/mem.c'),'-o',str(d/'test')],check=True)
    subprocess.run([str(d/'test')],cwd=d,check=True,
                   env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
