/*
 * DLGTEST - Win16 dialog-box test program for the ELKS Win16 layer.
 *
 * Exercises the same paths as Windows 3.0's WINVER.EXE with source that can be shared:
 * GetVersion, GetWinFlags, GetSystemMetrics, LockSegment/UnlockSegment, MakeProcInstance,
 * DialogBox from a named resource, a named icon, SetDlgItemText, EndDialog, FreeProcInstance.
 * The exit code is the dialog result: 1 for OK (Enter or click), 2 for Cancel (Esc or click).
 */
#include <windows.h>
#include "dlgtest.h"

static char szInfo[80];
static BOOL auto_modal;

BOOL CALLBACK __export TestDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    switch (msg) {
    case WM_INITDIALOG:
        SetDlgItemText(hDlg, ID_INFO, szInfo);
        if (auto_modal) PostMessage(hDlg, WM_COMMAND, IDOK, 0);
        return TRUE;
    case WM_COMMAND:
        if (wParam == IDOK || wParam == IDCANCEL) {
            EndDialog(hDlg, wParam);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static UINT commands, result, initializations, destroys, bad;
static BOOL destroy_in_init, parent_system_key;
static HWND initial_edit;

BOOL CALLBACK __export ModelDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SYSKEYDOWN:
        if(wp==VK_F4 && (lp&0x20000000UL))parent_system_key=TRUE;
        return TRUE;
    case WM_INITDIALOG:
        ++initializations;
        initial_edit = (HWND)wp;
        if (destroy_in_init) {
            DestroyWindow(dlg);
            return FALSE;
        }
        SetDlgItemText(dlg, ID_EDIT, "init");
        return TRUE;
    case WM_COMMAND:
        if (wp != IDOK && wp != IDCANCEL) return FALSE;
        ++commands;
        if (LOWORD(lp) != GetDlgItem(dlg, wp) || HIWORD(lp) != BN_CLICKED) bad = 2;
        result = wp;
        if (wp == IDOK) DestroyWindow(dlg);
        return TRUE;
    case WM_DESTROY:
        ++destroys;
        return TRUE;
    }
    return FALSE;
}

static BOOL test_msg(HWND dlg, HWND target, UINT msg, WPARAM wp, LPARAM lp)
{
    MSG m;
    m.hwnd = target; m.message = msg; m.wParam = wp; m.lParam = lp;
    m.time = 0; m.pt.x = m.pt.y = 0;
    return IsDialogMessage(dlg, &m);
}

