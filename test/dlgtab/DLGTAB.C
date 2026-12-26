/* Original modeless and modal keyboard traversal witness. */
#include <windows.h>
#include <string.h>
#define ID_FIRST 100
#define ID_REMOVED 101
#define ID_NEXT 102
#define ID_DISABLED 103
#define ID_HIDDEN 104
#define ID_NEW 105
static HINSTANCE inst;
static HWND first,next,replacement;
static int modal,mode,invalid,bad,tabs;
static int setup(HWND d,HWND proposed)
{
    HWND removed=GetDlgItem(d,ID_REMOVED), disabled=GetDlgItem(d,ID_DISABLED),hidden=GetDlgItem(d,ID_HIDDEN);
    DWORD sd=GetWindowLong(disabled,GWL_STYLE),sh=GetWindowLong(hidden,GWL_STYLE);
    first=GetDlgItem(d,ID_FIRST);next=GetDlgItem(d,ID_NEXT);
    if(!first||!next||!removed||!disabled||!hidden||proposed!=first)return 60;
    if((sd&(WS_DISABLED|WS_VISIBLE|WS_TABSTOP))!=(WS_DISABLED|WS_VISIBLE|WS_TABSTOP)||
       (sh&(WS_DISABLED|WS_VISIBLE|WS_TABSTOP))!=WS_TABSTOP)return 61;
    if(!DestroyWindow(removed))return 62;
    replacement=CreateWindow("BUTTON","Replacement",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
                              10,104,150,28,d,(HMENU)ID_NEW,inst,NULL);
    /* This allocator reuses the deleted slot; the dialog sequence does not. */
    if(!replacement||replacement!=removed)return 63;
    if(GetNextDlgTabItem(d,first,FALSE)!=next||GetNextDlgTabItem(d,next,FALSE)!=replacement||
       GetNextDlgTabItem(d,replacement,FALSE)!=first||GetNextDlgTabItem(d,first,TRUE)!=replacement||
       GetNextDlgTabItem(d,replacement,TRUE)!=next||GetNextDlgTabItem(d,next,TRUE)!=first)return 64;
    return 0;
}
static int finish(HWND d,UINT msg,WPARAM wp,LPARAM lp)
{
    char text[8];int rc=invalid;
    if(rc)return rc;
    if(msg==WM_TIMER)return 90;
    if(mode=='R'){
        if(bad||tabs!=1||GetFocus()!=replacement)return 52;
        if(wp!=ID_NEW||LOWORD(lp)!=replacement||HIWORD(lp)!=BN_CLICKED)return 54;
        return 0;
    }
    /* The tty-only server has no Shift modifier; T exercises its forward wrap. */
    if(bad||(!modal&&tabs!=(mode=='T'?4:5))||GetFocus()!=next)return 51;
    if(wp!=IDCANCEL||GetDlgItemText(d,ID_NEXT,text,sizeof(text))!=1||strcmp(text,"z"))return 53;
    if(GetDlgItemText(d,ID_FIRST,text,sizeof(text))!=0)return 55;
    return 0;
}
BOOL CALLBACK __export TabProc(HWND d,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_INITDIALOG){invalid=setup(d,(HWND)wp);if(!SetTimer(d,1,16000L,NULL))invalid=65;return TRUE;}
    if(msg==WM_TIMER||(msg==WM_COMMAND&&(wp==ID_NEW||wp==IDOK||wp==IDCANCEL))){
        int rc=finish(d,msg,wp,lp);KillTimer(d,1);
        if(modal)EndDialog(d,rc);else PostQuitMessage(rc);
        return TRUE;
    }
    return FALSE;
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR line,int show)
{
    DLGPROC proc;HWND d,expected[5];MSG m;int rc=0;
    (void)prev;(void)show;inst=h;mode=*line;
    proc=(DLGPROC)MakeProcInstance((FARPROC)TabProc,inst);if(!proc)return 40;
    if(mode=='M'){modal=1;rc=DialogBox(inst,MAKEINTRESOURCE(101),NULL,proc);}
    else {
        d=CreateDialog(inst,"TabDlg",NULL,proc);
        if(!d)rc=66;
        else if(invalid||GetFocus()!=first){rc=invalid?invalid:67;DestroyWindow(d);}
        else {
            expected[0]=next;expected[1]=replacement;expected[2]=first;expected[3]=mode=='T'?next:replacement;expected[4]=next;
            while(GetMessage(&m,NULL,0,0)){
                if(m.message==WM_KEYDOWN&&m.wParam==VK_TAB){
                    BOOL used=IsDialogMessage(d,&m);
                    if(!used||tabs>=5||GetFocus()!=(mode=='R'?replacement:expected[tabs]))bad=1;
                    ++tabs;
                    if(used)continue;
                }else if(IsDialogMessage(d,&m))continue;
                TranslateMessage(&m);DispatchMessage(&m);
            }
            rc=m.wParam;DestroyWindow(d);
        }
    }
    FreeProcInstance(proc);return rc;
}
