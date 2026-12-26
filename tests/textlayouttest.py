#!/usr/bin/env python3
import pathlib,subprocess,tempfile,os
root=pathlib.Path(__file__).resolve().parents[1]
source=(root/'src/textlayout.c').read_text().replace('#include "wapi.h"','')
pre='''#include "w16.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef int GR_SIZE;
struct dc {u16 textalign;int curx,cury,mapmode,wx,wy,vx,vy,wid,gc;}; static struct dc dc={.mapmode=1,.wid=11,.gc=12};
static int draws,xx,yy,nn,gaps,gapx,gapw,underlines,ux,uy,uw;
static char last[128];
struct dc *dc_get(u16 h){return h==0x200?&dc:0;}
u8 host_mem[0x110000];
u8 *host_ptr(u16 s,u16 o,u16 n){assert((u32)o+n<=65536&&LIN(s,o)+n<=0x100000);return host_mem+LIN(s,o);}
void fcopy_in(void*d,u16 s,u16 o,u16 n){memcpy(d,host_ptr(s,o,n),n);}
static int use_win3_metrics;
void gdi_text_size(const char*s,int n,int*w,int*h,int*b){
 int i;*w=0;*h=use_win3_metrics?8:13;*b=use_win3_metrics?6:10;
 for(i=0;i<n;i++)*w+=use_win3_metrics?(s[i]=='B'?10:8):6;
}
void gdi_tab_background(struct dc*d,int x,int y,int w,int h){assert(d==&dc&&(h==13||h==8));(void)y;gaps++;gapx=x;gapw=w;}
void gdi_draw_text(struct dc*d,int x,int y,const char*s,int n){assert(d==&dc);draws++;xx=x;yy=y;nn=n;memcpy(last,s,n<128?n:128);}
void GrFillRect(int wid,int gc,int x,int y,int w,int h){assert(wid==dc.wid&&gc==dc.gc&&h==1&&w>0);underlines++;ux=x;uy=y;uw=w;}
'''
test='''
static void setup(u16 flags){
 wr16(0x1000,0,flags);wr16(0x1000,2,0);wr16(0x1000,4,0x2000);wr16(0x1000,6,7);wr16(0x1000,8,0);wr16(0x1000,10,0x3000);wr16(0x1000,12,0x200);
 wr16(0x2000,0,10);wr16(0x2000,2,20);wr16(0x2000,4,110);wr16(0x2000,6,60);
 memcpy(host_ptr(0x3000,0,8),"Score:0",8);
}
static void tabargs(const char *buf,int n,int x,int origin,int stops){
 u16 a[]={origin,0,0x4000,stops,n,0,0x3000,15,x,0x200},i;
 memcpy(host_ptr(0x3000,0,n),buf,n);
 for(i=0;i<10;i++)wr16(0x1000,2*i,a[i]);
}
static u32 tabout(void){return u_TabbedTextOut(0x1000,0);}
static u32 tabextent(void){return u_GetTabbedTextExtent(0x1000,2);}
int main(void){int before;u8 rect[8];
 setup(0x122);assert(u_DrawText(0x1000,0)==13);assert(xx==68&&yy==20&&nn==7);
 setup(0x125);assert(u_DrawText(0x1000,0)==13);assert(xx==39&&yy==33);
 setup(0x128);assert(u_DrawText(0x1000,0)==13);assert(xx==10&&yy==47);
 before=draws;setup(0x420);assert(u_DrawText(0x1000,0)==13);assert(draws==before&&rd16(0x2000,4)==52&&rd16(0x2000,6)==33);
 setup(0x122);wr16(0x1000,6,0xffff);assert(u_DrawText(0x1000,0)==13);
 before=draws;setup(0x22);assert(!u_DrawText(0x1000,0)); /* clipping unsupported */
 setup(0x132);assert(!u_DrawText(0x1000,0)); /* wordbreak unsupported */
 setup(0x122);wr16(0x1000,6,129);assert(!u_DrawText(0x1000,0));
 setup(0x122);wr16(0x1000,12,999);assert(!u_DrawText(0x1000,0));
 setup(0x122);wr16(0x1000,2,0xfff9);assert(!u_DrawText(0x1000,0));
 setup(0x122);wr16(0x1000,8,0xfffa);assert(!u_DrawText(0x1000,0));
 setup(0x122);wr8(0x3000,6,'&');assert(!u_DrawText(0x1000,0));
 setup(0x122);wr8(0x3000,0,9);assert(!u_DrawText(0x1000,0));
 setup(0x122);wr16(0x1000,6,0xffff);memset(host_ptr(0x3000,0,128),'x',128);assert(!u_DrawText(0x1000,0));
 setup(0x420);wr16(0x2000,0,32760);memcpy(rect,host_ptr(0x2000,0,8),8);assert(!u_DrawText(0x1000,0));assert(!memcmp(rect,host_ptr(0x2000,0,8),8));
 assert(!u_DrawText(0x1000,0xfff3));assert(draws==before);
 setup(0x922);wr8(0x3000,0,'&');assert(u_DrawText(0x1000,0)==13);
 /* A single mnemonic and escaped ampersands affect both calculated
  * extents and actual output. Prefix formatting must not edit the guest
  * string, DC position, alignment or the unrelated opaque background. */
 setup(0x420);wr16(0x1000,6,6);memcpy(host_ptr(0x3000,0,6),"A&B&&C",6);before=draws;
 assert(u_DrawText(0x1000,0)==13&&rd16(0x2000,4)==34&&rd16(0x2000,6)==33&&draws==before&&!underlines);
 assert(!memcmp(host_ptr(0x3000,0,6),"A&B&&C",6));
 setup(0x122);wr16(0x1000,6,6);memcpy(host_ptr(0x3000,0,6),"A&B&&C",6);
 dc.textalign=3;dc.curx=41;dc.cury=52;
 assert(u_DrawText(0x1000,0)==13&&nn==4&&!memcmp(last,"AB&C",4)&&xx==86&&yy==20&&underlines==1&&ux==92&&uy==31&&uw==6);
 assert(dc.textalign==3&&dc.curx==41&&dc.cury==52);
 setup(0x125);wr16(0x1000,6,0xffff);memcpy(host_ptr(0x3000,0,7),"A&B&&C",7);
 assert(u_DrawText(0x1000,0)==13&&xx==48&&yy==33&&underlines==2&&ux==54&&uy==44&&uw==6);
 setup(0x120);wr16(0x1000,6,5);memcpy(host_ptr(0x3000,0,5),"AB&&C",5);
 assert(u_DrawText(0x1000,0)==13&&nn==4&&!memcmp(last,"AB&C",4)&&underlines==2);
 setup(0x920);wr16(0x1000,6,6);memcpy(host_ptr(0x3000,0,6),"A&B&&C",6);
 assert(u_DrawText(0x1000,0)==13&&nn==6&&!memcmp(last,"A&B&&C",6)&&underlines==2);
 before=draws;
 setup(0x120);wr16(0x1000,6,4);memcpy(host_ptr(0x3000,0,4),"&A&B",4);
 assert(!u_DrawText(0x1000,0)&&draws==before&&underlines==2);
 setup(0x120);wr16(0x1000,6,6);memcpy(host_ptr(0x3000,0,6),"A&B&&C",6);dc.mapmode=8;
 assert(!u_DrawText(0x1000,0)&&draws==before&&underlines==2);dc.mapmode=1;dc.vx=1;
 assert(!u_DrawText(0x1000,0)&&draws==before&&underlines==2);dc.vx=0;
 wr16(0x2000,0,32762);assert(!u_DrawText(0x1000,0)&&draws==before&&underlines==2);
 wr16(0x2000,0,10);wr16(0x2000,2,32760);assert(!u_DrawText(0x1000,0)&&draws==before&&underlines==2);
 dc.textalign=0;
 /* Pascal frames: extent uses the identical first 7 words at an offset of two. */
 tabargs("A\tB",3,10,10,0);
 wr16(0x1000,14,0x200);
 assert(tabextent()==(13UL<<16|54));
 wr16(0x1000,14,15);
 before=draws;gaps=0;assert(tabout()==(13UL<<16|54));
 assert(draws==before+2&&gaps==1&&gapx==16&&gapw==42&&xx==58&&yy==15&&nn==1);
 tabargs("A\tB",3,-3,10,1);wr16(0x4000,0,12);
 assert(tabout()==(13UL<<16|15)&&xx==6); /* Win3 uses unsigned remainder before origin */
 tabargs("AB\t",3,10,10,1);assert(tabout()==(13UL<<16|24)); /* exact stop must advance */
 tabargs("\t\t\tZ",4,0,0,2);wr16(0x4000,0,12);wr16(0x4000,2,21);
 assert(tabout()==(13UL<<16|54)&&xx==48&&gaps==6);
 tabargs("A\tB",3,20,0,1);dc.textalign=25;dc.curx=5;dc.cury=20;
 assert(tabout()==(13UL<<16|22)&&dc.curx==17&&dc.cury==20&&xx==11&&yy==10);
 dc.textalign=2;assert(tabout()==(13UL<<16|22)&&xx==30);
 dc.textalign=6;assert(tabout()==(13UL<<16|22)&&xx==33);
 dc.textalign=3;dc.curx=30;assert(tabout()==(13UL<<16|22)&&dc.curx==18&&xx==18);
 dc.textalign=0;tabargs("\t",1,0,0,0);assert(tabout()==48);
 before=draws;
 tabargs("A\tB",3,32760,0,0);assert(!tabout()&&draws==before);
 tabargs("A\tB",3,10,0,2);wr16(0x4000,0,14);wr16(0x4000,2,13);
 assert(!tabout()&&draws==before);wr16(0x1000,2,0xfffe);assert(!tabout());
 tabargs("A\tB",3,10,0,-1);assert(!tabout());
 tabargs("A\tB",3,10,0,0);wr16(0x1000,10,0xffff);assert(!tabout());
 assert(!u_TabbedTextOut(0x1000,0xffed)&&!u_GetTabbedTextExtent(0x1000,0xfff3));
 /* Results measured from Windows 3.0 real mode, with the same font advances. */
 use_win3_metrics=1;
 tabargs("A\tB",3,0,0,0);assert(tabout()==(8UL<<16|74));
 tabargs("\t",1,0,0,0);assert(tabout()==64);
 tabargs("A\tB",3,100,25,1);wr16(0x4000,0,12);
 assert(tabout()==(8UL<<16|19));
 dc.textalign=1;dc.curx=35;dc.cury=60;
 assert(tabout()==(8UL<<16|19)&&dc.curx==53&&xx==43&&yy==60);
 dc.textalign=3;dc.curx=35;assert(tabout()==(8UL<<16|19)&&dc.curx==17&&xx==17);
 dc.textalign=0;tabargs("\tB",2,25,30,1);assert(tabout()==(8UL<<16|11)&&xx==26);
 tabargs("\tB",2,10,30,1);assert(tabout()==(8UL<<16|14)&&xx==14);
 tabargs("\t\t\tB",4,15,15,2);wr16(0x4000,2,21);assert(tabout()==(8UL<<16|74)&&xx==79);
 puts("DrawText and real-mode tab stops, alignment, current position and bounds passed");return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td);(p/'test.c').write_text(pre+source+test)
    subprocess.run(['cc','-DW16_HOST','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-no-pie','-I'+str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
