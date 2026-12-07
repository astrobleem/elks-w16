/* Win16 integration test: exercise real USER imports, not the host mocks.
 * A zero WinMain exit code means success; 1..18 name the failed check. */
#include <windows.h>

static char classname[] = "W16StateTest";

LRESULT CALLBACK __export state_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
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

int PASCAL WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR line, int show)
{
    WNDCLASS wc;
    HWND parent,child;
    int result;
    (void)previous; (void)line; (void)show;
    wc.style=0; wc.lpfnWndProc=state_proc; wc.cbClsExtra=0; wc.cbWndExtra=0;
    wc.hInstance=instance; wc.hIcon=NULL; wc.hCursor=NULL;
    wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1); wc.lpszMenuName=NULL;
    wc.lpszClassName=classname;
    if (!RegisterClass(&wc)) return 1;
    parent=CreateWindow(classname, "W16 USER state test", WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                        8, 8, 200, 120, NULL, NULL, instance, NULL);
    if (!parent) return 2;
    child=CreateWindow(classname, "", WS_CHILD|WS_VISIBLE,
                       8, 8, 100, 60, parent, (HMENU)100, instance, NULL);
    result=child?window_state(parent,child):2;
    if (!result) result=clipboard_state(parent);
    DestroyWindow(parent);
    return result;
}
