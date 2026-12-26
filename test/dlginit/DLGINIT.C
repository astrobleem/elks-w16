/* Original resource-dialog initial keyboard focus witness. */
#include <windows.h>
#include <string.h>
#define ID_DISABLED 100
#define ID_HIDDEN 101
#define ID_READY 102
static HWND initial;
static int modal,invalid;
static int check(HWND d,int typed)
{
    char text[12];HWND ready=GetDlgItem(d,ID_READY);
    if(invalid||!ready)return 60;
    if(initial!=ready)return 51;
    if(GetFocus()!=ready)return 52;
    if(typed && (GetDlgItemText(d,ID_READY,text,sizeof(text))!=1 || strcmp(text,"z")))return 53;
    return 0;
}
BOOL CALLBACK __export InitProc(HWND d,UINT msg,WPARAM wp,LPARAM lp)
{
    (void)lp;
    if(msg==WM_INITDIALOG){
        HWND a=GetDlgItem(d,ID_DISABLED), b=GetDlgItem(d,ID_HIDDEN), c=GetDlgItem(d,ID_READY);
        DWORD sa=GetWindowLong(a,GWL_STYLE),sb=GetWindowLong(b,GWL_STYLE),sc=GetWindowLong(c,GWL_STYLE);
        initial=(HWND)wp;
        invalid=!a||!b||!c||
            (sa&(WS_VISIBLE|WS_TABSTOP|WS_DISABLED))!=(WS_VISIBLE|WS_TABSTOP|WS_DISABLED)||
            (sb&(WS_VISIBLE|WS_TABSTOP|WS_DISABLED))!=WS_TABSTOP||
            (sc&(WS_VISIBLE|WS_TABSTOP|WS_DISABLED))!=(WS_VISIBLE|WS_TABSTOP);
        if(modal && !SetTimer(d,1,12000L,NULL))invalid=1;
        return TRUE;
    }
    if(modal&&(msg==WM_TIMER || (msg==WM_COMMAND&&wp==IDOK))){
        int rc=check(d,1);
        if(!rc&&msg==WM_TIMER)rc=91;
        KillTimer(d,1);EndDialog(d,rc);return TRUE;
    }
    return FALSE;
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR line,int show)
{
    DLGPROC proc;HWND d;int rc;
    (void)prev;(void)show;
    proc=(DLGPROC)MakeProcInstance((FARPROC)InitProc,inst);
    if(!proc)return 40;
    if(*line=='M'){modal=1;rc=DialogBox(inst,MAKEINTRESOURCE(101),NULL,proc);}
    else {
        d=CreateDialog(inst,*line=='H'?"HiddenDlg":"DisabledDlg",NULL,proc);
        rc=d?check(d,0):61;
        if(d)DestroyWindow(d);
    }
    FreeProcInstance((FARPROC)proc);return rc;
}
