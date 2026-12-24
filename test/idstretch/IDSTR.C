/* Equal source/destination extents: true SRCCOPY on owned memory DCs,
 * all three legal stretch modes, synchronized clip and viewport origins. */
#include <windows.h>
static DWORD pix(int x,int y){
 static const DWORD p[]={0x000000ffUL,0x0000ff00UL,0x00ff0000UL,0x00ffffffUL};
 return p[(x+3*y)&3];
}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
 HDC scr=GetDC(0),src,dst;HBITMAP s,d,oldsrc,olddst;int mode,x,y;DWORD want;
 (void)a;(void)b;(void)l;(void)n;
 if(!scr)return 1;src=CreateCompatibleDC(scr);dst=CreateCompatibleDC(scr);
 s=CreateCompatibleBitmap(scr,8,6);d=CreateCompatibleBitmap(scr,12,8);
 if(!src||!dst||!s||!d)return 2;oldsrc=SelectObject(src,s);olddst=SelectObject(dst,d);
 if(!oldsrc||!olddst)return 3;
 for(y=0;y<6;y++)for(x=0;x<8;x++)if(SetPixel(src,x,y,pix(x,y))!=pix(x,y))return 4;
 for(mode=1;mode<=3;mode++){
  if(!SetStretchBltMode(dst,mode)||!PatBlt(dst,0,0,12,8,BLACKNESS))return 5;
  if(!StretchBlt(dst,-2,1,8,6,src,0,0,8,6,SRCCOPY))return 6;
  for(y=0;y<8;y++)for(x=0;x<12;x++){
   want=x<6&&y>=1&&y<7?pix(x+2,y-1):0;
   if(GetPixel(dst,x,y)!=want)return 7;
  }
  SetViewportOrg(dst,2,-1);SetViewportOrg(src,-2,1);
  if(!StretchBlt(dst,1,2,3,4,src,3,-1,3,4,SRCCOPY))return 8;
  SetViewportOrg(dst,0,0);SetViewportOrg(src,0,0);
  for(y=0;y<8;y++)for(x=0;x<12;x++){
   want=x<6&&y>=1&&y<7?pix(x+2,y-1):0;
   if(x>=3&&x<6&&y>=1&&y<5)want=pix(x-2,y-1);
   if(GetPixel(dst,x,y)!=want)return 9;
  }
 }
 SelectObject(src,oldsrc);SelectObject(dst,olddst);DeleteObject(s);DeleteObject(d);DeleteDC(src);DeleteDC(dst);ReleaseDC(0,scr);return 0;
}
