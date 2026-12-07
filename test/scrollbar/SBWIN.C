/* Native 8086 Win16 standalone scrollbar regression.
 * No argument: keyboard messages. M: serial mouse line click.
 * D: serial mouse thumb drag. The test exits with status zero on success. */
#include <windows.h>
static HWND bar;
static int status,seen,mouse,drag,track;
LRESULT CALLBACK __export rootproc(HWND w,UINT m,WPARAM p,LPARAM l)
{
 if(m==WM_VSCROLL||m==WM_HSCROLL){
  int wanted=mouse?(seen==0?SB_LINEUP:SB_ENDSCROLL):
      (seen==0?SB_LINEDOWN:seen==1?SB_ENDSCROLL:seen==2?SB_PAGEUP:SB_ENDSCROLL);
  if(m!=WM_VSCROLL||HIWORD(l)!=bar)status=9;
  if(drag){
   if(p==SB_THUMBTRACK){if(seen||(int)LOWORD(l)<=0)status=11;track++;return 0;}
   if(p!=(seen==0?SB_THUMBPOSITION:SB_ENDSCROLL)||
      (seen==0&&(!track||(int)LOWORD(l)<=0)))status=12;
  }else if(p!=wanted||LOWORD(l))status=9;
  if(++seen==(mouse?2:4))PostQuitMessage(status);
  return 0;
 }
 if(m==WM_TIMER){PostQuitMessage(10);return 0;}
 return DefWindowProc(w,m,p,l);
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int s)
{
 WNDCLASS wc={0}; HWND w; MSG m; RECT r; int lo=-99,hi=-99; char name[18];
 (void)p;(void)s;drag=*l=='D';mouse=*l=='M'||drag;
 wc.lpfnWndProc=rootproc;wc.hInstance=h;wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);wc.lpszClassName="Rail";
 if(!RegisterClass(&wc))return 1;
 w=CreateWindow("Rail","Win16 Scrollbar",WS_OVERLAPPEDWINDOW|WS_VISIBLE,10,10,240,140,0,0,h,0);
 if(!w)return 2;
 bar=CreateWindow("SCROLLBAR","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|SBS_VERT,30,4,18,100,w,(HMENU)2,h,0);
 if(!bar)return 3;
 GetScrollRange(bar,SB_CTL,&lo,&hi);
 if(lo||hi||GetScrollPos(bar,SB_CTL))return 4;
 SetScrollRange(bar,SB_CTL,-6,19,0);
 if(SetScrollPos(bar,SB_CTL,25,1)!=0||GetScrollPos(bar,SB_CTL)!=19)return 5;
 if(!GetClassName(bar,name,sizeof name)||lstrcmpi(name,"ScrollBar"))return 6;
 ShowScrollBar(bar,SB_CTL,FALSE);
 if(IsWindowVisible(bar))return 7;
 ShowScrollBar(bar,SB_CTL,TRUE);
 if(!IsWindowVisible(bar))return 8;
  SetFocus(bar);
 SetTimer(w,1,mouse?10000:2000,0);
 if(mouse){
  if(drag){SetScrollRange(bar,SB_CTL,-50,50,0);SetScrollPos(bar,SB_CTL,0,1);}
  GetWindowRect(bar,&r);SetCursorPos(r.left+8,r.top+(drag?50:4));
 }else{
  PostMessage(bar,WM_KEYDOWN,VK_DOWN,1);PostMessage(bar,WM_KEYUP,VK_DOWN,0xc0000001L);
  PostMessage(bar,WM_KEYDOWN,VK_PRIOR,1);PostMessage(bar,WM_KEYUP,VK_PRIOR,0xc0000001L);
 }
 while(GetMessage(&m,NULL,0,0)){TranslateMessage(&m);DispatchMessage(&m);}
 DestroyWindow(w);return m.wParam;
}
