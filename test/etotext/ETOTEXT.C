/* Independent ordinary Win16 memory-DC ExtTextOut/BitBlt witness. */
#include <windows.h>
#define WW 72
#define HH 44
static char words[]="ROYAL W3";
static void init(HDC dc,COLORREF fg,COLORREF bg,int opaque)
{
 SetTextAlign(dc,TA_LEFT|TA_TOP);
 SetTextColor(dc,fg);SetBkColor(dc,bg);SetBkMode(dc,opaque);
 SelectObject(dc,GetStockObject(SYSTEM_FIXED_FONT));
}
static int same(HDC a,HDC b,int l,int t,int r,int bot,int bx,int by)
{
 int x,y;COLORREF ca,cb;
 for(y=t;y<bot;y++)for(x=l;x<r;x++){
  ca=GetPixel(a,x,y);cb=GetPixel(b,x+bx,y+by);
  if(ca==0xffffffffUL||cb==0xffffffffUL||ca!=cb)return 0;
 }
 return 1;
}
static int uniform(HDC d,DWORD c)
{
 int x,y;for(y=0;y<HH;y++)for(x=0;x<WW;x++)if(GetPixel(d,x,y)!=c)return 0;
 return 1;
}
static int clear(HDC d)
{
 /* Logical white, not all-one DDB index: the old CGA-compatible
    bitmap may have fewer than 16 defined palette colours. */
 HBRUSH old=SelectObject(d,GetStockObject(WHITE_BRUSH));int ok;
 if(!old)return 0;ok=PatBlt(d,0,0,WW,HH,PATCOPY);
 SelectObject(d,old);return ok&&GetPixel(d,0,0)==RGB(255,255,255);
}
int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR cmd,int show)
{
 HDC s=0,a=0,b=0;HBITMAP ba=0,bb=0,oa=0,ob=0;DWORD extent,cp;RECT r;
 int x,y,w,h,id,rc=1,ink=0;int dx[8]={8,8,8,8,8,8,8,8};DWORD expected;
 (void)instance;(void)previous;(void)show;
 s=GetDC(0);if(!s)goto done;
 a=CreateCompatibleDC(s);b=CreateCompatibleDC(s);if(!a||!b)goto done;
 ba=CreateCompatibleBitmap(s,WW,HH);bb=CreateCompatibleBitmap(s,WW,HH);
 if(!ba||!bb)goto done;
 oa=SelectObject(a,ba);ob=SelectObject(b,bb);if(!oa||!ob)goto done;
 init(s,RGB(0,0,0),RGB(255,255,255),TRANSPARENT);
 init(a,RGB(0,0,0),RGB(255,255,255),TRANSPARENT);
 init(b,RGB(0,0,0),RGB(255,255,255),TRANSPARENT);
 extent=GetTextExtent(a,words,8);w=LOWORD(extent);h=HIWORD(extent);
 rc=2;if(!w||w>62||h!=13||GetTextExtent(s,words,8)!=extent)goto done;
 rc=3;if(!clear(a)||!clear(b)||!TextOut(a,3,3,words,8))goto done;
 for(y=3;y<3+h;y++)for(x=3;x<3+w;x++)if(GetPixel(a,x,y)==0)ink++;
 rc=4;if(ink<10)goto done;
 rc=40;if(!PatBlt(s,10,24,WW,HH,WHITENESS)||!TextOut(s,13,27,words,8))goto done;
 rc=41;if(!same(a,s,3,3,3+w,3+h,10,24))goto done;
 rc=5;if(!BitBlt(s,100,24,WW,HH,a,0,0,SRCCOPY)||
       !same(a,s,3,3,3+w,3+h,100,24))goto done;
 /* Baseline must pass the reference path before testing new admission. */
 if(*cmd=='B'){rc=0;goto done;}
 rc=70;if(!ExtTextOut(b,3,3,0,NULL,words,8,NULL))goto done;
 rc=71;if(!same(a,b,0,0,WW,HH,0,0))goto done;
 /* Opaque rect fills untouched margins, even in transparent mode. */
 rc=72;if(!clear(a)||!clear(b))goto done;
 init(a,RGB(255,255,255),RGB(0,0,0),TRANSPARENT);
 init(b,RGB(255,255,255),RGB(0,0,0),TRANSPARENT);
 SetRect(&r,2,5,WW-1,28);
 if(!ExtTextOut(a,0,0,ETO_OPAQUE,&r,NULL,0,NULL)||
    !TextOut(a,7,8,words,8))goto done;
 if(!ExtTextOut(b,7,8,ETO_OPAQUE,&r,words,8,NULL))goto done;
 rc=73;if(!same(a,b,0,0,WW,HH,0,0))goto done;
 rc=74;if(!BitBlt(s,180,24,WW,HH,b,0,0,SRCCOPY)||
    !same(b,s,2,5,WW-1,5+h,180,24))goto done;
 /* Clip text with both origins applied, intersecting the selected DDB.
    The oracle uses ordinary TextOut and pixel selection, not ExtTextOut. */
 for(id=0;id<2;id++){
  rc=75;if(!clear(a)||!clear(b))goto done;
  init(a,RGB(0,0,0),RGB(128,128,128),id?TRANSPARENT:OPAQUE);
  init(b,RGB(0,0,0),RGB(128,128,128),id?TRANSPARENT:OPAQUE);
  SetWindowOrg(a,2,4);SetWindowOrg(b,2,4);
  SetViewportOrg(a,5,7);SetViewportOrg(b,5,7);
  SetRect(&r,4,5,17,15);
  if(id&&!ExtTextOut(a,0,0,ETO_OPAQUE,&r,NULL,0,NULL))goto done;
  if(!TextOut(a,1,1,words,8))goto done;
  rc=76;if(!ExtTextOut(b,1,1,ETO_CLIPPED|(id?ETO_OPAQUE:0),&r,words,8,NULL))goto done;
  SetWindowOrg(a,0,0);SetWindowOrg(b,0,0);
  SetViewportOrg(a,0,0);SetViewportOrg(b,0,0);
  rc=77;
  for(y=0;y<HH;y++)for(x=0;x<WW;x++){
   expected=x>=7&&x<20&&y>=8&&y<18?GetPixel(a,x,y):RGB(255,255,255);
   if(GetPixel(b,x,y)!=expected)goto done;
  }
 }
 /* Refusal never paints an opaque rectangle or consumes current point. */
 rc=78;if(!clear(b))goto done;
 init(b,RGB(0,0,0),RGB(0,0,0),TRANSPARENT);
 SetTextAlign(b,TA_LEFT|TA_TOP|TA_UPDATECP);MoveTo(b,12,9);cp=GetCurrentPosition(b);
 SetRect(&r,0,0,WW,HH);
 if(ExtTextOut(b,0,0,ETO_OPAQUE,&r,words,8,dx)||
    ExtTextOut(b,0,0,ETO_OPAQUE,&r,words,0xffff,NULL)||
    ExtTextOut(b,0,0,ETO_OPAQUE|0x8000,&r,words,8,NULL)||
    GetCurrentPosition(b)!=cp||!uniform(b,RGB(255,255,255)))goto done;
 rc=79;if(!ExtTextOut(b,100,100,0,NULL,words,8,NULL)||GetCurrentPosition(b)!=MAKELONG(12+w,9))goto done;
 rc=0;
done:
 if(a&&oa)SelectObject(a,oa);if(b&&ob)SelectObject(b,ob);
 if(ba)DeleteObject(ba);if(bb)DeleteObject(bb);if(a)DeleteDC(a);if(b)DeleteDC(b);if(s)ReleaseDC(0,s);
 return rc;
}
