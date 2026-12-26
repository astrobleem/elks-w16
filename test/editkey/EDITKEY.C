/* Original Win16 focused standard EDIT and parent menu routing witness. */
#include <windows.h>
#include <string.h>
static unsigned down,up,chars,commands,subcalls;
static int script,delegate,mode;
static FARPROC old_edit;
#define MENU_EXIT 1001
LRESULT CALLBACK __export EditParent(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
 switch(msg){
 case WM_SYSKEYDOWN: ++down;if(script)return 101;break;
 case WM_SYSKEYUP: ++up;if(script)return 102;break;
 case WM_SYSCHAR: ++chars;if(script)return 103;break;
 case WM_COMMAND: if(wp==MENU_EXIT){++commands;PostQuitMessage(0);return 0;}break;
 case WM_CLOSE: if(!script){++commands;PostQuitMessage(0);return 0;}break;
 case WM_TIMER: PostQuitMessage(91);return 0;
 }
 return DefWindowProc(h,msg,wp,lp);
}
LRESULT CALLBACK __export EditSubclass(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
 if(msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP||msg==WM_SYSCHAR){
  ++subcalls;if(!delegate)return 77;
 }
 return CallWindowProc(old_edit,h,msg,wp,lp);
}
static int scripted(HINSTANCE inst,HWND parent,HWND single)
{
 HWND multi;char text[20];MSG m;FARPROC proc=NULL;int rc=49;
 multi=CreateWindow("EDIT","",WS_CHILD|WS_VISIBLE|ES_MULTILINE,
                    5,30,120,38,parent,(HMENU)2,inst,NULL);
 if(!multi)return 48;
 script=1;
 /* Already-supported multiline parent routing is the positive control. */
 if(SendMessage(multi,WM_SYSKEYDOWN,VK_F4,0x20000001UL)!=101||
    SendMessage(multi,WM_SYSKEYUP,VK_F4,0xe0000001UL)!=102||
    SendMessage(multi,WM_SYSCHAR,'f',0x20000001UL)!=103||down!=1||up!=1||chars!=1)goto done;
 down=up=chars=0;rc=51;
 if(SendMessage(single,WM_SYSKEYDOWN,VK_F4,0x20000001UL)!=101||down!=1)goto done;
 rc=52;memset(&m,0,sizeof(m));m.hwnd=single;m.message=WM_SYSKEYUP;m.wParam=VK_F4;m.lParam=0xe0000001UL;
 if(DispatchMessage(&m)!=102||up!=1)goto done;
 rc=53;if(SendMessage(single,WM_SYSCHAR,'f',0x20000001UL)!=103||chars!=1)goto done;
 rc=54;proc=MakeProcInstance((FARPROC)EditSubclass,inst);
 if(!proc)goto done;
 old_edit=(FARPROC)GetWindowLong(single,GWL_WNDPROC);
 if(!old_edit||SetWindowLong(single,GWL_WNDPROC,(LONG)proc)!=(LONG)old_edit)goto done;
 rc=55;if(SendMessage(single,WM_SYSCHAR,'f',0x20000001UL)!=77||subcalls!=1||chars!=1)goto done;
 delegate=1;rc=56;
 if(SendMessage(single,WM_SYSCHAR,'f',0x20000001UL)!=103||subcalls!=2||chars!=2)goto done;
 rc=57;
 if(SetWindowLong(single,GWL_WNDPROC,(LONG)old_edit)!=(LONG)proc)goto done;
 FreeProcInstance(proc);proc=NULL;
 SendMessage(single,WM_CHAR,'z',1);
 if(GetWindowText(single,text,sizeof(text))!=4||lstrcmp(text,"abcz")||down!=1||up!=1||chars!=2)goto done;
 rc=0;
done:
 if(proc&&old_edit){SetWindowLong(single,GWL_WNDPROC,(LONG)old_edit);FreeProcInstance(proc);}
 DestroyWindow(multi);
 return rc;
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR line,int show)
{
 static char klass[]="EditKeyParent";WNDCLASS wc;HWND parent,single;MSG m;
 int rc;char text[20];
 (void)prev;(void)show;mode=*line;
 memset(&wc,0,sizeof(wc));wc.lpfnWndProc=EditParent;wc.hInstance=inst;
 wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);wc.lpszClassName=klass;wc.lpszMenuName=MAKEINTRESOURCE(101);
 if(!RegisterClass(&wc))return 40;
 parent=CreateWindow(klass,"Standard edit key test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                     8,8,200,112,NULL,NULL,inst,NULL);
 if(!parent||!GetMenu(parent))return 41;
 /* This exact standard hidden-create / show route was already supported. */
 single=CreateWindow("EDIT","abc",WS_CHILD|ES_AUTOHSCROLL,
                      5,5,140,18,parent,(HMENU)1,inst,NULL);
 if(!single){DestroyWindow(parent);return 42;}
 ShowWindow(single,SW_SHOW);SetFocus(single);
 if(GetFocus()!=single||!IsWindowVisible(single)){DestroyWindow(parent);return 43;}
 if(mode=='Q')rc=scripted(inst,parent,single);
 else {
   if(!SetTimer(parent,1,15000UL,NULL)){DestroyWindow(parent);return 44;}
   while(GetMessage(&m,NULL,0,0)){TranslateMessage(&m);DispatchMessage(&m);}
   rc=m.wParam;KillTimer(parent,1);
   if(!rc&&(commands!=1||GetWindowText(single,text,sizeof(text))!=4||lstrcmp(text,"abcz")))rc=92;
   if(!rc && (mode=='I'?!chars:!down))rc=93;
 }
 DestroyWindow(parent);return rc;
}
