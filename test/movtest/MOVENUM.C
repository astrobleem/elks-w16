#include <windows.h>
volatile WORD count,seen[4];
volatile int bad;
HTASK task;

BOOL FAR PASCAL __loadds enum_proc(HWND,LPARAM);
LRESULT CALLBACK __export wnd_proc(HWND,UINT,WPARAM,LPARAM);
int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR line,int show)
{
    WNDCLASS wc;
    FARPROC proc=0;
    HWND x=0,y=0,z=0;
    int result=1;
    (void)previous;(void)line;(void)show;
    task=GetCurrentTask();
    if(!task||task!=GetCurrentTask())return result;
    wc.style=0;wc.lpfnWndProc=wnd_proc;wc.cbClsExtra=wc.cbWndExtra=0;
    wc.hInstance=instance;wc.hIcon=0;wc.hCursor=0;wc.hbrBackground=0;
    wc.lpszMenuName=0;wc.lpszClassName="W16TaskEnum";
    result=2;
    if(!RegisterClass(&wc))return result;
    proc=MakeProcInstance((FARPROC)enum_proc,instance);
    if(!proc)return result;
    result=3;
    if(!EnumTaskWindows(task,(WNDENUMPROC)proc,0x12345678L)||count||bad)goto done;
    x=CreateWindow("W16TaskEnum","Visible",WS_OVERLAPPED,4,4,100,70,0,0,instance,0);
    if(!x)goto done;
    ShowWindow(x,SW_SHOW);
    y=CreateWindow("W16TaskEnum","Hidden",WS_OVERLAPPED,8,8,100,70,0,0,instance,0);
    z=CreateWindow("W16TaskEnum","Child",WS_CHILD,2,2,20,20,x,0,instance,0);
    result=4;
    if(!y||!z||!IsWindowVisible(x)||IsWindowVisible(y))goto done;
    result=5;
    count=0;
    if(!EnumTaskWindows(task,(WNDENUMPROC)proc,0x12345678L)||bad||
        count!=2||seen[0]!=(WORD)y||seen[1]!=(WORD)x)goto done;
    result=6;
    count=0;
    if(EnumTaskWindows(task,(WNDENUMPROC)proc,0x87654321UL)||bad||
        count!=1||seen[0]!=(WORD)y)goto done;
    result=7;
    count=0;
    if(!EnumTaskWindows((HTASK)0,(WNDENUMPROC)proc,0x12345678L)||count||
        EnumTaskWindows((HTASK)0xffff,(WNDENUMPROC)proc,0x12345678L)||count||
        EnumTaskWindows(task,(WNDENUMPROC)0,0x12345678L)||count||bad)goto done;
    result=8;
    DestroyWindow(y); y=0;
    DestroyWindow(x); x=z=0;
    count=0;
    if(!EnumTaskWindows(task,(WNDENUMPROC)proc,0x12345678L)||count||bad)goto done;
    result=0;
done:
    if(z)DestroyWindow(z);
    if(y)DestroyWindow(y);
    if(x)DestroyWindow(x);
    FreeProcInstance(proc);
    return result;
}
