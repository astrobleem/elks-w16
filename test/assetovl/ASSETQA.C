/* Original Win16 asset bank fixture: DIB scan bands, native palette, flood,
 * same-bitmap overlap and independent/nested cold-bank invocation. */
#include <windows.h>
#include <string.h>
#define BLACK RGB(0,0,0)
#define WHITE RGB(255,255,255)
#define RED RGB(255,0,0)
#define BLUE RGB(0,0,255)
static HBITMAP witness;
static int callbacks,bad,check_asset;
static BYTE raw[8]={0x80,0,0x40,0,0x20,0,0x10,0};
static BYTE io[16];
static BYTE bits[16]={0x11,0,0,0,0x22,0,0,0,0x44,0,0,0,0x88,0,0,0};
static struct {BITMAPINFOHEADER h;RGBQUAD colors[16];} info;

void CALLBACK __export callback(int x,int y,LPARAM value)
{
 RECT r;POINT p;p.x=x;p.y=y;
 SetRect(&r,0,0,20,20);
 if(value!=0x31415926L||x!=callbacks+1||y!=2||!PtInRect(&r,p))bad=1;
 if(check_asset){memset(io,0,sizeof(io));if(GetBitmapBits(witness,8,io)!=8L||memcmp(io,raw,8))bad=2;}
 ++callbacks;
}
static int invoke_line(HINSTANCE inst,int asset,int expected)
{
 FARPROC proc=MakeProcInstance((FARPROC)callback,inst);
 if(!proc)return 0;callbacks=bad=0;check_asset=asset;
 LineDDA(1,2,6,2,(LINEDDAPROC)proc,0x31415926L);
 FreeProcInstance(proc);return callbacks==expected&&!bad;
}
static void header(void)
{
 memset(&info,0,sizeof(info));info.h.biSize=40;info.h.biWidth=8;info.h.biHeight=4;
 info.h.biPlanes=1;info.h.biBitCount=1;info.h.biCompression=BI_RGB;info.h.biClrUsed=2;
 info.colors[1].rgbRed=info.colors[1].rgbGreen=info.colors[1].rgbBlue=255;
}
static DWORD expected(int x,int y)
{return bits[(3-y)*4]&(0x80>>x)?WHITE:BLACK;}
static int check_image(HDC dc,int x0,int y0)
{int x,y;for(y=0;y<4;y++)for(x=0;x<8;x++)if(GetPixel(dc,x+x0,y+y0)!=expected(x,y))return 0;return 1;}
static DWORD stripe(int x){static const DWORD p[]={RED,BLUE,WHITE,BLACK,RED,BLUE,WHITE,BLACK};return p[x&7];}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int show)
{
 HDC scr,m,d;HBITMAP mono=0,color=0,dest=0,indirect=0,oldm=0,oldd=0;BITMAP bm;HBRUSH red=0,oldbrush=0;
 HICON icon,copy;int x,y,rc=1;char mode;(void)prev;(void)show;
 while(args&&*args==' ')args++;mode=args?*args:0;
 scr=GetDC(0);m=CreateCompatibleDC(scr);d=CreateCompatibleDC(scr);
 witness=CreateBitmap(8,4,1,1,raw);
 if(!scr||!m||!d||!witness)return 2;
 /* Both failure-isolation modes call the other bank successfully. */
 if(mode=='z'&&!invoke_line(inst,0,5))return 30;
 if(mode=='x'||mode=='z'){
    memset(io,0xa5,sizeof(io));if(GetBitmapBits(witness,8,io)!=0||io[0]!=0xa5||io[7]!=0xa5)return 3;
    if(!invoke_line(inst,0,5))return 4;rc=0;goto done;
 }
 if(mode=='y'&&!invoke_line(inst,0,0))return 5;
 if(mode=='n'&&!invoke_line(inst,1,5))return 6;
 memset(io,0,sizeof(io));if(GetBitmapBits(witness,8,io)!=8L||memcmp(io,raw,8))return 7;
 if(mode=='y'){rc=0;goto done;}
 memset(io,0,sizeof(io));if(SetBitmapBits(witness,8,raw)!=8L||GetBitmapBits(witness,8,io)!=8L||memcmp(io,raw,8))return 8;
 memset(&bm,0,sizeof(bm));if(GetObject(witness,sizeof(bm),&bm)!=14||bm.bmWidth!=8||bm.bmHeight!=4||bm.bmWidthBytes!=2||bm.bmPlanes!=1||bm.bmBitsPixel!=1)return 9;
 bm.bmBits=raw;indirect=CreateBitmapIndirect(&bm);if(!indirect||GetBitmapBits(indirect,8,io)!=8L||memcmp(io,raw,8))return 10;
 if(SetBitmapDimension(witness,23,45)!=0||GetBitmapDimension(witness)!=MAKELONG(23,45))return 11;
 mono=CreateBitmap(8,4,1,1,0);dest=CreateCompatibleBitmap(scr,12,8);if(!mono||!dest)return 12;
 oldm=SelectObject(m,mono);oldd=SelectObject(d,dest);if(!oldm||!oldd)return 13;
 header();if(SetDIBits(scr,mono,0,4,bits,(LPBITMAPINFO)&info,DIB_RGB_COLORS)!=4||!check_image(m,0,0))return 14;
 memset(io,0xa5,sizeof(io));if(GetDIBits(scr,mono,0,4,io,(LPBITMAPINFO)&info,DIB_RGB_COLORS)!=4||memcmp(io,bits,16))return 15;
 info.h.biBitCount=0;if(GetDIBits(scr,mono,0,4,0,(LPBITMAPINFO)&info,DIB_RGB_COLORS)!=4||info.h.biWidth!=8||info.h.biHeight!=4||info.h.biBitCount!=1)return 16;
 header();color=CreateDIBitmap(scr,&info.h,CBM_INIT,bits,(LPBITMAPINFO)&info,DIB_RGB_COLORS);if(!color)return 17;
 if(!SelectObject(m,color)||!check_image(m,0,0))return 18;
 if(!PatBlt(d,0,0,12,8,BLACKNESS)||SetDIBitsToDevice(d,2,1,8,4,0,0,0,4,bits,(LPBITMAPINFO)&info,DIB_RGB_COLORS)!=4||!check_image(d,2,1))return 19;
 if(!PatBlt(d,0,0,12,8,BLACKNESS))return 20;
 red=CreateSolidBrush(RED);oldbrush=SelectObject(d,red);if(!red||!oldbrush||!ExtFloodFill(d,3,2,BLACK,FLOODFILLSURFACE))return 21;
 for(y=0;y<8;y++)for(x=0;x<12;x++)if(GetPixel(d,x,y)!=RED)return 22;
 SelectObject(d,oldbrush);oldbrush=0;
 for(x=0;x<8;x++)if(SetPixel(d,x,0,stripe(x))!=stripe(x))return 23;
 if(!SetStretchBltMode(d,COLORONCOLOR)||!StretchBlt(d,2,0,6,1,d,0,0,6,1,SRCCOPY))return 24;
 for(x=0;x<8;x++)if(GetPixel(d,x,0)!=(x<2?stripe(x):stripe(x-2)))return 25;
 /* The hot BitBlt path remains resident; compare overlapping owned DDBs. */
 if(!BitBlt(d,0,1,8,1,d,0,0,SRCCOPY))return 26;
 for(x=0;x<8;x++)if(GetPixel(d,x,1)!=(x<2?stripe(x):stripe(x-2)))return 27;
 icon=LoadIcon(inst,MAKEINTRESOURCE(15));copy=CopyIcon(inst,icon);
 if(!icon||!copy||!DrawIcon(scr,10,10,copy)||GetPixel(scr,20,25)!=RED)return 28;
 if(!DestroyIcon(copy))return 29;
 if(mode=='p'&&WinExec("ASSETQA.EXE n",SW_SHOW)<32)return 31;
 rc=0;
done:
 if(oldm)SelectObject(m,oldm);if(oldd)SelectObject(d,oldd);
 if(red)DeleteObject(red);if(mono)DeleteObject(mono);if(color)DeleteObject(color);if(dest)DeleteObject(dest);if(indirect)DeleteObject(indirect);DeleteObject(witness);
 DeleteDC(m);DeleteDC(d);ReleaseDC(0,scr);return rc;
}
