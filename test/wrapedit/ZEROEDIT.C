#include <windows.h>
LRESULT CALLBACK __export proc(HWND h,UINT m,WPARAM w,LPARAM l)
{ return DefWindowProc(h,m,w,l); }
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int s)
{
 HWND host,e;RECT r;WNDCLASS wc={0};char b[24];
 (void)p;(void)l;(void)s;
 wc.lpfnWndProc=proc;wc.hInstance=h;wc.lpszClassName="ZEdit";
 if(!RegisterClass(&wc))return 1;
 host=CreateWindow("ZEdit","Zero Edit",WS_OVERLAPPEDWINDOW|WS_VISIBLE,1,1,240,100,0,0,h,0);
 if(!host)return 2;
 e=CreateWindow("EDIT","",WS_CHILD|ES_AUTOHSCROLL,0,0,0,0,host,(HMENU)3,h,0);
 if(!e)return 3;
 GetClientRect(e,&r);if(r.left||r.top||r.right||r.bottom||IsWindowVisible(e))return 4;
 MoveWindow(e,17,10,91,14,0);ShowWindow(e,SW_SHOWNA);GetClientRect(e,&r);
 if(r.right!=91||r.bottom!=14||!IsWindowVisible(e))return 5;
 SetWindowText(e,"alpha");SendMessage(e,WM_CHAR,'X',1);
 if(GetWindowText(e,b,sizeof b)!=6||lstrcmp(b,"Xalpha"))return 6;
 DestroyWindow(host);return 0;
}
