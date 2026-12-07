#include <windows.h>
LRESULT CALLBACK __export proc(HWND h,UINT m,WPARAM w,LPARAM l)
{ return DefWindowProc(h,m,w,l); }
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int s)
{
 HWND host,e;HDC dc;WNDCLASS wc={0};TEXTMETRIC tm;DWORD width;char b[40];const char *text;int n;
 (void)p;(void)l;(void)s;
 wc.lpfnWndProc=proc;wc.hInstance=h;wc.lpszClassName="WrapTest";
 if(!RegisterClass(&wc))return 1;
 host=CreateWindow("WrapTest","Text Wrap",WS_OVERLAPPEDWINDOW|WS_VISIBLE,1,1,240,100,0,0,h,0);
 if(!host)return 2;
 dc=GetDC(host);
 if(!GetTextMetrics(dc,&tm))return 3;
 width=GetTextExtent(dc,"MMMMMM",6);
 ReleaseDC(host,dc);
 if(!LOWORD(width)||!tm.tmHeight)return 4;
 e=CreateWindow("EDIT","",WS_CHILD|WS_VISIBLE|ES_MULTILINE,17,10,LOWORD(width)+6,tm.tmHeight*2+2,host,(HMENU)3,h,0);
 if(!e)return 5;
 SetWindowText(e,"MMMM MMMM MMMM");
 if((int)SendMessage(e,EM_GETLINECOUNT,0,0)!=3)return 7;
 if((int)SendMessage(e,EM_LINEINDEX,1,0)!=5)return 8;
 if(GetWindowText(e,b,sizeof b)!=14||lstrcmp(b,"MMMM MMMM MMMM"))return 9;
 b[0]=10;b[1]=0;
 if((int)SendMessage(e,EM_GETLINE,1,(LPARAM)(LPSTR)b)!=5||b[4]!=' ')return 10;
 SetWindowText(e,"");
 for(text="MMMM MMMM MMMMMMMM";*text;text++)SendMessage(e,WM_CHAR,*text,1);
 n=GetWindowText(e,b,sizeof b);if(n<10||n>=18||b[4]!=' '||b[9]!=' '||
    (int)SendMessage(e,EM_GETLINECOUNT,0,0)!=2)return 11;
 if(!SendMessage(e,EM_UNDO,0,0)||GetWindowTextLength(e))return 12;
 DestroyWindow(host);return 0;
}
