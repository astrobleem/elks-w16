#!/usr/bin/env python3
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[1];s=(root/'src/user.c').read_text();h=(root/'src/wapi.h').read_text()
def extract(name):
 m=re.search(r'^static (?:int|u8|void) '+name+r'\([^;{}]*\)\s*\{',s,re.M);assert m,name
 e=s.index('{',m.start())+1;lvl=1
 while lvl: lvl+=(s[e]=='{')-(s[e]=='}');e+=1
 return s[m.start():e]
c=r'''
#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int GR_SIZE,GR_WINDOW_ID,GR_COLOR;
#define GR_TFASCII 1
#define GR_TFTOP 2
static int gdi_gc=9,caret_x,ntext,boxstep,boxfill,boxedge,boxw,boxh;static char drawn[100];
'''+re.search(r'struct wnd \{.*?\n\};',h,re.S)[0]+r'''
static u16 gdi_char_width(u8 c){return c=='W'?8:c=='i'?2:5;}
static void gdi_text_size(const char*s,int n,GR_SIZE*w,GR_SIZE*h,GR_SIZE*b){int x=0;while(n--)x+=gdi_char_width(*s++);*w=x;*h=10;*b=8;}
static void gdi_fill(int f,int c,int x,int y,int w,int h){assert(f==7&&c==boxfill&&!x&&!y&&w==boxw&&h==boxh&&boxstep++==0);}
static void gdi_fg(int c){assert(c==boxedge&&boxstep++==1);}
static void GrRect(int f,int gc,int x,int y,int w,int h){assert(f==7&&gc==9&&!x&&!y&&w==boxw&&h==boxh&&boxstep++==2);}
static void GrText(int f,int gc,int x,int y,const char*s,int n,int flags){assert(boxstep==3&&f==7&&gc==9&&x==2&&y==1&&flags==3&&n>0&&n<100);ntext=n;memcpy(drawn,s,n);drawn[n]=0;}
static void GrLine(int f,int gc,int x,int y,int x2,int y2){assert(f==7&&gc==9&&x==x2&&y==2&&y2==13);caret_x=x;}
'''+ '\n'.join(extract(n) for n in ('single_edit_view','single_edit_hit','control_box','single_edit_paint'))+r'''
static void paint(struct wnd*w,int focused){caret_x=-1;ntext=0;drawn[0]=0;boxstep=0;boxfill=1;boxedge=0;boxw=w->w;boxh=w->h;single_edit_paint(w,0,1,focused);assert(boxstep==3);}
int main(void){struct wnd w;memset(&w,0,sizeof(w));w.frame=7;w.w=20;w.h=16;w.style=0x80;
 strcpy(w.title,"WWiiWW");w.edit_cursor=6;w.edit_anchor=1;paint(&w,1);
 assert(w.edit_left==4&&caret_x==18&&!strcmp(drawn,"WW")&&w.edit_cursor==6&&w.edit_anchor==1&&!strcmp(w.title,"WWiiWW"));
 assert(single_edit_hit(&w,2)==4&&single_edit_hit(&w,5)==4&&single_edit_hit(&w,6)==5&&single_edit_hit(&w,14)==6);
 w.edit_cursor=0;paint(&w,1);assert(!w.edit_left&&caret_x==2&&!strcmp(drawn,w.title));
 w.edit_cursor=6;paint(&w,1);assert(w.edit_left==4&&caret_x==18);
 w.edit_cursor=3;paint(&w,1);assert(w.edit_left==3&&caret_x==2&&!strcmp(drawn,"iWW"));
 w.w=40;w.edit_cursor=6;paint(&w,1);assert(!w.edit_left&&caret_x==38&&!strcmp(drawn,w.title));
 w.w=20;strcpy(w.title,"iiW");w.edit_cursor=3;paint(&w,1);assert(!w.edit_left&&caret_x==14&&!strcmp(drawn,"iiW"));
 w.edit_left=1;paint(&w,0);assert(w.edit_left==1&&caret_x==-1&&!strcmp(drawn,"iW"));
 w.w=3;paint(&w,1);assert(w.edit_left==3&&!ntext&&caret_x==-1);
 w.w=20;w.style=0;strcpy(w.title,"WWiiWW");w.edit_cursor=6;paint(&w,1);assert(!w.edit_left&&!strcmp(drawn,w.title)&&caret_x==-1);
 /* The common box preserves arbitrary fill/edge colours and full geometry. */
 boxstep=0;boxfill=17;boxedge=34;boxw=w.w;boxh=w.h;control_box(&w,boxfill,boxedge);assert(boxstep==3);
 puts("Single-line actual viewport, measured glyph hit, caret, resize and logical text unchanged passed");return 0;}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.c').write_text(c)
 subprocess.run(['cc','-DW16_HOST','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
