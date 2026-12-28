/* Ordinary Win16 raster witness using independently authored pixel patterns. */
#include <windows.h>
#include <string.h>
static char cls[]="SpriteRop";
LRESULT CALLBACK __export wndproc(HWND h,UINT m,WPARAM w,LPARAM l)
{
    if(m==WM_KEYDOWN&&(w=='Q'||w==VK_ESCAPE)){PostQuitMessage(0);return 0;}
    if(m==WM_CLOSE){PostQuitMessage(0);return 0;}
    return DefWindowProc(h,m,w,l);
}
static int ink(int x,int y){return x<3||y==2||(x<y&&((x+y)&1));}
static COLORREF color(int white){return white?RGB(255,255,255):RGB(0,0,0);}
int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
    HDC dc, a, b, pool[40]; HBITMAP src,dst; HGDIOBJ olda,oldb;
    WNDCLASS wc; HWND win; RECT rect; MSG msg; int i,x,y;
    (void)prev;(void)cmd;(void)show;
    for(i=0;i<40;i++){pool[i]=CreateCompatibleDC(NULL);if(!pool[i])return 31;}
    if(CreateCompatibleDC(NULL))return 32;
    if(!DeleteDC(pool[20]))return 33;
    if((pool[20]=CreateCompatibleDC(NULL))==NULL)return 34;
    for(i=0;i<40;i++)if(!DeleteDC(pool[i]))return 35;
    memset(&wc,0,sizeof(wc));wc.hInstance=h;wc.lpfnWndProc=wndproc;
    wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);wc.lpszClassName=cls;
    if(!RegisterClass(&wc))return 36;
    win=CreateWindow(cls,"Sprite ROP witness",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,
                     10,10,220,130,NULL,NULL,h,NULL);
    if(!win)return 37;
    ShowWindow(win,SW_SHOW);UpdateWindow(win);
    dc=GetDC(win);a=CreateCompatibleDC(dc);b=CreateCompatibleDC(dc);
    if(!dc||!a||!b)return 38;
    src=CreateCompatibleBitmap(dc,17,13);dst=CreateCompatibleBitmap(dc,19,15);
    if(!src||!dst)return 39;
    olda=SelectObject(a,src);oldb=SelectObject(b,dst);
    if(!olda||!oldb)return 40;
    for(y=0;y<13;y++)for(x=0;x<17;x++)if(SetPixel(a,x,y,color(ink(x,y)))!=color(ink(x,y)))return 41;
    if(!StretchBlt(b,2,1,17,13,a,17,0,-17,13,SRCCOPY))return 42;
    for(y=0;y<13;y++)for(x=0;x<17;x++)
        if(GetPixel(b,x+2,y+1)!=color(ink(16-x,y)))return 43;
    if(!StretchBlt(b,2,1,17,13,a,17,13,-17,-13,NOTSRCCOPY))return 44;
    for(y=0;y<13;y++)for(x=0;x<17;x++)
        if(GetPixel(b,x+2,y+1)!=color(!ink(16-x,12-y)))return 45;
    SetRect(&rect,10,25,78,64);FillRect(dc,&rect,GetStockObject(BLACK_BRUSH));
    if(!BitBlt(dc,16,30,17,13,a,0,0,SRCINVERT))return 46;
    if(!BitBlt(dc,46,30,17,13,a,0,0,SRCINVERT))return 47;
    if(!BitBlt(dc,46,30,17,13,a,0,0,SRCINVERT))return 48;
    for(y=0;y<13;y++)for(x=0;x<17;x++){
        if(GetPixel(dc,x+16,y+30)!=color(ink(x,y)))return 49;
        if(GetPixel(dc,x+46,y+30)!=color(0))return 50;
    }
    TextOut(dc,8,2,"SPRITE ROP PASS",15);
    TextOut(dc,8,68,"XOR ONCE  /  XOR TWICE",21);
    SelectObject(a,olda);SelectObject(b,oldb);
    if(!DeleteObject(src)||!DeleteObject(dst)||!DeleteDC(a)||!DeleteDC(b))return 51;
    ReleaseDC(win,dc);
    while(GetMessage(&msg,NULL,0,0)){TranslateMessage(&msg);DispatchMessage(&msg);}
    return 0;
}
