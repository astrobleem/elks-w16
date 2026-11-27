#!/usr/bin/env python3
"""Check native static-control line, tab and wrap placement without a server."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
preamble = r"""
#include <assert.h>
#include <string.h>
typedef int GR_SIZE, GR_WINDOW_ID;
#define GR_TFASCII 1
#define GR_TFTOP 2
struct wnd { int frame,w,h; unsigned long style; };
static int font_h=10,gdi_gc=7;
static struct { int x,y,n; char text[30]; } out[20];
static int used;
static void gdi_text_size(const char*s,int n,int*w,int*h,int*b)
{(void)s;*w=n;*h=10;*b=8;}
static void GrText(int wid,int gc,int x,int y,const char*s,int n,int f)
{
 assert(wid==3&&gc==7&&f==3&&used<20&&n<30);
 assert(!memchr(s,'\r',n)&&!memchr(s,'\n',n)&&!memchr(s,'\t',n));
 out[used].x=x;out[used].y=y;out[used].n=n;
 memcpy(out[used].text,s,n);out[used++].text[n]=0;
}
"""
cases = r"""
static void check(int i,int x,int y,const char*s)
{assert(i<used&&out[i].x==x&&out[i].y==y&&!strcmp(out[i].text,s));}
int main(void)
{
 struct wnd w={3,32,60,0};
 const char *s="A\r\n\tB\n\nC";
 gdi_static_text(&w,s,strlen(s),0);assert(used==3);
 check(0,0,0,"A");check(1,8,10,"B");check(2,0,30,"C");
 used=0;w.w=5;s="ABC DEF GH";
 gdi_static_text(&w,s,strlen(s),0);assert(used==3);
 check(0,0,0,"ABC");check(1,0,10,"DEF");check(2,0,20,"GH");
 used=0;w.w=20;s="AB\tCD\rX";
 gdi_static_text(&w,s,strlen(s),1);assert(used==3);
 check(0,5,0,"AB");check(1,13,0,"CD");check(2,9,10,"X");
 used=0;w.h=10;
 gdi_static_text(&w,s,strlen(s),2);assert(used==2);
 check(0,10,0,"AB");check(1,18,0,"CD");
 used=0;w.h=60;s="longword ABC";
 w.w=4;gdi_static_text(&w,s,strlen(s),0);assert(used==2);
 check(0,0,0,"longword");check(1,0,10,"ABC");
 used=0;w.h=3;gdi_static_text(&w,"A",1,0);assert(used==1);check(0,0,0,"A");
 used=0;w.style=0x80;gdi_list_text(&w,"Games\tWins\t1-5",12);assert(used==3);
 check(0,2,12,"Games");check(1,10,12,"Wins");check(2,18,12,"1-5");
 used=0;w.style=0;gdi_list_text(&w,"plain",11);assert(used==1);check(0,2,11,"plain");
 return 0;
}
"""
source = (root / 'src/statictext.c').read_text().replace('#include "wapi.h"', '')
with tempfile.TemporaryDirectory() as td:
    c = Path(td, "t.c")
    exe = Path(td, "test")
    c.write_text(preamble + source + cases)
    subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-pie", "-no-pie", str(c), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
print("Static labels: CR/LF, blank rows, tab stops, wrapping, alignment and vertical bounds passed")
