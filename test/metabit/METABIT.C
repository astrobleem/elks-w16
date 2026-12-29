/* Independent Win16 memory metafile ownership and fixed display palette test. */
#include <windows.h>
static HFILE f;
static void text(const char*s){_lwrite(f,s,lstrlen(s));}
static void val(DWORD v){char b[10];int i;b[0]=' ';b[9]=0;
 for(i=8;i>0;i--){b[i]="0123456789ABCDEF"[(unsigned)v&15];v>>=4;}text(b);}
static void row(const char*s,DWORD a,DWORD b){text(s);val(a);val(b);text("\r\n");}
static HMETAFILE made;
LONG FAR PASCAL __export MainProc(HWND w,UINT m,WPARAM a,LPARAM b)
{
 PAINTSTRUCT p;HDC d;
 if(m==WM_PAINT){d=BeginPaint(w,&p);if(d&&made){PlayMetaFile(d,made);}EndPaint(w,&p);return 0;}
 return DefWindowProc(w,m,a,b);
}
static DWORD le32(const unsigned char FAR*p)
{return (DWORD)p[0]|((DWORD)p[1]<<8)|((DWORD)p[2]<<16)|((DWORD)p[3]<<24);}
static unsigned le16(const unsigned char FAR*p)
{return (unsigned)p[0]|((unsigned)p[1]<<8);}
int PASCAL WinMain(HINSTANCE h,HINSTANCE old,LPSTR cmd,int show)
{
 WNDCLASS wc;HWND hwnd;HDC mf,screen,d;HMETAFILE h1,h2,hcopy;
 HGLOBAL bits,copy;unsigned char FAR*p;unsigned char FAR*q;
 HBITMAP bm,before;DWORD size,used,hold;int bad=0,errors=0,i,x,y,screen_update,memory_update;
 MSG msg;BOOL a,b,r;
 (void)old;(void)cmd;(void)show;
 f=_lcreat("METABIT.LOG",0);if(f==HFILE_ERROR)return 10;
 mf=CreateMetaFile(NULL);if(!mf)return 11;
 MoveTo(mf,3,5);if(!LineTo(mf,17,5))return 12;
 MoveTo(mf,5,10);if(!LineTo(mf,5,17))return 13;
 h1=CloseMetaFile(mf);if(!h1)return 14;
 bits=GetMetaFileBits(h1);if(!bits)return 15;
 row("GET_BITS",bits!=0,bits==(HGLOBAL)h1);if(bits!=(HGLOBAL)h1)errors++;
 size=GlobalSize(bits);p=(unsigned char FAR*)GlobalLock(bits);
 if(!p||size<24||size>4096)return 16;
 used=le32(p+6)*2UL;
 if(used>size||used<24)return 17;
 text("HEADER");val(le16(p));val(le16(p+2));val(le16(p+4));val(used);
 val(le16(p+10));val(le32(p+12));val(le16(p+16));text("\r\n");
 row("RAW_SIZE",size,used);
 copy=GlobalAlloc(GMEM_MOVEABLE,used);if(!copy)return 18;
 q=(unsigned char FAR*)GlobalLock(copy);if(!q)return 19;
 for(i=0;i<(int)used;i++)q[i]=p[i];
 GlobalUnlock(copy);GlobalUnlock(bits);
 h2=SetMetaFileBits(bits);if(!h2)return 20;
 hcopy=SetMetaFileBits(copy);if(!hcopy)return 21;
 row("SET_BITS",h2==(HMETAFILE)bits,hcopy==(HMETAFILE)copy);if(h2!=(HMETAFILE)bits||hcopy!=(HMETAFILE)copy)errors++;
 screen=GetDC(0);d=CreateCompatibleDC(screen);
 bm=CreateCompatibleBitmap(screen,24,24);if(!screen||!d||!bm)return 22;
 before=SelectObject(d,bm);if(!before)return 23;
 PatBlt(d,0,0,24,24,WHITENESS);
 a=PlayMetaFile(d,h2);
 for(y=0;y<24;y++)for(x=0;x<24;x++){
  COLORREF want=((y==5&&x>=3&&x<17)||(x==5&&y>=10&&y<17))?RGB(0,0,0):RGB(255,255,255);
  if(GetPixel(d,x,y)!=want)bad++;
 }
 row("ORIGINAL_PLAY",a,bad);if(!a||bad)errors++;
 PatBlt(d,0,0,24,24,WHITENESS);bad=0;
 b=PlayMetaFile(d,hcopy);
 for(y=0;y<24;y++)for(x=0;x<24;x++){
  COLORREF want=((y==5&&x>=3&&x<17)||(x==5&&y>=10&&y<17))?RGB(0,0,0):RGB(255,255,255);
  if(GetPixel(d,x,y)!=want)bad++;
 }
 row("COPY_PLAY",b,bad);if(!b||bad)errors++;
 text("DEVICE_PALETTE");val(GetDeviceCaps(screen,RASTERCAPS));val(GetDeviceCaps(screen,SIZEPALETTE));
 screen_update=UpdateColors(screen);memory_update=UpdateColors(d);
 val((DWORD)(long)screen_update);val((DWORD)(long)memory_update);text("\r\n");
 if(screen_update||memory_update)errors++;
 bad=0;for(y=0;y<24;y++)for(x=0;x<24;x++){
  COLORREF want=((y==5&&x>=3&&x<17)||(x==5&&y>=10&&y<17))?RGB(0,0,0):RGB(255,255,255);
  if(GetPixel(d,x,y)!=want)bad++;
 }
 row("UPDATE_PIXELS",1,bad);if(bad)errors++;
 SelectObject(d,before);DeleteObject(bm);DeleteDC(d);ReleaseDC(0,screen);
 r=DeleteMetaFile(h2);row("DELETE_ORIGINAL",r,GlobalSize(bits));if(!r||GlobalSize(bits))errors++;
 made=hcopy;
 wc.style=CS_OWNDC;wc.lpfnWndProc=MainProc;wc.cbClsExtra=0;wc.cbWndExtra=0;
 wc.hInstance=h;wc.hIcon=0;wc.hCursor=LoadCursor(0,IDC_ARROW);
 wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
 wc.lpszMenuName=0;wc.lpszClassName="MetaBits";
 if(!RegisterClass(&wc))return 24;
 hwnd=CreateWindow("MetaBits","Ordinary memory metafile bits",WS_OVERLAPPEDWINDOW,20,20,220,140,0,0,h,0);
 if(!hwnd)return 25;ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);
 hold=GetTickCount();while(GetTickCount()-hold<7000UL)
  while(PeekMessage(&msg,0,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
 DestroyWindow(hwnd);
 r=DeleteMetaFile(hcopy);row("DELETE_COPY",r,GlobalSize(copy));if(!r||GlobalSize(copy))errors++;
 text("COMPLETE\r\n");_lclose(f);
 return errors?26:0;
}
