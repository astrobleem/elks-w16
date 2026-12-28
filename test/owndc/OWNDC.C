/* Ordinary Win16 private and common DC lifecycle witness. */
#include <windows.h>
static HWND first;
static HDC firstdc;
static int paint_check,paint_ok;
static const COLORREF checkcolor=RGB(10,20,30);

static int mapped(HDC dc)
{
    POINT p;
    p.x=1;p.y=2;
    LPtoDP(dc,&p,1);
    return GetMapMode(dc)==MM_ANISOTROPIC&&GetTextColor(dc)==checkcolor&&
           p.x==13&&p.y==25;
}

LONG FAR PASCAL __export OwnProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC dc;
    switch(msg){
    case WM_PAINT:
        dc=BeginPaint(hwnd,&ps);
        if(paint_check&&hwnd==first){
            paint_ok=(dc==firstdc&&mapped(dc));
            TextOut(dc,2,3,"OwnDC",5);
        }
        EndPaint(hwnd,&ps);
        return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

static void record(const char *s)
{
    HFILE f=_lcreat("OWNDC.LOG",0);
    if(f!=HFILE_ERROR){
        _lwrite(f,s,lstrlen(s));_lclose(f);
    }
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
    WNDCLASS c;
    HWND b,common,again;
    HDC dc,bd,cd;
    int i;
    (void)prev;(void)cmd;(void)show;
    c.style=CS_OWNDC;c.lpfnWndProc=OwnProc;c.cbClsExtra=0;c.cbWndExtra=0;
    c.hInstance=h;c.hIcon=0;c.hCursor=LoadCursor(0,IDC_ARROW);
    c.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszMenuName=0;c.lpszClassName="OwnDC";
    if(!RegisterClass(&c))return 10;
    c.style=0;c.lpszClassName="CommonDC";
    if(!RegisterClass(&c))return 11;
    first=CreateWindow("OwnDC","Private DC",WS_OVERLAPPEDWINDOW,20,20,220,130,0,0,h,0);
    b=CreateWindow("OwnDC","Other DC",WS_OVERLAPPEDWINDOW,250,20,140,100,0,0,h,0);
    common=CreateWindow("CommonDC","Common DC",WS_OVERLAPPEDWINDOW,20,160,140,100,0,0,h,0);
    if(!first||!b||!common)return 12;
    dc=GetDC(first);firstdc=dc;if(!dc)return 13;
    SetMapMode(dc,MM_ANISOTROPIC);
    SetWindowExt(dc,1,1);SetViewportExt(dc,2,3);
    SetViewportOrg(dc,11,19);
    SetTextColor(dc,checkcolor);
    if(!mapped(dc)||!ReleaseDC(first,dc))return 14;
    dc=GetDC(first);
    if(dc!=firstdc||!mapped(dc))return 15;
    bd=GetDC(b);
    if(!bd||bd==dc||GetMapMode(bd)!=MM_TEXT||!ReleaseDC(b,bd))return 16;
    cd=GetDC(common);
    if(!cd)return 17;
    SetMapMode(cd,MM_ANISOTROPIC);
    if(!ReleaseDC(common,cd))return 18;
    cd=GetDC(common);
    if(!cd||GetMapMode(cd)!=MM_TEXT||!ReleaseDC(common,cd))return 19;
    if(!ReleaseDC(first,dc))return 20;
    paint_check=1;
    ShowWindow(first,SW_SHOW);
    InvalidateRect(first,0,TRUE);UpdateWindow(first);
    if(!paint_ok)return 21;
    dc=GetDC(first);
    if(dc!=firstdc||!mapped(dc)||!ReleaseDC(first,dc))return 22;
    DestroyWindow(first);DestroyWindow(b);DestroyWindow(common);
    for(i=0;i<18;i++){
        again=CreateWindow("OwnDC","Repeat",WS_OVERLAPPEDWINDOW,20,20,120,80,0,0,h,0);
        if(!again)return 23;
        dc=GetDC(again);
        if(!dc||GetMapMode(dc)!=MM_TEXT||GetTextColor(dc)!=RGB(0,0,0)||
           !ReleaseDC(again,dc))return 24;
        DestroyWindow(again);
    }
    record("PASS: private DC identity, mapping/color, paint, distinct windows, common reset and 18 destruction cycles\r\n");
    return 0;
}
