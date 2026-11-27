#!/usr/bin/env python3
"""Exercise Win16 ValidateRect against the runtime's single dirty box."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
user = (root / 'src/user.c').read_text()
bounds = user.split('static int valid_coords(u16 seg, u16 off, u16 bytes)\n{', 1)[1].split('\n}', 1)[0]
validate = user[user.index('static void validate_update('):user.index('/* Resource images share')]
code = r"""
#include <assert.h>
#include <stdint.h>
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t i16;
struct wnd { i16 ul,ut,ur,ub; int invalid,erase; };
static struct wnd w;
static u16 stack[3], rect[4];
static struct wnd *win_get(u16 hwnd){ return hwnd==1 ? &w : 0; }
static u16 rd16(u16 seg,u16 off){
 assert(seg==1 && off>=4 && off<=10); return rect[(off-4)/2];
}
#define AW(n) stack[(n)/2]
static int valid_coords(u16 seg,u16 off,u16 bytes)
{""" + bounds + '\n}\n' + validate + r"""
static void reset(void){ w=(struct wnd){10,20,60,70,1,1}; }
static int apply(int l,int t,int r,int b){
 rect[0]=l;rect[1]=t;rect[2]=r;rect[3]=b;
 return u_ValidateRect(0,0);
}
int main(void){
 stack[0]=4;stack[1]=stack[2]=1;
 reset();assert(apply(0,15,70,30)&&w.ut==30&&w.invalid&&w.erase);
 assert(apply(0,0,20,80)&&w.ul==20&&w.invalid&&w.erase);
 assert(apply(50,10,70,90)&&w.ur==50&&w.invalid&&w.erase);
 assert(apply(0,60,80,90)&&w.ub==60&&w.invalid&&w.erase);
 assert(apply(30,35,40,50)&&w.ul==20&&w.ut==30&&w.ur==50&&w.ub==60);
 assert(apply(0,0,21,31)&&w.ul==20&&w.ut==30);
 assert(apply(-100,30,100,60)&&!w.invalid&&!w.erase);
 reset();assert(apply(-10,-10,4,4)&&w.invalid&&w.ul==10);
 assert(apply(15,30,11,60)&&w.invalid&&w.ul==10);
 stack[0]=0xfffa;assert(!u_ValidateRect(0,0)&&w.invalid);
 stack[0]=12;stack[1]=0xffff;assert(!u_ValidateRect(0,0)&&w.invalid);
 stack[0]=stack[1]=0;assert(!u_ValidateRect(0,0xfffc)&&w.invalid);
 stack[2]=2;assert(!u_ValidateRect(0,0)&&w.invalid);
 stack[2]=1;assert(u_ValidateRect(0,0)&&!w.invalid&&!w.erase);
 assert(u_ValidateRect(0,0));
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    source = p / 'test.c'
    source.write_text(code)
    subprocess.run(['cc', '-std=c99', '-fsanitize=address,undefined',
                    '-fno-pie', '-no-pie', str(source), '-o', str(p / 'test')], check=True)
    subprocess.run([str(p / 'test')], check=True,
                   env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
print('ValidateRect: full and edge removal, conservative repaint, and exact invalid-input checks passed')
