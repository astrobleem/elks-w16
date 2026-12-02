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
/* pen is the inside stroke width: 0 disables it, 1 is the cosmetic edge.
 * Wider strokes are outer coverage minus the inset contour, not repeated
 * outlines, so XOR and other ROPs touch every destination pixel only once. */
int oval_raster(struct poly_point*p,int width,int height,int pen,int brush,
                poly_span output,void*ctx)
{
 int l=p[0].x,t=p[0].y,r=p[1].x,b=p[1].y,w,h,a=p[2].x,c=p[2].y;
 int x,y,k,start,end,inner,left,right,up,down,iw,ih;int *margin,*inset;
 if(l< -8191||t< -8191||r>8191||b>8191||r<=l||b<=t)return 0;
 w=r-l;h=b-t;
 if(w>640||h>480||width<1||height<1||width>2048||height>2048||a<0||c<0||pen<0||pen>640)return 0;
 if(a>w)a=w;if(c>h)c=h;
 iw=w-2*pen;ih=h-2*pen;
 margin=malloc((h+(pen>1&&iw>0&&ih>0?ih:0))*sizeof(*margin));if(!margin)return 0;
 oval_margins(margin,w,h,a,c);inset=margin+h;
 if(pen>1&&iw>0&&ih>0)
  oval_margins(inset,iw,ih,a>2*pen?a-2*pen:0,c>2*pen?c-2*pen:0);
 start=t<0?-t:0;end=b>height?height-t:h;
 for(y=start;y<end;y++){
  left=l+margin[y];right=r-margin[y];
  if(pen>1)inner=iw>0&&y>=pen&&y<h-pen?pen+inset[y-pen]:w;
  else{
   up=y?margin[y-1]:w;down=y+1<h?margin[y+1]:w;
   inner=margin[y]+1;if(up>inner)inner=up;if(down>inner)inner=down;
  }
  for(x=left;x<right;){
   int kind=pen&&(x<l+inner||x>=r-inner)?2:brush?1:0;
   k=x+1;
   while(k<right&&(pen&&(k<l+inner||k>=r-inner)?2:brush?1:0)==kind)k++;
   if(kind){int first=x<0?0:x,last=k>width?width:k;
    if(last>first)output(ctx,first,t+y,last-first,kind);
   }
   x=k;
  }
 }
 free(margin);return 1;
}

#if W16_PM_ARC
struct arc_span {
 int cx,cy,l,t,r,b;
 long ax,ay,bx,by;
 int sweep;
 poly_span output;
 void *ctx;
};

static int arc_covers(const struct arc_span*s,int x,int y)
{
 long px=2L*x+1-s->cx,py=s->cy-(2L*y+1);
 long start=s->ax*py-s->ay*px,end=px*s->by-py*s->bx;
 if(s->sweep==1)return start>=0&&end>0; /* Less than half-turn. */
 if(s->sweep==-1)return start>=0||end>0; /* More than half-turn. */
 if(s->sweep==2)return start>0||(start==0&&s->ax*px+s->ay*py>0);
 return 1; /* Same-direction radial points mean a full ellipse. */
}

/* Reuse the solid ellipse pen contour and apply directed radial clipping
 * before touching any pixel. Screen Y is inverted for the CCW sweep. */
static void arc_clip_span(void*ctx,int x,int y,int w,int kind)
{
 struct arc_span*s=ctx;
 int start,end=x+w;
 if(y<s->t||y>=s->b)return;
 if(x<s->l)x=s->l;if(end>s->r)end=s->r;
 while(x<end){
  for(;x<end&&!arc_covers(s,x,y);x++);
  for(start=x;x<end&&arc_covers(s,x,y);x++);
  if(x>start)s->output(s->ctx,start,y,x-start,kind);
 }
}

int arc_raster(struct poly_point*p,int wl,int ht,int l,int t,int r,int b,
               poly_span output,void*ctx)
{
 struct arc_span s;
 struct poly_point box[3];
 long cross,dot;
 int i;
 /* The doubled deltas fit +/-32764, hence even two products in a
  * cross or dot calculation are bounded within signed 32-bit range. */
 for(i=0;i<4;i++)
  if(p[i].x< -8191||p[i].x>8191||p[i].y< -8191||p[i].y>8191)return 0;
 if(p[1].x<=p[0].x||p[1].y<=p[0].y)return 0;
 s.cx=p[0].x+p[1].x;s.cy=p[0].y+p[1].y;
 s.ax=2L*p[2].x-s.cx;s.ay=s.cy-2L*p[2].y;
 s.bx=2L*p[3].x-s.cx;s.by=s.cy-2L*p[3].y;
 if((!s.ax&&!s.ay)||(!s.bx&&!s.by))return 0;
 cross=s.ax*s.by-s.ay*s.bx;dot=s.ax*s.bx+s.ay*s.by;
 s.sweep=cross>0?1:cross<0?-1:dot<0?2:0;
 s.l=l;s.t=t;s.r=r;s.b=b;s.output=output;s.ctx=ctx;
 box[0]=p[0];box[1]=p[1];box[2].x=box[2].y=32767;
 return oval_raster(box,wl,ht,1,0,arc_clip_span,&s);
}
#endif
