#include "wapi.h"
#define BAR 16
static u16 drag_hwnd, click_hwnd;
static int drag_bar,drag_offset;
static i16 drag_pos;
static int scroll_slot(struct wnd*w,int bar){return w->ctl==CTL_SCROLL?0:bar;}
struct rail {int x,y,len,cross,step,thumb;};
static int geometry(struct wnd*w,int bar,struct rail*r)
{
 int slot=scroll_slot(w,bar);
 long range=(long)w->scroll_max[slot]-w->scroll_min[slot],travel;
 if(w->ctl==CTL_SCROLL){
  if(bar!=(int)(w->style&1))return 0;
  r->x=r->y=0;r->len=bar?w->ch:w->cw;r->cross=bar?w->cw:w->ch;
  r->step=r->len/3;if(r->step>BAR)r->step=BAR;
 }else{
  if(!(w->style&(bar?WS_VSCROLL:WS_HSCROLL)))return 0;
  r->x=bar?w->cx+w->cw:w->cx;r->y=bar?w->cy:w->cy+w->ch;
  r->len=bar?w->ch:w->cw;r->cross=r->step=BAR;
  if(r->len<3*BAR)return 0;
 }
 if(r->len<=0||r->cross<=0)return 0;
 travel=r->len-3*r->step;
 r->thumb=r->step+(range>0?((long)w->scroll_pos[slot]-w->scroll_min[slot])*travel/range:0);
 return 1;
}
static void box(struct wnd*w,int bar,struct rail*r,int at,int len,GR_COLOR c)
{gdi_fill(w->frame,c,r->x+(bar?0:at),r->y+(bar?at:0),bar?r->cross:len,bar?len:r->cross);}
void scrollbar_draw(struct wnd*w)
{
 struct rail r;
 int bar,k,x,y,mid;
 GR_COLOR gray=GR_RGB(170,170,170),black=GR_RGB(0,0,0),white=GR_RGB(255,255,255);
 for(bar=0;bar<2;bar++)if(geometry(w,bar,&r)){
  x=r.x;y=r.y;mid=(r.cross-1)/2;
  box(w,bar,&r,0,r.len,gray);
  if(r.step>2){
   box(w,bar,&r,1,r.step-2,white);
   box(w,bar,&r,r.len-r.step+1,r.step-2,white);
   box(w,bar,&r,r.thumb,r.step,white);
  }
  gdi_fg(black);
  GrRect(w->frame,gdi_gc,x,y,bar?r.cross:r.len,bar?r.len:r.cross);
  if(r.step>=10&&r.cross>=9)for(k=0;k<4;k++){
   if(bar){
    GrLine(w->frame,gdi_gc,x+mid-k,y+5+k,x+mid+k,y+5+k);
    GrLine(w->frame,gdi_gc,x+mid-k,y+r.len-6-k,x+mid+k,y+r.len-6-k);
   }else{
    GrLine(w->frame,gdi_gc,x+5+k,y+mid-k,x+5+k,y+mid+k);
    GrLine(w->frame,gdi_gc,x+r.len-6-k,y+mid-k,x+r.len-6-k,y+mid+k);
   }
  }
 }
}
static void notify(struct wnd*w,int bar,u16 code,i16 pos)
{
 int ctl=w->ctl==CTL_SCROLL;
 w16_post(ctl?w->parent:w->hwnd,bar?WM_VSCROLL:WM_HSCROLL,code,
          (ctl?(u32)w->hwnd<<16:0)|(u16)pos);
}
int scrollbar_key(struct wnd*w,u16 vk,int down)
{
 int code,bar=(int)(w->style&1);
 switch(vk){
 case 0x25:case 0x26:code=0;break; /* left, up */
 case 0x27:case 0x28:code=1;break; /* right, down */
 case 0x21:code=2;break;          /* Page Up */
 case 0x22:code=3;break;
 case 0x24:code=6;break;          /* Home */
 case 0x23:code=7;break;
 default:return 0;
 }
 if(!(w->style&WS_DISABLED)&&w->scroll_min[0]!=w->scroll_max[0])
  notify(w,bar,down?code:8,0);
 return 1;
}
static void frame_point(struct wnd*w,int rx,int ry,int*x,int*y)
{int ox,oy;win_client_origin(w,&ox,&oy);*x=rx-ox+w->cx;*y=ry-oy+w->cy;}
/* kind: 0 motion, 1 left-down, 2 left-up. No synthetic changes to guest position:
 * the application handles the notification and calls SetScrollPos itself. */
int scrollbar_input(struct wnd*w,int kind,int rx,int ry)
{
 struct rail r;int bar,px,py,at,cross,slot,ctl;long range,travel,v;
 if(click_hwnd && kind==2){
  w=win_get(click_hwnd);click_hwnd=0;
  if(w)notify(w,(int)(w->style&1),8,0);
  return 1;
 }
 if(drag_hwnd){
  w=win_get(drag_hwnd);
  if(!w){drag_hwnd=0;return 0;}
  bar=drag_bar;slot=scroll_slot(w,bar);
  if(!geometry(w,bar,&r)){drag_hwnd=0;return 1;}
  frame_point(w,rx,ry,&px,&py);at=(bar?py-r.y:px-r.x)-drag_offset-r.step;
  travel=r.len-3*r.step;if(at<0)at=0;if(at>travel)at=travel;
  range=(long)w->scroll_max[slot]-w->scroll_min[slot];
  v=w->scroll_min[slot]+(travel?((long)at*range+travel/2)/travel:0);
  drag_pos=(i16)v;
  notify(w,bar,kind==2?4:5,drag_pos);
  if(kind==2){drag_hwnd=0;notify(w,bar,8,0);}
  return 1;
 }
 if(!w||kind!=1)return 0;
 ctl=w->ctl==CTL_SCROLL;
 if(ctl&&(w->style&WS_DISABLED))return 1;
 frame_point(w,rx,ry,&px,&py);
 for(bar=0;bar<2;bar++){
  if(!geometry(w,bar,&r))continue;
  at=bar?py-r.y:px-r.x;cross=bar?px-r.x:py-r.y;
  if(at<0||at>=r.len||cross<0||cross>=r.cross)continue;
  slot=scroll_slot(w,bar);
  if(w->scroll_min[slot]>=w->scroll_max[slot]||!r.step)return 1;
  if(at>=r.thumb&&at<r.thumb+r.step){
   drag_hwnd=w->hwnd;drag_bar=bar;drag_offset=at-r.thumb;drag_pos=w->scroll_pos[slot];
  }else{
   notify(w,bar,at<r.step?0:at>=r.len-r.step?1:at<r.thumb?2:3,0);
   if(ctl)click_hwnd=w->hwnd;else notify(w,bar,8,0);
  }
  return 1;
 }
 return 0;
}
void scrollbar_forget(u16 hwnd)
{if(drag_hwnd==hwnd)drag_hwnd=0;if(click_hwnd==hwnd)click_hwnd=0;}
