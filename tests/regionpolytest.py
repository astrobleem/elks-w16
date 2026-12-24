#!/usr/bin/env python3
"""Actual polygon-region bands, independently rasterized geometry and bounded failure paths."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
src=(root/'src/clip.c').read_text()
code=r"""
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
typedef uint8_t u8;typedef uint16_t u16;typedef int16_t i16;typedef uint32_t u32;
typedef unsigned GR_REGION_ID;
typedef struct {i16 x,y,width,height;} GR_RECT;
#define MWREGION_ERROR 0
#define MWREGION_NULL 1
#define MWREGION_SIMPLE 2
#define MWREGION_COMPLEX 3
#define MWRECT_OUT 0
#define MWRECT_ALLIN 1
#define MWRECT_PARTIN 2
#define LO (-32)
#define HI 64
#define SZ (HI-LO)
static int live_alloc,fail_alloc=-1;
static void *checked_realloc(void *old,size_t size){
 int had=old!=NULL;void *p;
 if(fail_alloc==0)return NULL;
 if(fail_alloc>0)fail_alloc--;
 p=realloc(old,size);if(p&&!had)live_alloc++;
 return p;
}
static void checked_free(void *p){if(p){assert(live_alloc>0);live_alloc--;free(p);}}
#define realloc checked_realloc
#define free checked_free

static struct {int active;u8 grid[SZ][SZ];} regions[20];
static int nlive,new_calls,union_calls,rect_queries,fail_new,bad_box,unknown_rect,drop_band;
static GR_REGION_ID GrNewRegion(void){
 unsigned i;new_calls++;
 if(fail_new)return 0;
 for(i=1;i<20&&regions[i].active;i++);
 if(i==20)return 0;
 regions[i].active=1;memset(regions[i].grid,0,sizeof regions[i].grid);nlive++;return i;
}
static void GrDestroyRegion(GR_REGION_ID r){
 assert(r&&r<20&&regions[r].active);regions[r].active=0;assert(nlive>0);nlive--;
}
static void GrUnionRectWithRegion(GR_REGION_ID r,GR_RECT *rc){
 int x,y;assert(r&&r<20&&regions[r].active);
 assert(rc->x>=LO&&rc->y>=LO&&rc->x+rc->width<=HI&&rc->y+rc->height<=HI&&rc->width>0&&rc->height>0);
 union_calls++;
 if(union_calls==drop_band)return;
 for(y=rc->y;y<rc->y+rc->height;y++)for(x=rc->x;x<rc->x+rc->width;x++)regions[r].grid[y-LO][x-LO]=1;
}
static int GrGetRegionBox(GR_REGION_ID r,GR_RECT *rc){
 int x,y,l=HI,t=HI,b=LO,right=LO,area=0;
 assert(r&&r<20&&regions[r].active);
 if(bad_box==1)return MWREGION_ERROR;
 for(y=LO;y<HI;y++)for(x=LO;x<HI;x++)if(regions[r].grid[y-LO][x-LO]){
  if(x<l)l=x;
  if(y<t)t=y;
  if(x+1>right)right=x+1;
  if(y+1>b)b=y+1;
  area++;
 }
 if(!area){memset(rc,0,sizeof *rc);return MWREGION_NULL;}
 rc->x=l;rc->y=t;rc->width=right-l;rc->height=b-t;
 if(bad_box==2)rc->width++;
 return area==(right-l)*(b-t)?MWREGION_SIMPLE:MWREGION_COMPLEX;
}
static int GrRectInRegion(GR_REGION_ID r,int x,int y,int w,int h){
 int i,j,in=0;rect_queries++;
 assert(r&&r<20&&regions[r].active&&x>=LO&&y>=LO&&x+w<=HI&&y+h<=HI&&w>0&&h>0);
 if(unknown_rect)return 7;
 for(j=y;j<y+h;j++)for(i=x;i<x+w;i++)in+=regions[r].grid[j-LO][i-LO];
 return in==w*h?MWRECT_ALLIN:in?MWRECT_PARTIN:MWRECT_OUT;
}
static u16 args[4],ram[2*64],reads;
#define AW(n) args[(n)/2]
static u16 rd16(u16 s,u16 o){assert(s==0x1000&&o%2==0&&o/2<128);reads++;return ram[o/2];}
""" + src[src.index('#define RGN_BASE'):src.index('int win_region_select(')] + src[src.index('#define RGP_POINTS'):src.index('u32 g_CombineRgn(')] + r"""
/* Independent per-pixel ray oracle using exact oriented cross products.
 * No rounded crossing, sort, interval construction or rectangle logic. */
