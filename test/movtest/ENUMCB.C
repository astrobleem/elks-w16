#include <windows.h>
extern volatile WORD count,seen[4];
extern volatile int bad;
extern HTASK task;
BOOL FAR PASCAL __loadds enum_proc(HWND hwnd,LPARAM arg)
{
    if(GetCurrentTask()!=task)bad=1;
    if(count<4)seen[count++]=(WORD)hwnd;else bad=1;
    if(arg==0x12345678L)return 7;
    if(arg!=0x87654321UL)bad=1;
    return FALSE;
}

LRESULT CALLBACK __export wnd_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    return DefWindowProc(hwnd,msg,w,l);
}
