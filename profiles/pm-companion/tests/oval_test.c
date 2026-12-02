#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "polygon.h"
static unsigned char pixels[80][80],seen[80][80];
static void span(void*c,int x,int y,int w,int kind){int i;(void)c;assert(x>=0&&y>=0&&x+w<=80&&y<80);for(i=x;i<x+w;i++){assert(!seen[y][i]++);pixels[y][i]=kind;}}
static int inside(int x,int y,int w,int h,int a,int b){
 int dx,dy;if(x<0||y<0||x>=w||y>=h)return 0;
 if(!a||!b)return 1;
 dx=2*x-w+1;if(dx<0)dx=-dx;dx-=w-a;if(dx<0)dx=0;
 dy=2*y-h+1;if(dy<0)dy=-dy;dy-=h-b;if(dy<0)dy=0;
 return (int64_t)dx*dx*b*b+(int64_t)dy*dy*a*a<=(int64_t)a*a*b*b;
}
static double angle(double y,double x)
{
 double a=atan2(y,x);
 return a<0?a+2*acos(-1.0):a;
}
static void arc_tests(void)
{
 static const int rays[8][2]={{44,26},{44,2},{22,2},{0,2},{0,26},{0,50},{22,50},{44,50}};
 struct poly_point p[4]={{3,7},{41,45},{0,0},{0,0}};
 int i,j,x,y;
 unsigned long checked=0;
 for(i=0;i<8;i++)for(j=0;j<8;j++){
  double start,end,sweep;
  p[2].x=rays[i][0];p[2].y=rays[i][1];p[3].x=rays[j][0];p[3].y=rays[j][1];
  start=angle(26-p[2].y,p[2].x-22);end=angle(26-p[3].y,p[3].x-22);
  sweep=end-start;if(sweep<=0)sweep+=2*acos(-1.0);
  memset(pixels,0,sizeof pixels);memset(seen,0,sizeof seen);
  assert(arc_raster(p,80,80,5,4,60,38,span,0));
  for(y=0;y<80;y++)for(x=0;x<80;x++){
   int xx=x-3,yy=y-7,edge=inside(xx,yy,38,38,38,38)&&
    (!inside(xx-1,yy,38,38,38,38)||!inside(xx+1,yy,38,38,38,38)||
     !inside(xx,yy-1,38,38,38,38)||!inside(xx,yy+1,38,38,38,38));
   double dir=angle(26-y-0.5,x+0.5-22)-start;
   if(dir< -1e-10)dir+=2*acos(-1.0);
   assert(pixels[y][x]==((edge&&x>=5&&x<60&&y>=4&&y<38&&dir<sweep-1e-10)?2:0));
   checked++;
  }
 }
 p[2].x=22;p[2].y=26;
 memset(seen,0,sizeof seen);assert(!arc_raster(p,80,80,0,0,80,80,span,0));
 p[2].x=8192;assert(!arc_raster(p,80,80,0,0,80,80,span,0));
 printf("Arc: %lu independent directed sweep, radial endpoint, and clipped pixel checks passed\n",checked);
}

int main(void){
 int w,h,a,b,x,y,pen,brush,k;unsigned long count=0;struct poly_point p[3];
 for(w=1;w<=64;w+=3)for(h=1;h<=64;h+=3)for(k=0;k<3;k++){
  a=k==0?w:k==1?w/2:0;b=k==0?h:k==1?h/2:0;
  p[0].x=p[0].y=3;p[1].x=3+w;p[1].y=3+h;p[2].x=a;p[2].y=b;
  for(pen=0;pen<2;pen++)for(brush=0;brush<2;brush++){
   memset(pixels,0,sizeof pixels);memset(seen,0,sizeof seen);
   assert(oval_raster(p,80,80,pen,brush,span,0));
   for(y=0;y<80;y++)for(x=0;x<80;x++){
    int xx=x-3,yy=y-3,in=inside(xx,yy,w,h,a,b),edge=in&&(!inside(xx-1,yy,w,h,a,b)||!inside(xx+1,yy,w,h,a,b)||!inside(xx,yy-1,w,h,a,b)||!inside(xx,yy+1,w,h,a,b));
    assert(pixels[y][x]==(pen&&edge?2:brush&&in?1:0));count++;
   }
  }
 }
 /* Independent 64-bit outer-minus-inset oracle for inside-frame widths.
  * Includes narrow/collapsed interiors, asymmetric corners and both brushes. */
 for(w=2;w<=38;w+=4)for(h=2;h<=38;h+=4)for(k=0;k<3;k++){
  a=k==0?w:k==1?w/2:0;b=k==0?h:k==1?h/3:0;
  p[0].x=p[0].y=3;p[1].x=3+w;p[1].y=3+h;p[2].x=a;p[2].y=b;
  for(pen=2;pen<=22;pen+=4)for(brush=0;brush<2;brush++){
   int iw=w-2*pen,ih=h-2*pen,ia=a>2*pen?a-2*pen:0,ib=b>2*pen?b-2*pen:0;
   memset(pixels,0,sizeof pixels);memset(seen,0,sizeof seen);
   assert(oval_raster(p,80,80,pen,brush,span,0));
   for(y=0;y<80;y++)for(x=0;x<80;x++){
    int xx=x-3,yy=y-3,in=inside(xx,yy,w,h,a,b);
    int hole=iw>0&&ih>0&&inside(xx-pen,yy-pen,iw,ih,ia,ib);
    assert(pixels[y][x]==(in&&!hole?2:brush&&in?1:0));count++;
   }
  }
 }
 p[0].x=-3;p[0].y=-5;p[1].x=12;p[1].y=10;p[2].x=p[2].y=10;
 memset(seen,0,sizeof seen);assert(oval_raster(p,80,80,1,1,span,0));
 memset(seen,0,sizeof seen);assert(oval_raster(p,80,80,4,1,span,0));
 assert(!oval_raster(p,80,80,641,1,span,0));
 p[1].x=700;assert(!oval_raster(p,80,80,1,1,span,0));
 arc_tests();
 printf("Ellipse/RoundRect: %lu independent fill/outline pixel checks passed\n",count);return 0;
}
