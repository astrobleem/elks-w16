/* Original Win16 key-message and state witness. Press F11, then F12. */
#include <windows.h>

static char name[]="F12Witness";
static int result=90;

LRESULT CALLBACK __export KeyProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC dc;
    switch(msg){
    case WM_PAINT:
        dc=BeginPaint(hwnd,&ps);
        TextOut(dc,8,12,"Press F11, then F12",19);
        EndPaint(hwnd,&ps);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(result);
        return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}

int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    WNDCLASS wc;
    HWND hwnd;
    MSG m;
    BYTE state[256];
    int n=0,down,vk;
    (void)prev;(void)cmd;(void)show;
    wc.style=CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc=KeyProc;
    wc.cbClsExtra=wc.cbWndExtra=0;
    wc.hInstance=inst;wc.hIcon=NULL;wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    wc.hbrBackground=GetStockObject(WHITE_BRUSH);
    wc.lpszMenuName=NULL;wc.lpszClassName=name;
    if(!RegisterClass(&wc))return 91;
    hwnd=CreateWindow(name,"F12 key test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                      12,10,260,110,NULL,NULL,inst,NULL);
    if(!hwnd)return 92;
    ShowWindow(hwnd,SW_SHOW);SetFocus(hwnd);UpdateWindow(hwnd);
    while(GetMessage(&m,NULL,0,0)){
        if(m.message==WM_KEYDOWN||m.message==WM_KEYUP){
            vk=m.wParam;down=m.message==WM_KEYDOWN;
            if(vk==0x7c){result=23;DestroyWindow(hwnd);continue;}
            if(vk==VK_F11||vk==VK_F12){
                if(n>=4 || vk!=(n<2?VK_F11:VK_F12) || down!=(n%2==0)){
                    result=24;DestroyWindow(hwnd);continue;
                }
                GetKeyboardState(state);
                if(((GetKeyState(vk)&0x8000)!=0)!=down ||
                    ((state[vk]&0x80)!=0)!=down ||
                    GetKeyState(0x7c)||state[0x7c]||GetAsyncKeyState(0x7c)){
                    result=25;DestroyWindow(hwnd);continue;
                }
                ++n;
                if(n==4){result=0;DestroyWindow(hwnd);continue;}
            }
        }else if(m.message==WM_CHAR){
            result=26;DestroyWindow(hwnd);continue;
        }
        TranslateMessage(&m);DispatchMessage(&m);
    }
    return m.wParam;
}
