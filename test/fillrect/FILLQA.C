/* Original benign Win16 USER.81 compatible bitmap and display witness. */
#include <windows.h>
#define BLACK RGB(0,0,0)
#define WHITE RGB(255,255,255)
static int check_pixels(HDC d,int l,int t,int r,int b,int w,int h)
{
 int x,y;for(y=0;y<h;y++)for(x=0;x<w;x++)if(GetPixel(d,x,y)!=((x>=l&&x<r&&y>=t&&y<b)?WHITE:BLACK))return 0;
 return 1;
}
static int memory(int bits)
{
 HDC d=CreateCompatibleDC(NULL);HBITMAP bm,old;HBRUSH wb,bb,ob;RECT r;int rc=55;
 if(!d)return 51;bm=CreateBitmap(12,10,1,bits,NULL);if(!bm){DeleteDC(d);return 52;}
 old=SelectObject(d,bm);wb=GetStockObject(WHITE_BRUSH);bb=GetStockObject(BLACK_BRUSH);ob=SelectObject(d,bb);
 if(!old||!wb||!bb||!ob)goto done;
 SetRect(&r,2,2,6,5);if(!PatBlt(d,0,0,12,10,BLACKNESS)||!FrameRect(d,&r,wb)||GetPixel(d,2,2)!=WHITE||GetPixel(d,3,3)!=BLACK)goto done;
 rc=56;if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;
 SetROP2(d,R2_NOP);SetWindowOrg(d,1,2);SetViewportOrg(d,4,3);SetRect(&r,-1,0,5,4);
 rc=61;if(!FillRect(d,&r,wb))goto done;
 SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);
 rc=62;if(!check_pixels(d,2,1,8,5,12,10)||GetROP2(d)!=R2_NOP||SelectObject(d,ob)!=bb)goto done;
 SetROP2(d,R2_COPYPEN);rc=63;if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;
 SetRect(&r,-4,-3,4,3);if(!FillRect(d,&r,wb)||!check_pixels(d,0,0,4,3,12,10))goto done;
 rc=64;SetRect(&r,2,2,2,5);if(!FillRect(d,&r,GetStockObject(NULL_BRUSH))||!check_pixels(d,0,0,4,3,12,10))goto done;
 rc=65;if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;SetRect(&r,3,2,7,6);if(!FillRect(d,&r,(HBRUSH)(COLOR_WINDOW+1))||!check_pixels(d,3,2,7,6,12,10))goto done;
 rc=0;
done:
 SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);SelectObject(d,ob);SelectObject(d,old);DeleteObject(bm);DeleteDC(d);return rc;
}
static int display(void)
{
 HDC d=GetDC(NULL);RECT r;HBRUSH wb=GetStockObject(WHITE_BRUSH),bb=GetStockObject(BLACK_BRUSH),ob;int rc=70;
 if(!d||!wb||!bb)return 69;ob=SelectObject(d,bb);
 if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;
 SetROP2(d,R2_NOP);SetWindowOrg(d,1,2);SetViewportOrg(d,4,3);SetRect(&r,-1,0,5,4);
 rc=71;if(!FillRect(d,&r,wb))goto done;
 SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);
 rc=72;if(!check_pixels(d,2,1,8,5,12,10)||GetROP2(d)!=R2_NOP||SelectObject(d,ob)!=bb)goto done;
 rc=0;
done: SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);SelectObject(d,ob);ReleaseDC(NULL,d);return rc;
}
static WORD rows[8]={0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055};
static int style(void)
{
 HDC d=GetDC(NULL);HBITMAP bm=0;HBRUSH pat=0,ob=0,bb;RECT r;int x,y,rc=80;
 if(!d)return 79;bb=GetStockObject(BLACK_BRUSH);ob=SelectObject(d,bb);
 if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;SetRect(&r,2,1,7,5);
 if(!FillRect(d,&r,(HBRUSH)(COLOR_WINDOW+1))||!check_pixels(d,2,1,7,5,12,10))goto done;
 bm=CreateBitmap(8,8,1,1,rows);if(!bm||!(pat=CreatePatternBrush(bm)))goto done;
 if(!DeleteObject(bm))goto done;bm=0;SetTextColor(d,BLACK);SetBkColor(d,WHITE);SetBrushOrg(d,1,2);SetROP2(d,R2_NOP);
 if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;SetRect(&r,3,2,10,8);
 rc=81;if(!FillRect(d,&r,pat))goto done;
 rc=82;for(y=0;y<10;y++)for(x=0;x<12;x++){
  COLORREF c=x>=3&&x<10&&y>=2&&y<8&&!(((x-1)^(y-2))&1)?WHITE:BLACK;
  if(GetPixel(d,x,y)!=c)goto done;
 }
 if(GetROP2(d)!=R2_NOP||SelectObject(d,ob)!=bb)goto done;rc=0;
done: if(ob)SelectObject(d,ob);if(pat)DeleteObject(pat);if(bm)DeleteObject(bm);ReleaseDC(NULL,d);return rc;
}
#ifdef FILL_REGION
static int region(void)
{
 HDC d=GetDC(NULL);RECT r;int rc=85,save;
 if(!d)return 84;if(!PatBlt(d,0,0,12,10,BLACKNESS))goto done;
 save=SaveDC(d);if(!save||IntersectClipRect(d,3,2,8,6)!=SIMPLEREGION)goto done;
 SetRect(&r,0,0,11,9);if(!FillRect(d,&r,GetStockObject(WHITE_BRUSH))||!RestoreDC(d,save))goto done;
 rc=86;if(!check_pixels(d,3,2,8,6,12,10))goto done;rc=0;
done: ReleaseDC(NULL,d);return rc;
}
#endif
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR cmd,int show){(void)h;(void)p;(void)show;
#ifdef FILL_REGION
 if(*cmd=='R')return region();
#endif
 if(*cmd=='D')return display();if(*cmd=='S')return style();return memory(*cmd=='C'?4:1);}
