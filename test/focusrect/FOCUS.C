/* Native Win16 USER.466 witness. Drives the built runtime's actual drawing
 * and GetPixel paths; no simulated Windows or Nano-X API at test time. */
#include <windows.h>

#define BLACK RGB(0,0,0)
#define WHITE RGB(255,255,255)

static int bitmap_test(HDC display)
{
    HDC mem=CreateCompatibleDC(display);
    HBITMAP bitmap=0, previous=0;
    RECT r={2,2,10,8};
    int result=10,x,y;
    if(!mem) return result;
    bitmap=CreateBitmap(16,12,1,1,NULL);
    if(!bitmap||!(previous=(HBITMAP)SelectObject(mem,bitmap)))goto done;
    if(!PatBlt(mem,0,0,16,12,BLACKNESS))goto done;
    SetROP2(mem,R2_NOP);
    SetBkMode(mem,OPAQUE);
    SetTextColor(mem,RGB(255,0,0));
    DrawFocusRect(mem,&r);
    result=11;
    for(y=1;y<=8;y++)for(x=1;x<=10;x++){
        int edge=x>=2&&x<10&&y>=2&&y<8&&
            (x==2||x==9||y==2||y==7)&&((x^y)&1);
        if(GetPixel(mem,x,y)!=(edge?WHITE:BLACK))goto done;
    }
    DrawFocusRect(mem,&r);
    result=12;
    for(y=1;y<=8;y++)for(x=1;x<=10;x++)
        if(GetPixel(mem,x,y)!=BLACK)goto done;
    result=13;
    if(SetROP2(mem,R2_NOP)!=R2_NOP||SetBkMode(mem,OPAQUE)!=OPAQUE)goto done;
    result=0;
done:
    if(previous)SelectObject(mem,previous);
    if(bitmap)DeleteObject(bitmap);
    DeleteDC(mem);return result;
}

int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR line,int show)
{
    HDC d=GetDC(NULL);
    RECT r={3,3,11,10};
    int result=2;
    (void)instance;(void)previous;(void)line;(void)show;
    if(!d)return result;
    if(!PatBlt(d,2,2,18,12,BLACKNESS))goto done;
    SetROP2(d,R2_NOP);
    SetBkMode(d,OPAQUE);
    DrawFocusRect(d,&r);
    result=3;
    /* Exact phase and edge positions from the Windows 3.0 VGA root DC. */
    if(GetPixel(d,3,3)!=BLACK||GetPixel(d,4,3)!=WHITE||
        GetPixel(d,3,4)!=WHITE||GetPixel(d,10,5)!=WHITE||
        GetPixel(d,6,9)!=WHITE||GetPixel(d,7,9)!=BLACK||
        GetPixel(d,8,6)!=BLACK||GetPixel(d,2,3)!=BLACK)goto done;
    DrawFocusRect(d,&r);
    result=4;
    if(GetPixel(d,4,3)!=BLACK||GetPixel(d,3,4)!=BLACK||
        GetPixel(d,10,5)!=BLACK||GetPixel(d,6,9)!=BLACK||
        SetROP2(d,R2_NOP)!=R2_NOP||SetBkMode(d,OPAQUE)!=OPAQUE)goto done;
    SetBrushOrg(d,1,0);
    DrawFocusRect(d,&r);
    result=7;
    if(GetPixel(d,3,3)!=WHITE||GetPixel(d,4,3)!=BLACK)goto done;
    DrawFocusRect(d,&r);
    if(GetPixel(d,3,3)!=BLACK||GetBrushOrg(d)!=1)goto done;
    SetBrushOrg(d,0,0);
    /* A clipped top/left edge is not relocated to the device boundary. */
    if(!PatBlt(d,0,0,10,10,BLACKNESS))goto done;
    SetRect(&r,-3,-3,7,7);
    DrawFocusRect(d,&r);
    result=5;
    if(GetPixel(d,0,0)!=BLACK||GetPixel(d,0,2)!=BLACK||
        GetPixel(d,2,0)!=BLACK||GetPixel(d,6,1)!=WHITE||
        GetPixel(d,1,6)!=WHITE||GetPixel(d,6,6)!=BLACK)goto done;
    DrawFocusRect(d,&r);
    result=6;
    if(GetPixel(d,6,1)!=BLACK||GetPixel(d,1,6)!=BLACK||
        GetPixel(d,6,6)!=BLACK)goto done;
    result=bitmap_test(d);
done:
    ReleaseDC(NULL,d);return result;
}
