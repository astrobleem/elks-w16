#include <windows.h>
static BYTE patbits[]={0xa0,0,0x40,0};
static POINT p[]={{-2,1},{9,1},{9,4},{3,4},{3,7},{-2,7}};
int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR s,int show) {
 HDC d; HBITMAP pat,mask,oldmap; HBRUSH b,ob; HPEN op; int x,y,i,px,py,inside,bit; COLORREF want;
 (void)h;(void)prev;(void)s;(void)show;
 d=CreateCompatibleDC(NULL);if(!d)return 2;
 mask=CreateBitmap(8,8,1,1,0);if(!mask)return 3;
 oldmap=SelectObject(d,mask);
 pat=CreateBitmap(3,2,1,1,patbits);if(!pat)return 4;
 b=CreatePatternBrush(pat);if(!b||!DeleteObject(pat))return 5;
 op=SelectObject(d,GetStockObject(NULL_PEN));ob=SelectObject(d,b);
 for(i=0;i<2;i++) {
   if(!PatBlt(d,0,0,8,8,WHITENESS))return 6;
   SetTextColor(d,i?RGB(0,0,0):RGB(255,255,255));SetBkColor(d,i?RGB(255,255,255):RGB(0,0,0));
   SetBrushOrg(d,i?2:-1,i?-3:2);
   if(!Polygon(d,p,6))return 7;
   for(y=0;y<8;y++)for(x=0;x<8;x++){
    inside=y>=1&&y<7&&(y<4||x<3);
    px=((x-(i?2:-1))%3+3)%3;py=((y-(i?-3:2))%2+2)%2;
    bit=(patbits[2*py]>>(7-px))&1;
    want=(!inside||(i?bit:!bit))?RGB(255,255,255):RGB(0,0,0);
    if(GetPixel(d,x,y)!=want)return (i?150:20)+y*8+x;
   }
 }
 SelectObject(d,ob);SelectObject(d,op);SelectObject(d,oldmap);
 if(!DeleteObject(b)||!DeleteObject(mask)||!DeleteDC(d))return 8;
 return 0;
}
