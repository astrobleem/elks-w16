/* Win3.0 Programmer's Reference p.4-466: numeric precision zero means one.
 * Use only two separately allocated, locked, app-owned 128-byte buffers,
 * with guard bytes around the input and output in each ordinary call. */
#include <windows.h>
#define SPACE 128
#define GUARD 8
static LPSTR output,format;
static int failures,trials,bad;
static void prepare(LPCSTR spec)
{
    unsigned i;
    for(i=0;i<SPACE;i++){output[i]=(char)0xa5;format[i]=(char)0xa5;}
    for(i=0;spec[i];i++)format[GUARD+i]=spec[i];
    format[GUARD+i]=0;
}
static void verify(LPCSTR spec,LPCSTR wanted,int n)
{
    int i,k=0;
    ++trials;
    if(n<0||n>=SPACE-GUARD){bad=1;return;}
    for(i=0;i<GUARD;i++)
        if((BYTE)output[i]!=0xa5||(BYTE)format[i]!=0xa5)bad=1;
    if(output[GUARD+n])bad=1;
    for(i=GUARD+n+1;i<SPACE;i++)if((BYTE)output[i]!=0xa5)bad=1;
    for(i=0;spec[i];i++)if(format[GUARD+i]!=spec[i])bad=1;
    if(format[GUARD+i])bad=1;
    for(i=GUARD+i+1;i<SPACE;i++)if((BYTE)format[i]!=0xa5)bad=1;
    while(wanted[k])++k;
    if(n!=k){++failures;return;}
    for(i=0;i<k;i++)if(output[GUARD+i]!=wanted[i]){++failures;return;}
}
#define RUN(f,s,v) do { prepare(f); verify(f,s,wsprintf(output+GUARD,format+GUARD,v)); } while(0)
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    HGLOBAL a,b;
    (void)inst;(void)prev;(void)cmd;(void)show;
    a=GlobalAlloc(GMEM_MOVEABLE,SPACE);
    b=GlobalAlloc(GMEM_MOVEABLE,SPACE);
    if(!a||!b){bad=1;goto done;}
    output=(LPSTR)GlobalLock(a);format=(LPSTR)GlobalLock(b);
    if(!output||!format||output==format){bad=1;goto done;}
    RUN("%.0d","0",0);
    RUN("%.d","0",0);
    RUN("%.0i","0",0);
    RUN("%.0u","0",0u);
    RUN("%.0x","0",0u);
    RUN("%.0X","0",0u);
    RUN("%.0ld","0",0L);
    RUN("%.0lu","0",0UL);
    RUN("%.lx","0",0UL);
    RUN("%.0lX","0",0UL);
    RUN("%4.0d","   0",0);
    RUN("%-4.0d","0   ",0);
    RUN("%4.d","   0",0);
    /* Existing nonzero precision, negative, width and string behavior. */
    RUN("%d","0",0);
    RUN("%.1d","0",0);
    RUN("%.3d","000",0);
    RUN("%.0d","7",7);
    RUN("%.0d","-7",-7);
    RUN("%4.0d","  12",12);
    RUN("%.2d","-07",-7);
    RUN("%4.2s","  ab",(LPSTR)"abcd");
done:
    if(output)GlobalUnlock(a);
    if(format)GlobalUnlock(b);
    if(a&&GlobalFree(a))bad=1;
    if(b&&GlobalFree(b))bad=1;
    if(bad||trials!=21)return 90;
    return failures?40+failures:0;
}
