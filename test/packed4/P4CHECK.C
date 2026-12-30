/* SPDX-License-Identifier: MIT
 * Win16 integration check. Run with w16p4 and finish with Alt+F4.
 * The four rows use Escape, BitBlt, StretchBlt and a clipped odd span.
 * Copying these patterns back through GetPixel must preserve the colors. */
#include <windows.h>
#include <string.h>

#define PACKED4 0x5744
typedef struct {
    short left,top;
    WORD width,rows,pitch;
    unsigned char sx,sy;
    const unsigned char FAR *bits;
} Strip;
typedef char checked_size[sizeof(Strip)==16 ? 1 : -1];
static unsigned char pixels[16][64];
static int result=9;

static int draw(HDC dc)
{
    WORD code=PACKED4;
    HDC mem;
    HBITMAP bitmap=0,prev=0;
    int x,y,rc=11;
    Strip b;
    if(Escape(dc,QUERYESCSUPPORT,sizeof(code),(LPCSTR)&code,NULL)<=0) return 10;
    mem=CreateCompatibleDC(dc);
    if(!mem) return rc;
    if(Escape(mem,QUERYESCSUPPORT,sizeof(code),(LPCSTR)&code,NULL)>0) goto done;
    for(y=0;y<16;y++)
        for(x=0;x<64;x++) {
            int v=y<12 ? (x/4+y)&15 : (2*x+y)&15;
            pixels[y][x]=(unsigned char)((v<<4)|(y<12 ? v : (v+1)&15));
        }
    bitmap=CreateBitmap(128,16,1,4,pixels);
    rc=12;
    if(!bitmap || !(prev=SelectObject(mem,bitmap))) goto done;
    b.left=8; b.top=8; b.width=128; b.rows=16;
    b.pitch=63; b.sx=b.sy=2; b.bits=pixels[0];
    rc=13;
    if(Escape(dc,PACKED4,sizeof(b),(LPCSTR)&b,NULL)>0) goto done;
    b.pitch=64;
    if(Escape(dc,PACKED4,sizeof(b),(LPCSTR)&b,NULL)<=0) goto done;
    rc=14;
    if(!BitBlt(dc,8,48,128,16,mem,0,0,SRCCOPY)) goto done;
    rc=15;
    if(!StretchBlt(dc,8,72,128,16,mem,0,0,128,16,SRCCOPY)) goto done;
    rc=16;
    if(!BitBlt(dc,-3,96,128,16,mem,0,0,SRCCOPY)) goto done;
    rc=17;
    for(x=0;x<128;x+=8){
        DWORD color=GetPixel(mem,x,0);
        if(color==0xffffffffUL || GetPixel(dc,8+2*x,9)!=color ||
           GetPixel(dc,8+x,48)!=color || GetPixel(dc,8+x,72)!=color ||
           GetPixel(dc,x,96)!=GetPixel(mem,x+3,0)) goto done;
    }
    /* Exercise the rightmost partial byte and all vertical repeats. */
    rc=18;
    if(GetPixel(dc,124,111)!=GetPixel(mem,127,15) ||
       GetPixel(dc,263,39)!=GetPixel(mem,127,15) ||
       GetPixel(dc,0,110)!=GetPixel(mem,3,14) ||
       GetPixel(dc,123,110)!=GetPixel(mem,126,14)) goto done;
    rc=0;
done:
    if(prev) SelectObject(mem,prev);
    if(bitmap) DeleteObject(bitmap);
    DeleteDC(mem);
    return rc;
}
LONG FAR PASCAL __export CheckProc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT ps;
    switch(msg) {
    case WM_PAINT:
        BeginPaint(w,&ps);
        result=draw(ps.hdc);
        EndPaint(w,&ps);
        return 0;
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE) { PostMessage(w,WM_CLOSE,0,0); return 0; }
        break;
    case WM_DESTROY:
        PostQuitMessage(result);
        return 0;
    }
    return DefWindowProc(w,msg,wp,lp);
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE old,LPSTR line,int show)
{
    WNDCLASS wc;
    MSG msg;
    HWND w;
    (void)line;(void)old;
    memset(&wc,0,sizeof(wc));
    wc.lpfnWndProc=CheckProc;
    wc.hInstance=h;
    wc.hbrBackground=GetStockObject(BLACK_BRUSH);
    wc.lpszClassName="P4CHECK";
    if(!RegisterClass(&wc)) return 1;
    w=CreateWindow("P4CHECK","P4CHECK",WS_POPUP,0,0,320,200,NULL,NULL,h,NULL);
    if(!w) return 2;
    ShowWindow(w,show);
    while(GetMessage(&msg,NULL,0,0)) DispatchMessage(&msg);
    return result;
}
