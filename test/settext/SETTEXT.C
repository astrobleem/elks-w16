/* Real custom USER window receives SetWindowText synchronously, including
 * nested WM_CREATE. The callback owns accept/reject and opaque window data. */
#include <windows.h>
static char cname[]="SetTextWitness", first[]="First", second[]="Second", bad[]="Reject";
static int calls,created,wrong;
LRESULT CALLBACK __export text_proc(HWND h,UINT m,WPARAM w,LPARAM l)
{
 if(m==WM_CREATE){
  int prior=calls;
  SetWindowText(h,first);
  if(calls==prior+1&&GetWindowWord(h,0)=='F')created++;else wrong++;
  return 0;
 }
 if(m==WM_SETTEXT){
  LPCSTR p=(LPCSTR)l;calls++;
  if(p==first||p==second){
   SetWindowWord(h,0,p[0]);return DefWindowProc(h,m,w,l);
  }
  if(p==bad)return 0; /* rejection must not overwrite the title */
  if(!p){SetWindowWord(h,0,0);return DefWindowProc(h,m,w,l);}
  wrong++;return 0;
 }
 return DefWindowProc(h,m,w,l);
}
static int text_is(HWND h,LPCSTR want){char got[32];GetWindowText(h,got,sizeof(got));return lstrcmp(got,want)==0;}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
 WNDCLASS wc;HWND one,two;int before;
 (void)b;(void)l;(void)n;
 wc.style=0;wc.lpfnWndProc=text_proc;wc.cbClsExtra=0;wc.cbWndExtra=2;wc.hInstance=a;
 wc.hIcon=0;wc.hCursor=0;wc.hbrBackground=0;wc.lpszMenuName=0;wc.lpszClassName=cname;
 if(!RegisterClass(&wc))return 1;
 one=CreateWindow(cname,"one",WS_OVERLAPPED,2,2,80,80,0,0,a,0);
 two=CreateWindow(cname,"two",WS_OVERLAPPED,2,2,80,80,0,0,a,0);
 if(!one||!two||wrong||created!=2||!text_is(one,first)||!text_is(two,first))return 2;
 before=calls;SetWindowText(one,second);
 if(calls!=before+1||wrong||GetWindowWord(one,0)!='S'||GetWindowWord(two,0)!='F'||!text_is(one,second)||!text_is(two,first))return 3;
 before=calls;SetWindowText(one,bad);
 if(calls!=before+1||wrong||GetWindowWord(one,0)!='S'||!text_is(one,second))return 4;
 before=calls;SetWindowText(one,0);
 if(calls!=before+1||wrong||GetWindowWord(one,0)||GetWindowTextLength(one)!=0||!text_is(two,first))return 5;
 DestroyWindow(one);DestroyWindow(two);return 0;
}
