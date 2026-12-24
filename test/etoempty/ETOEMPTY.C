/* Empty-glyph ExtTextOut is a real opaque background fill. This independent
 * bitmap witness runs on original Windows 3.0 VGA and W16. No app resources. */
#include <windows.h>
static void rect(RECT*r,int l,int t,int x,int y){r->left=l;r->top=t;r->right=x;r->bottom=y;}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
 HDC scr=GetDC(0),dc;HBITMAP bm,mono,old;RECT r;int x,y;DWORD want;
 (void)a;(void)b;(void)l;(void)n;
 if(!scr)return 1;dc=CreateCompatibleDC(scr);bm=CreateCompatibleBitmap(scr,8,6);
 if(!dc||!bm)return 2;old=SelectObject(dc,bm);if(!old)return 3;
 if(!PatBlt(dc,0,0,8,6,BLACKNESS))return 4;
 SetBkColor(dc,RGB(255,0,0));SetTextColor(dc,RGB(0,255,255));
 SetBkMode(dc,TRANSPARENT);SetROP2(dc,R2_XORPEN);
 rect(&r,-2,1,5,4);if(!ExtTextOut(dc,30000,-30000,ETO_OPAQUE,&r,0,0,0))return 5;
 SetBkColor(dc,RGB(0,255,0));rect(&r,3,2,8,5);
 if(!ExtTextOut(dc,1,2,ETO_OPAQUE|ETO_CLIPPED,&r,0,0,0))return 6;
 SetBkColor(dc,RGB(0,0,255));SetViewportOrg(dc,2,-1);rect(&r,0,0,2,3);
 if(!ExtTextOut(dc,1,1,ETO_OPAQUE,&r,0,0,0))return 7;
 SetViewportOrg(dc,0,0);
 rect(&r,5,5,1,1);if(!ExtTextOut(dc,0,0,ETO_OPAQUE,&r,0,0,0))return 8;
 rect(&r,2,2,2,5);if(!ExtTextOut(dc,0,0,ETO_OPAQUE,&r,0,0,0))return 9;
 if(!ExtTextOut(dc,0,0,ETO_OPAQUE,0,0,0,0)||!ExtTextOut(dc,0,0,0,0,0,0,0))return 10;
 if(GetBkColor(dc)!=RGB(0,0,255)||GetTextColor(dc)!=RGB(0,255,255)||
    SetBkMode(dc,TRANSPARENT)!=TRANSPARENT||GetROP2(dc)!=R2_XORPEN)return 11;
 for(y=0;y<6;y++)for(x=0;x<8;x++){
  want=RGB(0,0,0);
  if(x<5&&y>=1&&y<4)want=RGB(255,0,0);
  if(x>=3&&y>=2&&y<5)want=RGB(0,255,0);
  if((x>=2&&x<4&&y<2)||(x>=1&&x<5&&y>=1&&y<5))want=RGB(0,0,255);
  if(GetPixel(dc,x,y)!=want)return 12;
 }
 mono=CreateBitmap(8,6,1,1,0);if(!mono||SelectObject(dc,mono)!=bm)return 13;
 if(!PatBlt(dc,0,0,8,6,BLACKNESS))return 14;
 SetBkColor(dc,RGB(255,255,255));rect(&r,1,1,7,5);
 if(!ExtTextOut(dc,0,0,ETO_OPAQUE,&r,0,0,0))return 15;
 SetBkColor(dc,RGB(0,0,0));rect(&r,3,2,5,4);
 if(!ExtTextOut(dc,0,0,ETO_OPAQUE,&r,0,0,0))return 16;
 for(y=0;y<6;y++)for(x=0;x<8;x++){
  want=x>=1&&x<7&&y>=1&&y<5&&!(x>=3&&x<5&&y>=2&&y<4)?RGB(255,255,255):0;
  if(GetPixel(dc,x,y)!=want)return 17;
 }
 SelectObject(dc,old);DeleteObject(mono);DeleteObject(bm);DeleteDC(dc);ReleaseDC(0,scr);
 return 0;
}
