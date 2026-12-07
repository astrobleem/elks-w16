/* Win16 integration test: exercise real USER imports, not the host mocks.
 * A zero WinMain exit code means success; 1..23 name the failed check. */
#include <windows.h>

static char classname[] = "W16StateTest";
static int check_click, click_step;
static const UINT click_messages[]={WM_LBUTTONDOWN,WM_LBUTTONUP,WM_LBUTTONDBLCLK,WM_LBUTTONUP};

LRESULT CALLBACK __export state_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (check_click && m==WM_PAINT) {
        PAINTSTRUCT ps;
        BeginPaint(h,&ps);
        EndPaint(h,&ps);
        return 0;
    }
    if (check_click && m==WM_TIMER) { PostQuitMessage(22); return 0; }
    if (check_click && (m==WM_LBUTTONDOWN || m==WM_LBUTTONUP || m==WM_LBUTTONDBLCLK)) {
        BYTE keys[256];
        int down=m!=WM_LBUTTONUP;
        GetKeyboardState(keys);
        if (!!(keys[VK_LBUTTON]&0x80)!=down ||
            !!(GetKeyState(VK_LBUTTON)&0x8000)!=down) { PostQuitMessage(24); return 0; }
        if (click_step>=4 || m!=click_messages[click_step]) PostQuitMessage(23);
        else if (++click_step==4) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

static int window_state(HWND parent, HWND child)
{
    if (!IsChild(parent, child) || IsChild(child, parent) ||
        IsChild(parent, parent)) return 3;
    if (!IsWindowEnabled(child) || IsWindowEnabled(NULL)) return 4;
    EnableWindow(child, FALSE);
    if (IsWindowEnabled(child) || !IsWindowEnabled(parent)) return 5;
    EnableWindow(child, TRUE);
    if (!IsWindowEnabled(child)) return 6;
    SetFocus(child);
    if (GetFocus() != child) return 7;
    SetFocus(parent);
    if (GetFocus() != parent) return 8;
    SetCapture(child);
    if (GetCapture() != child) { ReleaseCapture(); return 9; }
    ReleaseCapture();
    if (GetCapture()) return 10;
    return 0;
}

static int clipboard_state(HWND parent)
{
    int result=11;
    HGLOBAL text=NULL, other=NULL;
    if (!OpenClipboard(parent)) return result;
    if (!EmptyClipboard() || CountClipboardFormats() ||
        EnumClipboardFormats(0) || IsClipboardFormatAvailable(CF_TEXT)) goto close;
    result=12;
    text=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, 8);
    other=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, 8);
    if (!text || !other) goto close;
    result=13;
    if (SetClipboardData(CF_OEMTEXT, text)!=text) goto close;
    text=NULL;  /* the clipboard owns the block */
    if (SetClipboardData(CF_TEXT, other)!=other) goto close;
    other=NULL;
    result=14;
    if (CountClipboardFormats()!=2 || EnumClipboardFormats(0)!=CF_OEMTEXT ||
        EnumClipboardFormats(CF_OEMTEXT)!=CF_TEXT || EnumClipboardFormats(CF_TEXT) ||
        EnumClipboardFormats(CF_BITMAP) || IsClipboardFormatAvailable(CF_BITMAP)) goto close;
    result=15;
    if (!CloseClipboard()) goto close;
    if (CountClipboardFormats()!=2 || !IsClipboardFormatAvailable(CF_TEXT) ||
        !IsClipboardFormatAvailable(CF_OEMTEXT) || EnumClipboardFormats(0)) return 16;
    if (!OpenClipboard(parent)) return 17;
    result=18;
    if (!EmptyClipboard() || CountClipboardFormats() ||
        IsClipboardFormatAvailable(CF_OEMTEXT)) goto close;
    result=0;
close:
    if (text) GlobalFree(text);
    if (other) GlobalFree(other);
    CloseClipboard();
    return result;
}

static int cursor_state(HINSTANCE instance)
{
    BYTE and_bits[128], xor_bits[128];
    HCURSOR cur, previous;
    int i;
    for(i=0;i<128;i++){and_bits[i]=0xff;xor_bits[i]=0;}
    if(CreateCursor(instance,32,0,32,32,and_bits,xor_bits))return 26;
    cur=CreateCursor(instance,0,0,32,32,and_bits,xor_bits);
    if(!cur)return 27;
    previous=SetCursor(cur);
    if(DestroyCursor(cur))return 28;
    if(SetCursor(previous)!=cur || !DestroyCursor(cur) || DestroyCursor(cur))return 29;
    return 0;
}

