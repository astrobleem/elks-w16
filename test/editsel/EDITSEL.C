/* Original ordinary single-line EDIT selection query witness. */
#include <windows.h>
#include <string.h>
#define EDIT_ID 100
static unsigned changes;
LRESULT CALLBACK __export SelParent(HWND h,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_COMMAND&&wp==EDIT_ID&&HIWORD(lp)==EN_CHANGE)++changes;
    if(msg==WM_CLOSE){PostQuitMessage(0);return 0;}
    if(msg==WM_TIMER){PostQuitMessage(91);return 0;}
    return DefWindowProc(h,msg,wp,lp);
}
static DWORD selected(HWND e){return (DWORD)SendMessage(e,EM_GETSEL,0,0L);}
static int text_is(HWND e,const char *expected)
{
    char text[100];return GetWindowText(e,text,sizeof(text))==strlen(expected)&&!strcmp(text,expected);
}
static void select_range(HWND e,WORD a,WORD b){SendMessage(e,EM_SETSEL,0,MAKELONG(a,b));}
/* Model a real application consuming the query: a descending range is invalid,
 * while an ordered range can safely index the text and display its selection. */
static int report(HWND parent,HWND e,WORD a,WORD b)
{
    char text[100],caption[40];DWORD v=selected(e);WORD lo=LOWORD(v),hi=HIWORD(v),n;
    n=GetWindowText(e,text,sizeof(text));
    if(lo>hi||hi>n||hi-lo>24){SetWindowText(parent,"Selection range invalid");return 0;}
    strcpy(caption,"Selected: ");memcpy(caption+10,text+lo,hi-lo);caption[10+hi-lo]=0;
    SetWindowText(parent,caption);return lo==a&&hi==b;
}
static int scripted(HWND parent,HWND e)
{
    unsigned n;int reversed;
    select_range(e,1,4);if(selected(e)!=MAKELONG(1,4))return 60;
    select_range(e,2,2);if(selected(e)!=MAKELONG(2,2))return 61;
    select_range(e,0,0xffff);if(selected(e)!=MAKELONG(0,5))return 62;
    n=changes;select_range(e,4,1);reversed=report(parent,e,1,4);
    if(changes!=n||!text_is(e,"ABCDE"))return 63;
    SendMessage(e,WM_CHAR,'z',1L);
    if(!text_is(e,"AzE")||selected(e)!=MAKELONG(2,2)||changes!=n+1)return 64;
    /* A clipped high endpoint must still return a valid range. */
    SetWindowText(e,"ABCDE");select_range(e,0xfffe,1);
    if(selected(e)!=MAKELONG(1,5))reversed=0;
    return reversed?0:51;
}
int PASCAL WinMain(HINSTANCE i,HINSTANCE prev,LPSTR line,int show)
{
    WNDCLASS wc;HWND parent,e;MSG m;int rc,bad=0,keys=0,typed=0,mode=*line;unsigned n;
    (void)prev;(void)show;memset(&wc,0,sizeof(wc));wc.lpfnWndProc=SelParent;wc.hInstance=i;
    wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);wc.lpszClassName="EditSelectionParent";
    if(!RegisterClass(&wc))return 40;
    parent=CreateWindow(wc.lpszClassName,"Edit selection query",WS_OVERLAPPEDWINDOW|WS_VISIBLE,8,8,260,110,NULL,NULL,i,NULL);
    if(!parent)return 41;
    e=CreateWindow("EDIT","ABCDE",WS_CHILD|ES_AUTOHSCROLL,6,6,220,18,parent,(HMENU)EDIT_ID,i,NULL);
    if(!e){DestroyWindow(parent);return 42;}
    ShowWindow(e,SW_SHOW);SetFocus(e);if(GetFocus()!=e||!IsWindowVisible(e)){DestroyWindow(parent);return 43;}
    if(mode=='Q')rc=scripted(parent,e);
    else {
        if(!SetTimer(parent,1,16000L,NULL)){DestroyWindow(parent);return 44;}
        n=changes;
        if(mode=='P'){select_range(e,5,3);if(!report(parent,e,3,5))bad=1;}
        else select_range(e,5,5);
        while(GetMessage(&m,NULL,0,0)){
            if(m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE){PostQuitMessage(0);continue;}
            TranslateMessage(&m);DispatchMessage(&m);
            if(mode!='P'&&m.hwnd==e&&m.message==WM_KEYDOWN&&m.wParam==VK_LEFT){
                ++keys;if(keys>2||!report(parent,e,5-keys,5))bad=1;
            }
            if(m.hwnd==e&&m.message==WM_CHAR&&m.wParam=='z')++typed;
        }
        rc=m.wParam;KillTimer(parent,1);
        if(!rc){
            if(typed!=1||(mode!='P'&&keys!=2)||!text_is(e,"ABCz")||selected(e)!=MAKELONG(4,4)||changes!=n+1)rc=65;
            else if(bad)rc=52;
        }
    }
    DestroyWindow(parent);return rc;
}
