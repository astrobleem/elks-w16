/* Standard Win3 VGA reports 96 logical pixels per inch, independent of the
 * display's physical size. Other W16 modes retain their existing values. */
#include <windows.h>
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
    HDC dc=GetDC(0);int x,y,dx,dy,r=0;
    (void)a;(void)b;(void)l;(void)n;
    if(!dc)return 1;
    x=GetDeviceCaps(dc,HORZRES);y=GetDeviceCaps(dc,VERTRES);
    dx=GetDeviceCaps(dc,LOGPIXELSX);dy=GetDeviceCaps(dc,LOGPIXELSY);
    if(x==640&&y==480){
        if(dx!=96||dy!=96)r=2;
        else if(MulDiv(dy,24,144)!=16||MulDiv(dy,20,144)!=13)r=3;
    }else if(x==320&&y==200){
        if(dx!=34||dy!=28)r=4;
    }else r=5; /* do not claim a mode we did not exercise */
    ReleaseDC(0,dc);return r;
}
