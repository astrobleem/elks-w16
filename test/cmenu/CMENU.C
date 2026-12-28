/* Original Win16 legacy ChangeMenu append/readback witness. */
#include <windows.h>
static char classname[]="MenuWitness";
static int selected;
LRESULT CALLBACK __export MenuProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_COMMAND&&wp==500){selected=1;PostQuitMessage(0);return 0;}
    if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProc(hwnd,msg,wp,lp);
}
static int named(HMENU m,UINT index,UINT flags,const char *expected)
{
    char s[32];
    return GetMenuString(m,index,s,sizeof(s),flags)==lstrlen(expected)&&
           !lstrcmp(s,expected);
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    WNDCLASS wc;
    HWND hwnd=0;
    HMENU menu,file,edit;
    int rc=11;
    HBITMAP bm=NULL;
    char label[8];
    static BYTE bits[40]={
        0,0, 0x7e,0x7e, 0x42,0x42, 0x5a,0x5a, 0x42,0x42,
        0x7e,0x7e, 0,0, 0xff,0xff, 0x81,0x81, 0xbd,0xbd,
        0xa5,0xa5, 0xbd,0xbd, 0x81,0x81, 0xff,0xff, 0,0,
        0x55,0x55, 0xaa,0xaa, 0x55,0x55, 0xaa,0xaa, 0,0};
    (void)prev;
    wc.style=CS_HREDRAW|CS_VREDRAW;wc.lpfnWndProc=MenuProc;
    wc.cbClsExtra=wc.cbWndExtra=0;wc.hInstance=inst;wc.hIcon=NULL;
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=GetStockObject(WHITE_BRUSH);
    wc.lpszMenuName=NULL;wc.lpszClassName=classname;
    if(!RegisterClass(&wc))return rc;
    hwnd=CreateWindow(classname,"Legacy menu test",WS_OVERLAPPEDWINDOW,
                      12,10,260,110,NULL,NULL,inst,NULL);
    rc=12;if(!hwnd)return rc;
    menu=LoadMenu(inst,MAKEINTRESOURCE(101));rc=13;
    if(!menu||!SetMenu(hwnd,menu))goto done;
    file=GetSubMenu(menu,0);edit=GetSubMenu(menu,1);rc=14;
    if(!file||!edit||GetMenuItemCount(file)!=2||GetMenuItemCount(edit)!=1||
       !named(file,0,MF_BYPOSITION,"Open")||!named(file,1,MF_BYPOSITION,"Save"))goto done;
    /* A position selector is immaterial to the append operation. */
    rc=15;
    if(!ChangeMenu(file,31415,"Recent",103,MF_APPEND|MF_BYPOSITION|MF_CHECKED))goto done;
    rc=16;
    if(GetMenuItemCount(file)!=3||GetMenuItemCount(edit)!=1||
       GetSubMenu(menu,0)!=file||GetSubMenu(menu,1)!=edit||
       !named(file,2,MF_BYPOSITION,"Recent")||!named(file,103,MF_BYCOMMAND,"Recent")||
       !(GetMenuState(file,103,MF_BYCOMMAND)&MF_CHECKED)||
       GetMenuState(edit,103,MF_BYCOMMAND)!=0xffff)goto done;
    rc=17;
    if(!ChangeMenu(file,0xffff,NULL,0,MF_APPEND|MF_BYPOSITION|MF_SEPARATOR)||
       GetMenuItemCount(file)!=4||!(GetMenuState(file,3,MF_BYPOSITION)&MF_SEPARATOR))goto done;
    rc=18;
    if(ChangeMenu(file,0,"No popup",106,MF_APPEND|MF_BYPOSITION|MF_POPUP)||
       ChangeMenu(file,0,(LPSTR)MAKELONG(0xffff,0),107,MF_APPEND|MF_BYPOSITION|MF_BITMAP)||
       ChangeMenu(NULL,0,"No menu",108,MF_APPEND|MF_BYPOSITION)||
       GetMenuItemCount(file)!=4||GetMenuItemCount(edit)!=1)goto done;
    rc=19;
    if(!ChangeMenu(file,0,"Exit test",104,MF_APPEND|MF_GRAYED)||
       GetMenuItemCount(file)!=5||!named(file,4,MF_BYPOSITION,"Exit test")||
       !(GetMenuState(file,104,MF_BYCOMMAND)&MF_GRAYED))goto done;
    rc=20;
    if(!ChangeMenu(file,0,"First",105,MF_INSERT|MF_BYPOSITION)||
       !named(file,0,MF_BYPOSITION,"First")||GetMenuItemCount(file)!=6||
       !ChangeMenu(file,103,"Renamed",109,MF_CHANGE|MF_BYCOMMAND)||
       !named(file,109,MF_BYCOMMAND,"Renamed")||
       GetMenuState(file,103,MF_BYCOMMAND)!=0xffff)goto done;
    rc=21;
    if(!ChangeMenu(file,105,NULL,0,MF_DELETE|MF_BYCOMMAND)||
       !ChangeMenu(file,104,NULL,0,MF_DELETE|MF_BYCOMMAND)||
       !ChangeMenu(file,109,NULL,0,MF_DELETE|MF_BYCOMMAND)||
       !DeleteMenu(file,2,MF_BYPOSITION)||
       GetMenuItemCount(file)!=2||GetMenuItemCount(edit)!=1||
       !named(file,0,MF_BYPOSITION,"Open")||!named(file,1,MF_BYPOSITION,"Save"))goto done;
    rc=22;
    bm=CreateBitmap(16,20,1,1,bits);
    if(!bm||!ChangeMenu(file,0,(LPSTR)MAKELONG(bm,0),500,MF_APPEND|MF_BITMAP|MF_CHECKED)||
       GetMenuItemCount(file)!=3||
       !(GetMenuState(file,500,MF_BYCOMMAND)&MF_BITMAP)||
       GetMenuString(file,500,label,sizeof(label),MF_BYCOMMAND)!=0)goto done;
    rc=23;
    if(!ModifyMenu(file,500,MF_BYCOMMAND,501,"Bitmap replaced")||
       !named(file,501,MF_BYCOMMAND,"Bitmap replaced")||
       (GetMenuState(file,501,MF_BYCOMMAND)&MF_BITMAP)||
       !InsertMenu(file,0,MF_BYPOSITION|MF_BITMAP,502,(LPSTR)MAKELONG(bm,0))||
       !(GetMenuState(file,502,MF_BYCOMMAND)&MF_BITMAP)||
       !DeleteMenu(file,501,MF_BYCOMMAND)||!DeleteMenu(file,502,MF_BYCOMMAND)||
       GetMenuItemCount(file)!=2)goto done;
    rc=24;
    if(!AppendMenu(file,MF_BITMAP,500,(LPSTR)MAKELONG(bm,0)))goto done;
    if(cmd&&cmd[0]=='v'){
        MSG msg;
        ShowWindow(hwnd,show);UpdateWindow(hwnd);
        while(GetMessage(&msg,NULL,0,0)){TranslateMessage(&msg);DispatchMessage(&msg);}
        if(!selected)goto done;
    }
    if(!DeleteMenu(file,500,MF_BYCOMMAND)||!DeleteObject(bm))goto done;
    bm=NULL;
    rc=0;
done:
    DestroyWindow(hwnd);
    if(bm)DeleteObject(bm);
    return rc;
}
