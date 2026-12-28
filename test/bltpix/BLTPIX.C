/* Independent ordinary Win16 drawing/mapping/bitmap color witness. */
#include <windows.h>
static const COLORREF requested[16] = {
 RGB(0,0,0), RGB(128,0,0), RGB(0,128,0), RGB(128,128,0),
 RGB(0,0,128), RGB(128,0,128), RGB(0,128,128), RGB(192,192,192),
 RGB(128,128,128), RGB(255,0,0), RGB(0,255,0), RGB(255,255,0),
 RGB(0,0,255), RGB(255,0,255), RGB(0,255,255), RGB(255,255,255)
};
static COLORREF memexpect[4][16],screenexpect[4][16];
static HFILE report;
static void text(const char *s){_lwrite(report,s,lstrlen(s));}
static void hex(DWORD v)
{
 char b[9];int i;
 for(i=7;i>=0;i--){b[i]="0123456789ABCDEF"[(unsigned)v&15];v>>=4;}
 b[8]=0;text(b);
}
static void val(DWORD v){text(" ");hex(v);}
static void result(const char *tag,BOOL ok,int bad)
{ text(tag);val(ok);val((DWORD)bad);text("\r\n"); }
static void reset(HDC d)
{SetMapMode(d,MM_TEXT);SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);}
static void scaled(HDC d,int x,int y)
{SetMapMode(d,MM_ANISOTROPIC);SetWindowExt(d,1,1);SetViewportExt(d,4,4);
 SetWindowOrg(d,0,0);SetViewportOrg(d,x,y);}
static int inspect(HDC d,int ox,int oy,int scale,COLORREF (*expected)[16],int full)
{
 int x,y,a,b,bad=0;COLORREF c;
 for(y=0;y<4;y++)for(x=0;x<16;x++){
   if(full)for(b=0;b<scale;b++)for(a=0;a<scale;a++){
     c=GetPixel(d,ox+x*scale+a,oy+y*scale+b);
     if(c!=expected[y][x])bad++;
   } else {
     c=GetPixel(d,ox+x*scale+scale/2,oy+y*scale+scale/2);
     if(c!=expected[y][x])bad++;
   }
 }
 return bad;
}
LONG FAR PASCAL __export MainProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
 PAINTSTRUCT p;
 if(msg==WM_PAINT){BeginPaint(hwnd,&p);EndPaint(hwnd,&p);return 0;}
 return DefWindowProc(hwnd,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
 WNDCLASS wc;HWND hwnd;HDC dc,m;HBITMAP bm,old;
 int x,y,j,n,mode;BOOL ok;COLORREF r,s;
 DWORD start;MSG msg;
 (void)prev;(void)cmd;(void)show;
 report=_lcreat("BLTPIX.LOG",0);if(report==HFILE_ERROR)return 10;
 wc.style=CS_OWNDC;wc.lpfnWndProc=MainProc;wc.cbClsExtra=0;wc.cbWndExtra=0;
 wc.hInstance=h;wc.hIcon=0;wc.hCursor=LoadCursor(0,IDC_ARROW);
 wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
 wc.lpszMenuName=0;wc.lpszClassName="BltPix";
 if(!RegisterClass(&wc))return 11;
 hwnd=CreateWindow("BltPix","Blt and color oracle",WS_OVERLAPPEDWINDOW,20,20,260,215,0,0,h,0);
 if(!hwnd)return 12;
 ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);
 dc=GetDC(hwnd);m=CreateCompatibleDC(dc);bm=CreateCompatibleBitmap(dc,16,4);
 if(!dc||!m||!bm)return 13;
 old=SelectObject(m,bm);if(!old)return 14;
 for(y=0;y<4;y++)for(x=0;x<16;x++){
    j=(x+3*y)&15;r=requested[j];memexpect[y][x]=SetPixel(m,x,y,r);
    screenexpect[y][x]=SetPixel(dc,8+x,8+y,r);
 }
 n=0;for(y=0;y<4;y++)for(x=0;x<16;x++)if(GetPixel(m,x,y)!=memexpect[y][x])n++;
 result("MEMORY",TRUE,n);
 n=0;for(y=0;y<4;y++)for(x=0;x<16;x++){
   s=GetPixel(dc,8+x,8+y);if(s!=screenexpect[y][x]){
     n++;text("DIFF");val(x);val(y);val(screenexpect[y][x]);val(s);text("\r\n");
   }
 }
 result("SCREEN",TRUE,n);
 for(x=0;x<16;x++){
    text("COLOR");val(x);val(requested[x]);val(GetNearestColor(dc,requested[x]));
    val(memexpect[0][x]);val(GetPixel(m,x,0));val(screenexpect[0][x]);val(GetPixel(dc,8+x,8));text("\r\n");
 }
 ok=BitBlt(dc,8,16,16,4,m,0,0,SRCCOPY);
 result("BIT_DIRECT",ok,inspect(dc,8,16,1,memexpect,1));
 for(mode=1;mode<=3;mode++){
   x=8+(mode-1)*72;
   SetStretchBltMode(dc,mode);ok=StretchBlt(dc,x,30,64,16,m,0,0,16,4,SRCCOPY);
   text("STRETCH_MODE");val(mode);val(ok);val(inspect(dc,x,30,4,memexpect,0));text("\r\n");
 }
 SetStretchBltMode(dc,COLORONCOLOR);
 scaled(dc,8,60);ok=BitBlt(dc,0,0,16,4,m,0,0,SRCCOPY);
 reset(dc);result("BIT_MAPPED",ok,inspect(dc,8,60,4,memexpect,0));
 scaled(dc,80,60);SetStretchBltMode(dc,BLACKONWHITE);
 ok=StretchBlt(dc,0,0,16,4,m,0,0,16,4,SRCCOPY);
 reset(dc);result("STRETCH_MAPPED",ok,inspect(dc,80,60,4,memexpect,0));
 SetStretchBltMode(dc,COLORONCOLOR);SetViewportOrg(m,-1,-1);
 ok=StretchBlt(dc,8,90,64,16,m,1,1,16,4,SRCCOPY);
 result("STRETCH_SRC_ORG",ok,inspect(dc,8,90,4,memexpect,0));
 SetViewportOrg(m,0,0);
 /* Same colors in replicated rows: the saved icon's problem is not explained
    merely by palette differences if contiguous screen samples are inconsistent. */
 SetStretchBltMode(dc,COLORONCOLOR);
 ok=StretchBlt(dc,8,120,64,16,m,0,0,16,4,SRCCOPY);
 result("STRETCH_FULL",ok,inspect(dc,8,120,4,memexpect,1));
 text("COMPLETE\r\n");_lclose(report);
 start=GetTickCount();
 while(GetTickCount()-start<5000UL){
   while(PeekMessage(&msg,0,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
 }
 SelectObject(m,old);DeleteObject(bm);DeleteDC(m);ReleaseDC(hwnd,dc);DestroyWindow(hwnd);
 return 0;
}
