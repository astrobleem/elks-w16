/* Independent normal Win16 API witness. Runs as an unchanged 8086 NE. */
#include <windows.h>
#include <string.h>

static char cls[]="OrdApi";
static HINSTANCE inst;
static HWND mainwin,moved;
static char status[]="ORDINARY API PASS";

LRESULT CALLBACK __export ordproc(HWND h,UINT m,WPARAM w,LPARAM l)
{
    if(m==WM_PAINT) {
        PAINTSTRUCT p;char title[32];
        BeginPaint(h,&p);
        if(h==mainwin) {
            TextOut(p.hdc,8,2,status,sizeof(status)-1);
            TextOut(p.hdc,8,14,"Moved tile belongs to RIGHT",27);
        } else if(h==moved) {
            HBRUSH b=CreateSolidBrush(RGB(0,0,255));
            RECT rc;GetClientRect(h,&rc);FillRect(p.hdc,&rc,b);DeleteObject(b);
            SetBkMode(p.hdc,TRANSPARENT);SetTextColor(p.hdc,RGB(255,255,255));
            TextOut(p.hdc,4,2,"MOVED",5);
        } else {
            GetWindowText(h,title,sizeof(title));TextOut(p.hdc,2,2,title,lstrlen(title));
        }
        EndPaint(h,&p);return 0;
    }
    if(m==WM_KEYDOWN&&w=='Q'){PostQuitMessage(0);return 0;}
    if(m==WM_CLOSE){PostQuitMessage(0);return 0;}
    return DefWindowProc(h,m,w,l);
}

static HWND child(HWND p,int x,int y,int width,int height,DWORD style,char *s,UINT id)
{
    return CreateWindow(cls,s,WS_CHILD|WS_VISIBLE|style,x,y,width,height,p,(HMENU)id,inst,0);
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE previous,LPSTR command,int sw)
{
    WNDCLASS wc;MSG msg;HWND left,right,a,b,c,d;
    RECT before,after,lp,rp;
    ATOM atom;char buf[16];BYTE keys[256];DWORD output;
    (void)previous;(void)command;(void)sw;inst=h;
    atom=GlobalAddAtom("MixedCase");
    if(!atom||GlobalGetAtomName(atom,buf,sizeof(buf))!=9||lstrcmp(buf,"MixedCase"))return 21;
    if(GlobalGetAtomName(atom,buf,5)!=4||lstrcmp(buf,"Mixe"))return 22;
    if(GlobalGetAtomName(42,buf,sizeof(buf))!=3||lstrcmp(buf,"#42"))return 23;
    if(GlobalDeleteAtom(atom)||GlobalGetAtomName(atom,buf,sizeof(buf)))return 24;
    memset(keys,0,sizeof(keys));output=0x55AAFFFFUL;
    if(ToAscii('A',0x1e,keys,&output,0)!=1||LOWORD(output)!='a'||HIWORD(output)!=0x55AA)return 25;
    keys[VK_SHIFT]=0x80;
    if(ToAscii('A',0x1e,keys,&output,0)!=1||LOWORD(output)!='A')return 26;
    keys[VK_CAPITAL]=1;
    if(ToAscii('A',0x1e,keys,&output,0)!=1||LOWORD(output)!='a')return 27;
    keys[VK_SHIFT]=0;keys[VK_CONTROL]=0x80;
    if(ToAscii('A',0x1e,keys,&output,0)!=1||LOWORD(output)!=1)return 28;
    if(ToAscii('A',0x801e,keys,&output,0)!=0)return 29;
    memset(&wc,0,sizeof(wc));wc.lpfnWndProc=ordproc;wc.hInstance=h;wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    wc.lpszClassName=cls;if(!RegisterClass(&wc))return 30;
    mainwin=CreateWindow(cls,"Ordinary API witness",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,10,10,300,180,NULL,NULL,h,NULL);
    if(!mainwin)return 31;
    left=child(mainwin,8,30,130,100,0,"LEFT",100);
    right=child(mainwin,150,30,130,100,0,"RIGHT",101);
    if(!left||!right)return 32;
    a=child(left,6,12,85,15,WS_GROUP,"GROUP 1",1);
    b=child(left,6,30,85,15,0,"MOVED",2);
    c=child(left,6,48,85,15,WS_GROUP|WS_DISABLED,"GROUP 2",3);
    d=child(left,6,66,85,15,0,"LAST",4);
    if(!a||!b||!c||!d)return 33;
    if(GetNextDlgGroupItem(left,a,FALSE)!=b||GetNextDlgGroupItem(left,a,TRUE)!=b||
       GetNextDlgGroupItem(left,b,FALSE)!=a||GetNextDlgGroupItem(left,c,FALSE)!=d||
       GetNextDlgGroupItem(left,d,FALSE)!=d)return 34;
    GetWindowRect(b,&before);GetWindowRect(left,&lp);GetWindowRect(right,&rp);
    if(SetParent(b,right)!=left||GetParent(b)!=right||IsChild(left,b)||!IsChild(right,b))return 35;
    GetWindowRect(b,&after);
    if(before.left-lp.left!=after.left-rp.left||before.top-lp.top!=after.top-rp.top)return 36;
    moved=b;
    ShowWindow(mainwin,SW_SHOW);UpdateWindow(mainwin);UpdateWindow(moved);SetFocus(mainwin);
    while(GetMessage(&msg,NULL,0,0)){TranslateMessage(&msg);DispatchMessage(&msg);}
    return msg.wParam;
}
