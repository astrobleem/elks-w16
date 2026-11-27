/* Solid inside-stroked rounded boxes/ellipses. Pixel-centre coverage uses an integer
 * ellipse equation advanced by differences, never the overflowing a*a*b*b.
 * Each destination pixel is emitted once, including the filled outline. */
#include <stdlib.h>
#include "polygon.h"
/* Generate horizontal coverage, shared by the outer and inset contours. */
static void oval_margins(int *margin,int w,int h,int a,int c)
{
 int x,y,k;long aa,cc,error;
 for(y=0;y<h;y++)margin[y]=0;
 if(a>w)a=w;if(c>h)c=h;
 if(a&&c){
  aa=(long)a*a;cc=(long)c*c;x=a-1;y=(c-1)&1;
  error=cc*(1L-2L*a)+aa*y*y;
  for(;y<c;y+=2){
   while(x>0&&error>0){error+=cc*(4L-4L*x);x-=2;}
   k=(c-1-y)/2;margin[k]=margin[h-1-k]=(a-1-x)/2;
   error+=aa*(4L*y+4);
  }
 }
}
static void oval_span(poly_span out,void *ctx,int l,int r,int y,int width,int kind)
{
 if(l<0)l=0;
 if(r>width)r=width;
 if(r>l)out(ctx,l,y,r-l,kind);
}
/* pen is the inside stroke width: 0 disables it, 1 is the cosmetic edge.
 * Wider strokes are outer coverage minus the inset contour, not repeated
 * outlines, so XOR and other ROPs touch every destination pixel only once. */
int oval_raster(struct poly_point*p,int width,int height,int pen,int brush,
                poly_span output,void*ctx)
{
 int l=p[0].x,t=p[0].y,r=p[1].x,b=p[1].y,w,h,a=p[2].x,c=p[2].y;
 int y,start,end,inner,left,right,il,ir,up,down,iw,ih;int *margin,*inset;
 if(l< -8191||t< -8191||r>8191||b>8191||r<=l||b<=t)return 0;
 w=r-l;h=b-t;
 if(w>640||h>480||width<1||height<1||width>2048||height>2048||a<0||c<0||pen<0||pen>640)return 0;
 if(!pen&&!brush)return 1;
 if(a>w)a=w;if(c>h)c=h;
 iw=w-2*pen;ih=h-2*pen;
 margin=malloc((h+(pen>1&&iw>0&&ih>0?ih:0))*sizeof(*margin));if(!margin)return 0;
 oval_margins(margin,w,h,a,c);inset=margin+h;
 if(pen>1&&iw>0&&ih>0)
  oval_margins(inset,iw,ih,a>2*pen?a-2*pen:0,c>2*pen?c-2*pen:0);
 start=t<0?-t:0;end=b>height?height-t:h;
 for(y=start;y<end;y++){
  left=l+margin[y];right=r-margin[y];
  if(!pen){oval_span(output,ctx,left,right,t+y,width,1);continue;}
  if(pen>1)inner=iw>0&&y>=pen&&y<h-pen?pen+inset[y-pen]:w;
  else{
   up=y?margin[y-1]:w;down=y+1<h?margin[y+1]:w;
   inner=margin[y]+1;if(up>inner)inner=up;if(down>inner)inner=down;
  }
  il=l+inner;ir=r-inner;
  if(il<left)il=left;if(il>right)il=right;
  if(ir>right)ir=right;if(ir<il)ir=il;
  if(ir==il){oval_span(output,ctx,left,right,t+y,width,2);continue;}
  oval_span(output,ctx,left,il,t+y,width,2);
  if(brush)oval_span(output,ctx,il,ir,t+y,width,1);
  oval_span(output,ctx,ir,right,t+y,width,2);
 }
 free(margin);return 1;
}

/* Restrict the existing once-per-pixel ellipse outline to a CCW arc.
 * Double coordinates for pixel centres; flip the screen Y axis so positive
 * cross products measure mathematical counterclockwise rotation. */
struct arc_cut {
 long cx,cy,ax,ay,bx,by;
 int wide;
 poly_span out;
 void *ctx;
};
static void arc_span(void *ctx,int x,int y,int width,int kind)
{
 struct arc_cut *s=ctx;
 long py=s->cy-(2L*y+1),px=2L*x+1-s->cx;
 long a=s->ax*py-s->ay*px,b=px*s->by-py*s->bx;
 int end=x+width,start=x;
 for(;x<end;x++,a-=2L*s->ay,b+=2L*s->by){
  if(s->wide ? (a>=0||b>=0) : (a>=0&&b>=0))continue;
  if(x>start)s->out(s->ctx,start,y,x-start,kind);
  start=x+1;
 }
 if(x>start)s->out(s->ctx,start,y,x-start,kind);
}
static void arc_ray(long*x,long*y)
{
 /* Bound each component before ray-by-ray products on a 32-bit long. */
 while(*x< -32767L||*x>32767L||*y< -32767L||*y>32767L){*x/=2L;*y/=2L;}
}
int arc_raster(struct poly_point*p,int width,int height,int pen,poly_span out,void*ctx)
{
 struct poly_point box[3]={p[0],p[1],{32767,32767}};
 struct arc_cut s;
 long cross;
 s.cx=(long)p[0].x+p[1].x;s.cy=(long)p[0].y+p[1].y;
 s.ax=2L*p[2].x-s.cx;s.ay=s.cy-2L*p[2].y;
 s.bx=2L*p[3].x-s.cx;s.by=s.cy-2L*p[3].y;
 if((!s.ax&&!s.ay)||(!s.bx&&!s.by))return 0;
 arc_ray(&s.ax,&s.ay);arc_ray(&s.bx,&s.by);
 cross=s.ax*s.by-s.ay*s.bx;
 if(cross==0 && s.ax*s.bx+s.ay*s.by>0)
  return oval_raster(box,width,height,pen,0,out,ctx);
 s.wide=cross<0;s.out=out;s.ctx=ctx;
 return oval_raster(box,width,height,pen,0,arc_span,&s);
}
