/* Actual original Win16 color-to-mono mask and E2 raster semantics. */
#include <windows.h>
#define W 17
#define H 4
#define E2 0x00e20746UL
static DWORD original(int x,int y)
{static const DWORD a[]={0,0x00008000UL,0x000000ffUL,0x00ffffffUL};return a[(x+3*y)&3];}
static int check(HINSTANCE inst)
{
 HDC screen=GetDC(0),d=CreateCompatibleDC(screen),other=CreateCompatibleDC(screen),m=CreateCompatibleDC(screen);
 HBITMAP image=LoadBitmap(inst,MAKEINTRESOURCE(1)),duplicate=LoadBitmap(inst,MAKEINTRESOURCE(1));
 HBITMAP mask=CreateBitmap(W,H,1,1,0),od,oo,om;HBRUSH silver,blue,red,ob;int x,y;DWORD want;
 if(!screen||!d||!other||!m||!image||!duplicate||!mask)return 1;
 od=SelectObject(d,image);oo=SelectObject(other,duplicate);om=SelectObject(m,mask);
 if(!od||!oo||!om)return 2;
 for(y=0;y<H;y++)for(x=0;x<W;x++)if(GetPixel(d,x,y)!=original(x,y)||GetPixel(other,x,y)!=original(x,y))return 3;
 silver=CreateSolidBrush(RGB(192,192,192));blue=CreateSolidBrush(RGB(0,0,255));red=CreateSolidBrush(RGB(255,0,0));
 if(!silver||!blue||!red)return 4;
 SetBkColor(d,RGB(0,128,0));if(!BitBlt(m,0,0,W,H,d,0,0,SRCCOPY))return 5;
 SetBkColor(d,RGB(255,255,255));SetTextColor(d,0);ob=SelectObject(d,silver);
 if(!ob||!BitBlt(d,0,0,W,H,m,0,0,E2))return 6;
 for(y=0;y<H;y++)for(x=0;x<W;x++){
  want=original(x,y)==RGB(0,128,0)?RGB(192,192,192):original(x,y);
  if(GetPixel(d,x,y)!=want||GetPixel(other,x,y)!=original(x,y))return 7;
 }
 SetBkColor(d,RGB(192,192,192));if(!BitBlt(m,0,0,W,H,d,0,0,SRCCOPY))return 8;
 SetBkColor(d,RGB(255,255,255));SelectObject(d,blue);
 if(!BitBlt(d,0,0,W,H,m,0,0,E2))return 9;
 if(SetPixel(d,1,0,RGB(0,128,0))!=RGB(0,128,0))return 10;
 for(y=0;y<H;y++)for(x=0;x<W;x++){
  want=original(x,y)==RGB(0,128,0)?RGB(0,0,255):original(x,y);
  if(x==1&&y==0)want=RGB(0,128,0);
  if(GetPixel(d,x,y)!=want||GetPixel(other,x,y)!=original(x,y))return 11;
 }
 if(!PatBlt(m,0,0,W,H,BLACKNESS)||SetPixel(m,0,0,RGB(255,255,255))!=RGB(255,255,255))return 12;
 SelectObject(d,ob);ob=SelectObject(other,red);SetBkColor(other,RGB(255,255,255));SetTextColor(other,0);
 if(!BitBlt(other,0,0,W,H,m,0,0,E2))return 13;
 for(y=0;y<H;y++)for(x=0;x<W;x++)if(GetPixel(other,x,y)!=((x||y)?original(x,y):RGB(255,0,0)))return 14;
 SelectObject(other,ob);SelectObject(d,od);SelectObject(other,oo);SelectObject(m,om);
 DeleteObject(silver);DeleteObject(blue);DeleteObject(red);DeleteObject(image);DeleteObject(duplicate);DeleteObject(mask);
 DeleteDC(d);DeleteDC(other);DeleteDC(m);ReleaseDC(0,screen);return 0;
}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
 int r=check(a);HFILE f;
 (void)b;(void)l;(void)n;f=_lcreat("ASREF.DAT",0);
 if(f==HFILE_ERROR)return 15;
 if(_lwrite(f,(LPCSTR)&r,2)!=2){_lclose(f);return 16;}
 if(_lclose(f)==HFILE_ERROR)return 17;return r;
}
