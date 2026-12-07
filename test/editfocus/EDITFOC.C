#include <windows.h>
static HWND edit;
static UINT notices, first, second, wrong;
LRESULT CALLBACK __export wndproc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
 if(msg==WM_COMMAND && wp==21){
    if(LOWORD(lp)!=edit)wrong=1;
    if(!notices)first=HIWORD(lp);
    else if(notices==1)second=HIWORD(lp);
    ++notices;
 }
 return DefWindowProc(w,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int show)
{
 WNDCLASS wc={0};HWND win;
 (void)p;(void)l;(void)show;
 wc.lpfnWndProc=wndproc;wc.hInstance=h;wc.lpszClassName="FocusChk";
 if(!RegisterClass(&wc))return 1;
 win=CreateWindow("FocusChk","Focus",WS_OVERLAPPEDWINDOW|WS_VISIBLE,1,1,200,100,0,0,h,0);
 if(!win)return 2;
 edit=CreateWindow("EDIT","",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,10,10,100,15,win,(HMENU)21,h,0);
 if(!edit)return 3;
 SetFocus(win);
 notices=first=second=wrong=0;
 SetFocus(edit);SetFocus(edit);SetFocus(win);
 if(wrong||notices!=2||first!=EN_SETFOCUS||second!=EN_KILLFOCUS)return 4;
 DestroyWindow(win);
 return 0;
}
