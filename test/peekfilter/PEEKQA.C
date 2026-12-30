/* Win16 native regression: the lettered checks are also valid on Windows 3.1.
 * Exercise a filtered timer drain while other owned window messages wait. */
#include <windows.h>
static char result[160];
static unsigned used, failures;
static void mark(char k, int v) { if(!v)failures++;result[used++]=k;result[used++]=v?'1':'0';result[used++]=' '; }
LRESULT CALLBACK __export testproc(HWND h,UINT m,WPARAM w,LPARAM l) { return DefWindowProc(h,m,w,l); }
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
 WNDCLASS wc; HWND main,child,other; MSG m,n; DWORD start; HFILE f;
 int a,b,c;
 (void)prev;(void)cmd;(void)show;
 wc.style=0;wc.lpfnWndProc=testproc;wc.cbClsExtra=wc.cbWndExtra=0;wc.hInstance=inst;
 wc.hIcon=0;wc.hCursor=0;wc.hbrBackground=0;wc.lpszMenuName=0;wc.lpszClassName="PeekTest";
 if(!RegisterClass(&wc))return 2;
 main=CreateWindow("PeekTest","Main",WS_OVERLAPPED,0,0,60,60,0,0,inst,0);
 child=CreateWindow("PeekTest","Child",WS_CHILD,0,0,30,30,main,0,inst,0);
 other=CreateWindow("PeekTest","Other",WS_OVERLAPPED,0,0,60,60,0,0,inst,0);
 if(!main||!child||!other)return 3;
 PostMessage(child,WM_USER+1,11,0);
 PostMessage(other,WM_TIMER,42,0);
 PostMessage(main,WM_TIMER,43,0);
 PostMessage(main,WM_USER+2,12,0);
 a=PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_NOREMOVE) && m.hwnd==main && m.message==WM_TIMER && m.wParam==43;
 mark('A',a);
 b=PeekMessage(&n,main,WM_TIMER,WM_TIMER,PM_NOREMOVE) && n.hwnd==main && n.message==WM_TIMER && n.wParam==43 && n.time==m.time;
 mark('B',b);
 c=PeekMessage(&n,main,WM_TIMER,WM_TIMER,PM_REMOVE|2) && n.hwnd==main && n.message==WM_TIMER && n.wParam==43 && n.time==m.time;
 mark('C',c);
 mark('D',!PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_REMOVE));
 mark('E',PeekMessage(&m,child,WM_USER+1,WM_USER+1,PM_REMOVE) && m.hwnd==child && m.wParam==11);
 mark('F',PeekMessage(&m,other,WM_TIMER,WM_TIMER,PM_REMOVE) && m.hwnd==other && m.wParam==42);
 mark('G',PeekMessage(&m,main,WM_USER+2,WM_USER+2,PM_REMOVE) && m.hwnd==main && m.wParam==12);
 PostMessage(child,WM_TIMER,44,0);
 mark('H',PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_REMOVE) && m.hwnd==child && m.wParam==44);
 /* A genuine elapsed timer must not consume the unrelated queued command. */
 PostMessage(main,WM_USER+3,15,0);
 if(!SetTimer(main,7,100,0))return 4;
 start=GetTickCount();a=0;
 while((DWORD)(GetTickCount()-start)<1500UL) {
  if(PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_NOREMOVE)){a=(m.hwnd==main && m.message==WM_TIMER && m.wParam==7);break;}
 }
 mark('I',a);
 mark('J',PeekMessage(&n,main,WM_TIMER,WM_TIMER,PM_REMOVE|2) && n.hwnd==main && n.message==WM_TIMER && n.wParam==7 && n.time==m.time);
 KillTimer(main,7);
 mark('K',PeekMessage(&m,main,WM_USER+3,WM_USER+3,PM_REMOVE) && m.hwnd==main && m.wParam==15);
 PostQuitMessage(9);
 mark('L',PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_NOREMOVE) && m.message==WM_QUIT && m.wParam==9);
 mark('M',PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_REMOVE) && m.message==WM_QUIT && m.wParam==9);
 mark('N',!PeekMessage(&m,main,WM_TIMER,WM_TIMER,PM_REMOVE));
 DestroyWindow(child);DestroyWindow(main);DestroyWindow(other);
 result[used++]='\r';result[used++]='\n';
 f=_lcreat("C:\\PEEKQA.LOG",0);if(f<0)return 5;
 _lwrite(f,result,used);_lclose(f);
 return failures ? 1 : 0;
}
