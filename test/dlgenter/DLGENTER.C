/* Original standard dialog keyboard command witness. */
#include <windows.h>
#include <string.h>
#define ID_EDIT 100
#define ID_CHECK 101
#define ID_DISABLED 102
static int modal,commands,last,bad;
BOOL CALLBACK __export EnterProc(HWND d,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_INITDIALOG)return TRUE;
    if(msg==WM_COMMAND&&(wp==IDOK||wp==IDCANCEL||wp==ID_CHECK||wp==ID_DISABLED)){
        ++commands;last=wp;
        if(LOWORD(lp)!=GetDlgItem(d,wp)||HIWORD(lp)!=BN_CLICKED)bad=1;
        if(modal){
            int rc=bad?53:GetFocus()!=GetDlgItem(d,IDCANCEL)?52:wp!=IDCANCEL?51:0;
            EndDialog(d,rc);
        }
        return TRUE;
    }
    return FALSE;
}
static int key(HWND d,HWND target,UINT vk)
{
    MSG m;memset(&m,0,sizeof(m));m.hwnd=target;m.message=WM_KEYDOWN;m.wParam=vk;
    return IsDialogMessage(d,&m);
}
static int expect(HWND d,HWND f,int id)
{
    commands=last=bad=0;
    return key(d,f,VK_RETURN)&&commands==1&&last==id&&!bad;
}
static int modeless(HINSTANCE i,DLGPROC p)
{
    HWND d,e,ok,c,check,disabled;
    int rc=60;
    d=CreateDialog(i,"ModelDlg",NULL,p);
    if(!d)return rc;
    e=GetDlgItem(d,ID_EDIT);ok=GetDlgItem(d,IDOK);c=GetDlgItem(d,IDCANCEL);
    check=GetDlgItem(d,ID_CHECK);disabled=GetDlgItem(d,ID_DISABLED);
    if(!e||!ok||!c||!check||!disabled){rc=67;goto done;}
    if(GetFocus()!=e){rc=68;goto done;}
    rc=62;if(!key(d,e,VK_TAB)||GetFocus()!=ok)goto done;
    rc=63;if(!key(d,ok,VK_TAB)||GetFocus()!=c)goto done;
    rc=61;if(!expect(d,c,IDCANCEL))goto done;
    rc=64;
    if(!key(d,c,VK_TAB)||GetFocus()!=check)goto done;
    if(!expect(d,check,IDOK))goto done;
    rc=65;
    if(!key(d,check,VK_TAB)||GetFocus()!=e)goto done;
    if(!expect(d,e,IDOK))goto done;
    rc=66;
    SetFocus(ok);if(GetFocus()!=ok||!expect(d,ok,IDOK))goto done;
    rc=0;
done:
    DestroyWindow(d);return rc;
}
int PASCAL WinMain(HINSTANCE i,HINSTANCE p,LPSTR line,int s)
{
    DLGPROC proc;int rc;
    (void)p;(void)s;
    if(*line=='B')return MessageBox(NULL,"Tab to Cancel, then Enter","MessageBox control",MB_OKCANCEL)==IDCANCEL?0:71;
    proc=(DLGPROC)MakeProcInstance((FARPROC)EnterProc,i);
    if(!proc)return 40;
    if(*line=='M'){modal=1;rc=DialogBox(i,MAKEINTRESOURCE(101),NULL,proc);}
    else rc=modeless(i,proc);
    FreeProcInstance((FARPROC)proc);return rc;
}