static int system_menu_state(HWND owner,HINSTANCE inst)
{
    HMENU m=GetSystemMenu(owner,FALSE),fresh;
    HWND other=CreateWindow(classname,"Second menu",WS_OVERLAPPEDWINDOW,
                            4,4,80,55,NULL,NULL,inst,NULL);
    HMENU next;
    int rc=0;
    if(!m||!other)return 32;
    next=GetSystemMenu(other,FALSE);
    if(!next||m==next||GetSystemMenu(owner,FALSE)!=m)rc=33;
    else{
        EnableMenuItem(m,SC_CLOSE,MF_BYCOMMAND|MF_GRAYED);
        if(!(GetMenuState(m,SC_CLOSE,MF_BYCOMMAND)&MF_GRAYED)||
            GetMenuState(next,SC_CLOSE,MF_BYCOMMAND)!=0)rc=34;
        else if(!AppendMenu(m,MF_STRING,0x220,"Custom menu")||
                GetMenuState(m,0x220,MF_BYCOMMAND)==(UINT)-1)rc=35;
        else if(GetSystemMenu(owner,TRUE)||GetMenuState(m,SC_CLOSE,MF_BYCOMMAND)!=(UINT)-1)rc=36;
        else{
            fresh=GetSystemMenu(owner,FALSE);
            if(!fresh||GetMenuState(fresh,SC_CLOSE,MF_BYCOMMAND)||
                GetMenuState(fresh,0x220,MF_BYCOMMAND)!=(UINT)-1)rc=37;
        }
    }
    DestroyWindow(other);
    if(!rc&&GetMenuState(next,SC_CLOSE,MF_BYCOMMAND)!=(UINT)-1)rc=38;
    return rc;
}

static int tab_state(HWND owner)
{
    HDC dc=GetDC(owner);
    DWORD ch,line,drawn;
    int stop=48;
    int result=0;
    if(!dc)return 30;
    ch=GetTextExtent(dc,"B",1);
    line=GetTabbedTextExtent(dc,"A\tB",3,1,&stop);
    drawn=TabbedTextOut(dc,4,3,"A\tB",3,1,&stop,4);
    if(!ch||LOWORD(line)!=48+LOWORD(ch)||HIWORD(line)!=HIWORD(ch)||drawn!=line)
        result=31;
    ReleaseDC(owner,dc);
    return result;
}

int PASCAL WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR line, int show)
{
    WNDCLASS wc;
    HWND parent,child;
    int result;
    MSG msg;
    BYTE keys[256];
    (void)previous; (void)show;
    keys['A']=0xff;
    GetKeyboardState(keys);
    if (keys['A'] || GetKeyState('A')) return 25;
    check_click=*line!=0;  /* optional mouse injection/interactive integration path */
    wc.style=check_click?CS_DBLCLKS:0; wc.lpfnWndProc=state_proc; wc.cbClsExtra=0; wc.cbWndExtra=0;
    wc.hInstance=instance; wc.hIcon=NULL; wc.hCursor=NULL;
    wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1); wc.lpszMenuName=NULL;
    wc.lpszClassName=classname;
    if (!GetDoubleClickTime()) return 19;
    SetDoubleClickTime(230);
    if (GetDoubleClickTime()!=230) return 20;
    SetDoubleClickTime(0);
    if (GetDoubleClickTime()!=500) return 21;
    if (!RegisterClass(&wc)) return 1;
    parent=CreateWindow(classname, "W16 USER state test", WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                        8, 8, 200, 120, NULL, NULL, instance, NULL);
    if (!parent) return 2;
    child=CreateWindow(classname, "", WS_CHILD|WS_VISIBLE,
                       8, 8, 100, 60, parent, (HMENU)100, instance, NULL);
    result=child?window_state(parent,child):2;
    if (!result) result=clipboard_state(parent);
    if (!result) result=cursor_state(instance);
    if (!result) result=tab_state(parent);
    if (!result) result=system_menu_state(parent,instance);
    if (!result && check_click) {
        UINT timer=SetTimer(parent,1,6000,NULL);
        if (!timer) result=22;
        else {
            while (GetMessage(&msg,NULL,0,0)) DispatchMessage(&msg);
            result=msg.wParam;
            KillTimer(parent,timer);
        }
    }
    DestroyWindow(parent);
    return result;
}