static int test_modeless(HINSTANCE inst, DLGPROC proc)
{
    HWND dlg, hidden, edit, ok, cancel;
    MSG msg;
    char buf[12];
    if (CreateDialog(inst, "NotAResource", NULL, proc)) return 10;
    dlg = CreateDialog(inst, "ModelDlg", NULL, proc);
    if (!dlg || initializations != 1 || !IsWindowVisible(dlg)) return 11;
    edit = GetDlgItem(dlg, ID_EDIT);
    ok = GetDlgItem(dlg, IDOK);
    cancel = GetDlgItem(dlg, IDCANCEL);
    if (!edit || !ok || !cancel || edit != initial_edit || GetFocus() != edit) return 12;
    hidden = CreateDialog(inst, "HiddenDlg", dlg, proc);
    if (!hidden || !IsWindow(dlg) || !IsWindowEnabled(dlg) || IsWindowVisible(hidden)) return 13;
    if (test_msg(hidden, GetDlgItem(hidden, ID_EDIT), WM_KEYDOWN, VK_TAB, 0)) return 14;
    if (test_msg(dlg, hidden, WM_KEYDOWN, VK_TAB, 0) ||
        test_msg(dlg, dlg, WM_QUIT, 0, 0) || IsDialogMessage(dlg, 0)) return 15;
    EndDialog(dlg, IDCANCEL);
    if (!IsWindow(dlg)) return 16;
    if (!test_msg(dlg, edit, WM_CHAR, 'Z', 1) ||
        GetDlgItemText(dlg, ID_EDIT, buf, sizeof(buf)) != 5 || buf[4] != 'Z') return 17;
    if (!test_msg(dlg, edit, WM_KEYDOWN, VK_TAB, 0) || GetFocus() != ok) return 18;
    if (!test_msg(dlg, dlg, WM_COMMAND, IDCANCEL, MAKELONG(cancel, BN_CLICKED)) ||
        commands != 1 || result != IDCANCEL || bad) return 19;
    if (!test_msg(dlg, ok, WM_KEYDOWN, VK_RETURN, 0) ||
        commands != 2 || result != IDOK || bad) return 20;
    if (IsWindow(dlg) || IsWindow(edit) || IsWindow(hidden) || destroys != 2) return 21;
    destroy_in_init = TRUE;
    if (CreateDialog(inst, "ModelDlg", NULL, proc) || initializations != 3 || destroys != 3) return 22;

    destroy_in_init = FALSE;
    dlg = CreateDialog(inst, "ModelDlg", NULL, proc);
    if (!dlg || !PostMessage(dlg, WM_KEYDOWN, VK_ESCAPE, 1) ||
        !PostMessage(dlg, WM_KEYDOWN, VK_RETURN, 1)) return 24;
    while (IsWindow(dlg) && GetMessage(&msg, NULL, 0, 0)) {
        if (!IsDialogMessage(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    if (IsWindow(dlg) || commands != 4 || result != IDOK || destroys != 4 || bad) return 25;
    return 0;
}

static int test_dialog_map(HINSTANCE inst, DLGPROC proc)
{
    HWND first, fit;
    RECT r, r2, client, small;
    char name[10];
    DWORD units;
    int rc=0;
    units=GetDialogBaseUnits();
    if(!LOWORD(units)||!HIWORD(units))return 30;
    first=CreateDialog(inst,"ModelDlg",NULL,proc);
    if(!first)return 31;
    if(GetClassName(first,name,sizeof(name))!=6 || lstrcmp(name,"#32770") ||
       GetClassName(GetDesktopWindow(),name,sizeof(name))!=6 || lstrcmp(name,"#32769") ||
       GetClassName(GetDlgItem(first,ID_EDIT),name,sizeof(name))!=4 || lstrcmp(name,"Edit")){
        rc=37;goto done;
    }
    name[4]='X';
    if(GetClassName(GetDlgItem(first,IDOK),name,4)!=3 || lstrcmp(name,"But") ||
       name[4]!='X' || GetClassName(GetDlgItem(first,IDOK),name,1) || name[0]){
        rc=38;goto done;
    }
    SetRect(&r,0,-8,108,52);
    MapDialogRect(first,&r);
    GetClientRect(first,&client);
    if(r.left!=0 || r.top!=1-(int)HIWORD(units) ||
       r.right<client.right || r.right>client.right+1 ||
       r.bottom<client.bottom || r.bottom>client.bottom+1){rc=32;goto done;}

    fit=CreateDialog(inst,"FitDlg",first,proc);
    if(!fit){rc=33;goto done;}
    SetRect(&small,0,-8,108,52);
    MapDialogRect(fit,&small);
    if(small.right>=r.right || small.bottom>=r.bottom){rc=34;goto done;}

    SetRect(&r2,0,-8,108,52);
    MapDialogRect(first,&r2);
    if(r.left!=r2.left || r.top!=r2.top || r.right!=r2.right || r.bottom!=r2.bottom){rc=35;goto done;}
    SetRect(&r2,-4,-8,4,8);
    MapDialogRect(GetDlgItem(first,ID_EDIT),&r2);
    if(r2.left!=-4 || r2.top!=-8 || r2.right!=4 || r2.bottom!=8)
        rc=36;
done:
    DestroyWindow(first); /* also destroys its fitted, owned dialog */
    return rc;
}

LRESULT CALLBACK __export TestShortFrame(HWND wnd,UINT msg,WPARAM wp,LPARAM lp)
{
    return DefWindowProc(wnd,msg,wp,lp);
}

static int test_child_dialog(HINSTANCE inst, DLGPROC proc)
{
    HWND main,child,edit,with_menu,without_menu;
    WNDCLASS wc;
    RECT a,b;
    if(CreateDialog(inst,"ChildDlg",NULL,proc))return 40;
    main=CreateDialog(inst,"ModelDlg",NULL,proc);
    if(!main)return 41;
    child=CreateDialog(inst,"ChildDlg",main,proc);
    if(!child||GetParent(child)!=main||!IsChild(main,child))return 42;
    edit=GetDlgItem(child,ID_EDIT);
    if(!edit||!IsChild(main,edit)||GetParent(edit)!=child||!IsWindowVisible(child))return 43;
    if(!test_msg(child,edit,WM_SYSKEYDOWN,VK_F4,0x20000000UL)||!parent_system_key)return 49;
    DestroyWindow(main);
    if(IsWindow(child)||IsWindow(edit))return 44;
    wc.style=0;wc.lpfnWndProc=TestShortFrame;wc.cbClsExtra=0;wc.cbWndExtra=0;wc.hInstance=inst;
    wc.hIcon=NULL;wc.hCursor=NULL;wc.hbrBackground=NULL;
    wc.lpszMenuName="DlgMenu";wc.lpszClassName="ShortWithMenu";
    if(!RegisterClass(&wc))return 45;
    wc.lpszMenuName=NULL;wc.lpszClassName="ShortNoMenu";
    if(!RegisterClass(&wc))return 46;
    with_menu=CreateWindow("ShortWithMenu","",WS_OVERLAPPEDWINDOW,0,0,160,20,0,0,inst,0);
    without_menu=CreateWindow("ShortNoMenu","",WS_OVERLAPPEDWINDOW,0,0,160,20,0,0,inst,0);
    if(!with_menu||!without_menu||!GetMenu(with_menu))return 47;
    MoveWindow(with_menu,0,0,160,80,FALSE);
    MoveWindow(without_menu,0,0,160,80,FALSE);
    GetClientRect(with_menu,&a);GetClientRect(without_menu,&b);
    DestroyWindow(with_menu);DestroyWindow(without_menu);
    return b.bottom>a.bottom?0:48;
}

static int test_menu_highlight(HINSTANCE inst)
{
    HWND w;
    HMENU top,popup;
    WNDCLASS wc;
    int rc=51;
    wc.style=0;wc.lpfnWndProc=TestShortFrame;wc.cbClsExtra=0;wc.cbWndExtra=0;wc.hInstance=inst;
    wc.hIcon=NULL;wc.hCursor=NULL;wc.hbrBackground=NULL;
    wc.lpszMenuName="DlgMenu";wc.lpszClassName="HiliteWindow";
    if(!RegisterClass(&wc))return 50;
    w=CreateWindow("HiliteWindow","Menu highlight",WS_VISIBLE|WS_OVERLAPPEDWINDOW,
                   0,0,200,100,0,0,inst,0);
    if(!w)return rc;
    top=GetMenu(w);popup=GetSubMenu(top,0);
    if(!top||!popup||HiliteMenuItem(NULL,top,0,MF_HILITE|MF_BYPOSITION)||
       HiliteMenuItem(w,NULL,0,MF_HILITE|MF_BYPOSITION))goto done;
    rc=52;
    if(!HiliteMenuItem(w,top,30,MF_HILITE)||
       (GetMenuState(top,30,MF_BYCOMMAND)&MF_HILITE))goto done;
    rc=53;
    if(!HiliteMenuItem(w,top,2,MF_HILITE|MF_BYPOSITION)||
       !(GetMenuState(top,30,MF_BYCOMMAND)&MF_HILITE)||
       !HiliteMenuItem(w,top,0,MF_HILITE|MF_BYPOSITION)||
       !(GetMenuState(top,0,MF_BYPOSITION)&MF_HILITE))goto done;
    rc=54;
    if(!HiliteMenuItem(w,top,2,MF_UNHILITE|MF_BYPOSITION)||
       (GetMenuState(top,30,MF_BYCOMMAND)&MF_HILITE)||
       !(GetMenuState(top,0,MF_BYPOSITION)&MF_HILITE))goto done;
    rc=55;
    if(!HiliteMenuItem(w,popup,0,MF_HILITE|MF_BYPOSITION)||
       !(GetMenuState(popup,10,MF_BYCOMMAND)&MF_HILITE)||
       !HiliteMenuItem(w,top,99,MF_HILITE|MF_BYPOSITION))goto done;
    rc=0;
done:
    DestroyWindow(w);
    return rc;
}

int PASCAL WinMain(HANDLE hInstance, HANDLE hPrevInstance, LPSTR lpszCmdLine, int nCmdShow)
{
    FARPROC lpfn;
    DWORD flags;
    WORD ver;
    int r;

    (void)nCmdShow;
    if (hPrevInstance)
        return 0;
    if (lpszCmdLine && (*lpszCmdLine == 'M' || *lpszCmdLine == 'm' || *lpszCmdLine == 'F' || *lpszCmdLine == 'X')) {
        lpfn = MakeProcInstance((FARPROC)ModelDlgProc, hInstance);
        if (*lpszCmdLine == 'X') r=test_child_dialog(hInstance,(DLGPROC)lpfn);
        else r = *lpszCmdLine == 'F' ? test_dialog_map(hInstance, (DLGPROC)lpfn) : test_modeless(hInstance, (DLGPROC)lpfn);
        FreeProcInstance(lpfn);
        return r;
    }
    if (lpszCmdLine && *lpszCmdLine == 'J') return test_menu_highlight(hInstance);
    auto_modal = lpszCmdLine && *lpszCmdLine == 'A';
    LockSegment((UINT)-1);
    ver = LOWORD(GetVersion());
    flags = GetWinFlags();
    wsprintf(szInfo, "Windows %d.%02d %s, screen %dx%d", LOBYTE(ver), HIBYTE(ver),
             (LPSTR)((flags & WF_PMODE) ? "protected mode" : "real mode"),
             GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    UnlockSegment((UINT)-1);

    lpfn = MakeProcInstance((FARPROC)TestDlgProc, hInstance);
    r = DialogBox(hInstance, "TestDlg", NULL, (DLGPROC)lpfn);
    FreeProcInstance(lpfn);
    return auto_modal ? (r == IDOK ? 0 : 23) : r;
}
