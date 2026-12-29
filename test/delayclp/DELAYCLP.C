/* First-party Win16 delayed clipboard rendering and owner-life witness. */
#include <windows.h>
static HFILE f;
static HWND first,second,reader;
static UINT retry_fmt,all_fmt;
static int draws,renders,all_renders,destroys,retry_refuse,render_all_enabled;
static char visible[40];
static const char text1[]="Delayed render text",text2[]="OEM delayed text",text3[]="Retry render data";
static void str(const char*s){_lwrite(f,s,lstrlen(s));}
static void val(DWORD v){char b[10];int i;b[0]=' ';b[9]=0;for(i=8;i>0;i--){b[i]="0123456789ABCDEF"[(unsigned)v&15];v>>=4;}str(b);}
static void row(const char*s,DWORD a,DWORD b,DWORD c){str(s);val(a);val(b);val(c);str("\r\n");}
static UINT format_code(UINT f){return retry_fmt&&f==retry_fmt?0xff01u:f;}
static int identity(HWND w){return w==first?1:w==second?2:w==reader?3:0;}
static int provide(UINT fmt)
{
 const char*s=fmt==CF_TEXT?text1:fmt==CF_OEMTEXT?text2:text3;
 HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,lstrlen(s)+1);LPSTR p;HANDLE result;
 if(!h)return 0;p=GlobalLock(h);if(!p){GlobalFree(h);return 0;}
 lstrcpy(p,s);GlobalUnlock(h);result=SetClipboardData(fmt,h);
 if(result!=h){GlobalFree(h);return 0;}return 1;
}
static int read_text(UINT fmt,const char *want)
{
 HGLOBAL h=(HGLOBAL)GetClipboardData(fmt);LPSTR p;int ok;
 if(!h||(p=GlobalLock(h))==NULL)return 0;
 ok=!lstrcmp(p,want);GlobalUnlock(h);return ok;
}
LONG FAR PASCAL __export Proc(HWND w,UINT m,WPARAM wp,LPARAM lp)
{
 int ret,provided;PAINTSTRUCT ps;HDC dc;
 switch(m){
 case WM_RENDERFORMAT:
  renders++;row("RENDER",identity(w),format_code(wp),lp);row("RENDER_OWNER",GetClipboardOwner()==w,renders,draws);
  if(wp==retry_fmt&&retry_refuse){retry_refuse=0;row("DECLINE",format_code(wp),0,0);return 0;}
  ret=provide(wp);row("RENDER_SET",format_code(wp),ret,GetClipboardOwner()==w);return 0;
 case WM_RENDERALLFORMATS:
  all_renders++;row("RENDER_ALL",identity(w),wp,lp);
  row("ALL_OWNER",GetClipboardOwner()==w,all_renders,draws);
  if(render_all_enabled){ret=OpenClipboard(w);provided=0;
   if(ret){if(GetClipboardOwner()==w)provided=provide(all_fmt);row("ALL_CLOSE",CloseClipboard(),provided,GetClipboardOwner()==w);}
   row("ALL_OPEN",ret,provided,GetClipboardOwner()==w);
  }
  return 0;
 case WM_DESTROYCLIPBOARD:
  destroys++;row("DESTROY_CLIP",identity(w),GetClipboardOwner()==w,destroys);return 0;
 case WM_DRAWCLIPBOARD:
  draws++;row("DRAW",wp==GetClipboardOwner(),lp==0,draws);return 0;
 case WM_DESTROY:
  if(w!=reader)row("WINDOW_DESTROY",identity(w),GetClipboardOwner()==w,draws);
  return DefWindowProc(w,m,wp,lp);
 case WM_NCDESTROY:
  if(w!=reader)row("WINDOW_NCDESTROY",identity(w),GetClipboardOwner()==w,draws);
  return DefWindowProc(w,m,wp,lp);
 case WM_PAINT:
  dc=BeginPaint(w,&ps);if(dc&&visible[0])TextOut(dc,5,5,visible,lstrlen(visible));EndPaint(w,&ps);return 0;
 }
 return DefWindowProc(w,m,wp,lp);
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE old,LPSTR cmd,int show)
{
 WNDCLASS wc;UINT x,y,z,priority[2];int ret,base,error=0;MSG msg;DWORD tick;
 (void)old;(void)cmd;(void)show;
 f=_lcreat("DELAYCLP.LOG",0);if(f==HFILE_ERROR)return 9;
 wc.style=0;wc.lpfnWndProc=Proc;wc.cbClsExtra=wc.cbWndExtra=0;wc.hInstance=h;wc.hIcon=0;
 wc.hCursor=LoadCursor(0,IDC_ARROW);wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);wc.lpszMenuName=0;wc.lpszClassName="DelayedClip";
 if(!RegisterClass(&wc))return 10;
 first=CreateWindow("DelayedClip","Delayed owner A",WS_OVERLAPPEDWINDOW,10,10,190,100,0,0,h,0);
 second=CreateWindow("DelayedClip","Delayed owner B",WS_OVERLAPPEDWINDOW,40,40,190,100,0,0,h,0);
 reader=CreateWindow("DelayedClip","Delayed clipboard text",WS_OVERLAPPEDWINDOW,20,20,240,100,0,0,h,0);
 if(!first||!second||!reader)return 11;
 if(SetClipboardViewer(reader))error++;
 if(!OpenClipboard(first)||!EmptyClipboard())return 12;
 ret=SetClipboardData(CF_TEXT,0)==0;row("REG_TEXT",ret,IsClipboardFormatAvailable(CF_TEXT),CountClipboardFormats());
 if(!ret||!IsClipboardFormatAvailable(CF_TEXT)||CountClipboardFormats()!=1)error++;
 ret=SetClipboardData(CF_OEMTEXT,0)==0;row("REG_OEM",ret,IsClipboardFormatAvailable(CF_OEMTEXT),CountClipboardFormats());
 if(!ret||!IsClipboardFormatAvailable(CF_OEMTEXT)||CountClipboardFormats()!=2)error++;
 priority[0]=CF_OEMTEXT;priority[1]=CF_TEXT;
 x=EnumClipboardFormats(0);y=EnumClipboardFormats(x);z=EnumClipboardFormats(y);
 row("ENUM_PENDING",x,y,z);row("PRIORITY",GetPriorityClipboardFormat(priority,2),GetClipboardOwner()==first,draws);
 if(x!=CF_TEXT||y!=CF_OEMTEXT||z||GetPriorityClipboardFormat(priority,2)!=CF_OEMTEXT||GetClipboardOwner()!=first||draws!=1)error++;
 ret=CloseClipboard();row("INIT_CLOSE",ret,draws,renders);if(!ret||draws!=2||renders)error++;
 if(!OpenClipboard(reader))return 13;
 base=draws;ret=read_text(CF_TEXT,text1);row("READ_TEXT",ret,renders,draws-base);if(!ret||renders!=1||draws!=base)error++;
 ret=read_text(CF_TEXT,text1);row("READ_AGAIN",ret,renders,draws-base);if(!ret||renders!=1||draws!=base)error++;
 CloseClipboard();row("READER_CLOSE",draws-base,GetClipboardOwner()==first,all_renders);
 all_fmt=CF_OEMTEXT;render_all_enabled=1;
 DestroyWindow(first);first=0;row("OWNER_DIED",!GetClipboardOwner(),all_renders,draws);if(GetClipboardOwner()||all_renders!=1||draws!=3)error++;
 if(!OpenClipboard(reader))return 14;
 x=read_text(CF_TEXT,text1);y=read_text(CF_OEMTEXT,text2);row("AFTER_OWNER",x,y,CountClipboardFormats());
 if(!x||!y)error++;CloseClipboard();
 if(x&&y)lstrcpy(visible,text1);
 retry_fmt=RegisterClipboardFormat("DelayedRetry");row("REGISTER_RETRY",retry_fmt!=0,!GetClipboardOwner(),0);
 if(!retry_fmt||!OpenClipboard(second)||!EmptyClipboard())return 15;
 SetClipboardData(retry_fmt,0);CloseClipboard();retry_refuse=1;
 if(!OpenClipboard(reader))return 16;
 base=renders;ret=GetClipboardData(retry_fmt)==0;
 row("RETRY_FIRST",ret,IsClipboardFormatAvailable(retry_fmt),renders-base);if(!ret||!IsClipboardFormatAvailable(retry_fmt)||renders!=base+1)error++;
 ret=read_text(retry_fmt,text3);row("RETRY_SECOND",ret,IsClipboardFormatAvailable(retry_fmt),renders-base);if(!ret||!IsClipboardFormatAvailable(retry_fmt)||renders!=base+2)error++;
 CloseClipboard();
 if(!OpenClipboard(reader)||!EmptyClipboard())return 17;
 row("OWNER_REPLACED",GetClipboardOwner()==reader,CountClipboardFormats(),destroys);if(GetClipboardOwner()!=reader||CountClipboardFormats()||destroys!=1)error++;CloseClipboard();
 render_all_enabled=0;all_fmt=CF_TEXT;
 if(!OpenClipboard(second)||!EmptyClipboard())return 18;
 SetClipboardData(CF_TEXT,0);CloseClipboard();base=all_renders;
 DestroyWindow(second);second=0;row("UNRENDERED_GONE",!GetClipboardOwner(),IsClipboardFormatAvailable(CF_TEXT),all_renders-base);if(GetClipboardOwner()||IsClipboardFormatAvailable(CF_TEXT)||all_renders!=base+1)error++;
 if(!OpenClipboard(reader))return 19;
 row("GONE_FORMATS",CountClipboardFormats(),GetClipboardData(CF_TEXT)==0,IsClipboardFormatAvailable(CF_TEXT));CloseClipboard();
 ChangeClipboardChain(reader,0);row("FINAL_CHAIN",!GetClipboardViewer(),draws,error);if(GetClipboardViewer()||draws!=7||destroys!=2)error++;
 ShowWindow(reader,SW_SHOW);UpdateWindow(reader);
 tick=GetTickCount();while(GetTickCount()-tick<4500UL)while(PeekMessage(&msg,0,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
 DestroyWindow(reader);row("COMPLETE",error,renders,all_renders);_lclose(f);return error?20:0;
}