static int inside(const struct region_poly_point*p,int n,int mode,int x,int y){
 int i,j,wind=0;
 for(i=0,j=n-1;i<n;j=i++){
  long dy=(long)p[i].y-p[j].y;
  long side=((long)p[i].x-p[j].x)*(y-p[j].y)-((long)x-p[j].x)*dy;
  if((p[i].y>y)==(p[j].y>y))continue;
  if((dy>0&&side>0)||(dy<0&&side<0))wind+=dy>0?1:-1;
 }
 return mode==1?wind%2!=0:wind!=0;
}
static unsigned long checked;
static void compare(const struct region_poly_point*p,int n,int mode){
 GR_RECT *r;u16 count,i;int x,y;u8 grid[SZ][SZ];
 memset(grid,0,sizeof grid);
 assert(region_poly_bands(p,n,mode,&r,&count)&&count<=RGP_BANDS);
 for(i=0;i<count;i++){
  assert(r[i].x>=LO&&r[i].y>=LO&&r[i].x+r[i].width<=HI&&r[i].y+r[i].height<=HI&&r[i].width>0&&r[i].height>0);
  for(y=r[i].y;y<r[i].y+r[i].height;y++)for(x=r[i].x;x<r[i].x+r[i].width;x++){
   assert(!grid[y-LO][x-LO]);grid[y-LO][x-LO]=1;
  }
 }
 for(y=LO;y<HI;y++)for(x=LO;x<HI;x++){assert(grid[y-LO][x-LO]==inside(p,n,mode,x,y));checked++;}
 free(r);assert(!live_alloc);
}
static uint32_t rng=12345;
static unsigned rnd(unsigned n){rng=rng*1664525u+1013904223u;return (rng>>8)%n;}
static u16 create(const struct region_poly_point*p,int n,int mode){
 int i;assert(n>=0&&n<=64);
 for(i=0;i<n;i++){ram[2*i]=p[i].x;ram[2*i+1]=p[i].y;}
 args[0]=mode;args[1]=n;args[2]=0;args[3]=0x1000;
 return g_CreatePolygonRgn(0,0);
}
static void reset_faults(void){fail_alloc=-1;fail_new=0;bad_box=0;unknown_rect=0;drop_band=0;union_calls=rect_queries=0;}
int main(void){
 struct region_poly_point rectangle[]={{-7,-4},{31,-4},{31,22},{-7,22}},
  triangle[]={{-5,-8},{42,36},{-12,39}},
  concave[]={{1,1},{34,1},{34,10},{10,10},{10,34},{1,34}},
  crossed[]={{-9,-8},{30,28},{-8,28},{30,-8}},
  twice[]={{3,3},{21,3},{21,21},{3,21},{3,3},{21,3},{21,21},{3,21}},
  opposite[]={{3,3},{21,3},{21,21},{3,21},{3,3},{3,21},{21,21},{21,3}},
  empty[]={{1,1},{2,2},{3,3},{2,2}},
  diamond[]={{0,0},{8,8},{0,16},{-8,8}},
  wide[]={{-8191,-500},{8191,-500},{8191,-499},{-8191,-499}},
  overbands[]={{0,0},{300,300},{0,300}},
  overheight[]={{0,-2000},{1,-2000},{1,2000},{0,2000}},
  growth[]={{0,0},{30,30},{0,30}},bad[]={{-8192,0},{0,0},{1,1}},random[64];
 struct region_poly_point *shapes[]={rectangle,triangle,concave,crossed,twice,opposite,empty,diamond};
 int lengths[]={4,3,6,4,8,8,4,4};
 GR_RECT *boxes;u16 count,h,hs[16];int i,j,k,mode,nc;
 for(i=0;i<8;i++)for(mode=1;mode<=2;mode++)compare(shapes[i],lengths[i],mode);
 for(i=0;i<180;i++){
  j=3+rnd(8);
  for(k=0;k<j;k++){random[k].x=(int)rnd(39)-19;random[k].y=(int)rnd(39)-19;}
  for(mode=1;mode<=2;mode++)compare(random,j,mode);
 }
 assert(region_poly_bands(wide,4,1,&boxes,&count)&&count==1);
 assert(boxes[0].x==-8191&&boxes[0].width==16382&&boxes[0].y==-500&&boxes[0].height==1);
 free(boxes);assert(!live_alloc);
 assert(!region_poly_bands(overbands,3,1,&boxes,&count)&&!boxes&&!count&&!live_alloc);
 assert(!region_poly_bands(overheight,4,1,&boxes,&count)&&!boxes&&!count&&!live_alloc);
 for(i=0;i<64;i++){random[i].x=i;random[i].y=i&1?600:0;}
 assert(!region_poly_bands(random,64,2,&boxes,&count)&&!boxes&&!count&&!live_alloc);
 assert(!region_poly_bands(bad,3,1,&boxes,&count)&&!boxes&&!count&&!live_alloc);
 reset_faults();nc=new_calls;
 assert(!create(overbands,3,1)&&!create(bad,3,1)&&new_calls==nc&&!live_alloc&&!nlive);
 assert(!create(rectangle,2,1)&&!create(rectangle,4,0)&&new_calls==nc);
 args[0]=1;args[1]=65;args[2]=0;args[3]=0x1000;reads=0;
 assert(!g_CreatePolygonRgn(0,0)&&!reads);
 args[1]=4;args[2]=65523;assert(!g_CreatePolygonRgn(0,0)&&!reads);
 args[2]=8;args[3]=0xffff;assert(!g_CreatePolygonRgn(0,0)&&!reads);
 args[2]=0;args[3]=0;assert(!g_CreatePolygonRgn(0,0)&&!reads);
 args[3]=0x1000;assert(!g_CreatePolygonRgn(0,0xfff9)&&!reads);
 fail_alloc=0;assert(!create(growth,3,1)&&!live_alloc&&new_calls==nc);
 fail_alloc=1;assert(!create(growth,3,1)&&!live_alloc&&new_calls==nc);
 reset_faults();fail_new=1;assert(!create(rectangle,4,1)&&!live_alloc&&!nlive);
 reset_faults();bad_box=1;assert(!create(diamond,4,1)&&!live_alloc&&!nlive);
 reset_faults();bad_box=2;assert(!create(diamond,4,1)&&!live_alloc&&!nlive);
 reset_faults();drop_band=5;
 assert(!create(diamond,4,1)&&!live_alloc&&!nlive&&rect_queries>0);
 reset_faults();unknown_rect=1;assert(!create(rectangle,4,1)&&!live_alloc&&!nlive);
 reset_faults();
 for(mode=1;mode<=2;mode++){
  h=create(twice,8,mode);assert(h==RGN_BASE&&rgn_index(h)==0&&!live_alloc&&nlive==1);
  for(i=LO;i<HI;i++)for(j=LO;j<HI;j++)
   assert(regions[wrgn[0]].grid[i-LO][j-LO]==inside(twice,8,mode,j,i));
  assert(win_region_delete(h)==1&&win_region_delete(h)==-1&&!nlive);
 }
 h=create(concave,6,2);assert(h==RGN_BASE&&nlive==1);
 for(i=LO;i<HI;i++)for(j=LO;j<HI;j++)
  assert(regions[wrgn[0]].grid[i-LO][j-LO]==inside(concave,6,2,j,i));
 assert(win_region_delete(h)==1&&!nlive);
 for(i=0;i<16;i++){hs[i]=create(rectangle,4,1);assert(hs[i]==RGN_BASE+2*i);}
 nc=new_calls;assert(!create(rectangle,4,1)&&new_calls==nc&&nlive==16);
 assert(win_region_delete(hs[5])==1&&create(rectangle,4,1)==hs[5]);
 win_region_shutdown();assert(!nlive&&!live_alloc);
 puts("Polygon region: exact half-open alternate/winding fill, coalesced nonoverlapping bands,");
 printf("%lu independent pixel classifications; allocation, partial union, invalid arguments and handle cleanup passed\n",checked);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'t.c').write_text(code)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Wno-unused-parameter',
                    '-Werror','-Wno-misleading-indentation','-fsanitize=address,undefined',
                    '-fno-pie','-no-pie',str(p/'t.c'),'-o',str(p/'t')],check=True)
    subprocess.run([str(p/'t')],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
