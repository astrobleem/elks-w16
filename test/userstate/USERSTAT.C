/* Win16 integration test: exercise real USER imports, not the host mocks.
 * A zero WinMain exit code means success; nonzero names the failed check. */
#include <windows.h>

extern BOOL WINAPI IsTwoByteCharPrefix(BYTE);

static char classname[] = "W16StateTest";
static int check_click, click_step, stress_click;
static int probe_erase, erase_calls, accept_erase;
static const UINT click_messages[]={WM_LBUTTONDOWN,WM_LBUTTONUP,WM_LBUTTONDBLCLK,WM_LBUTTONUP};

LRESULT CALLBACK __export state_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (probe_erase && m==WM_ERASEBKGND) {
        erase_calls++;
        return accept_erase;
    }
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
        if (stress_click) {
            if ((!down && (click_step&1)==0) || (down && (click_step&1)!=0)) {
                PostQuitMessage(23);
                return 0;
            }
            InvalidateRect(h,NULL,TRUE);
            UpdateWindow(h);
            if (++click_step==48) PostQuitMessage(0);
            return 0;
        }
        if (click_step>=4 || m!=click_messages[click_step]) PostQuitMessage(23);
        else if (++click_step==4) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, m, w, l);
}

static int window_state(HWND parent, HWND child)
{
    char found[24];
    if(GetClassName(child,found,sizeof(found))!=sizeof(classname)-1 ||
       lstrcmp(found,classname))return 75;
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
    HGLOBAL text=NULL,other=NULL,named=NULL,stored=NULL;
    UINT custom;
    char label[24];LPSTR bytes;int match;
    if (!OpenClipboard(parent)) return result;
    if (!EmptyClipboard() || CountClipboardFormats() ||
        EnumClipboardFormats(0) || IsClipboardFormatAvailable(CF_TEXT)) goto close;
    result=12;
    custom=RegisterClipboardFormat("W16 Named");
    if(custom<0xc000||RegisterClipboardFormat("w16 named")!=custom||
       GetClipboardFormatName(custom,label,sizeof(label))!=9||
       lstrcmp(label,"W16 Named")||GetClipboardFormatName(CF_TEXT,label,sizeof(label)))goto close;
    text=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, 8);
    other=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, 8);
    if (!text || !other) goto close;
    result=13;
    if (SetClipboardData(CF_OEMTEXT, text)!=text) goto close;
    text=NULL;  /* the clipboard owns the block */
    if (SetClipboardData(CF_TEXT, other)!=other) goto close;
    other=NULL;
    named=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,8);
    if(!named||(bytes=(LPSTR)GlobalLock(named))==NULL)goto close;
    bytes[0]='Q';GlobalUnlock(named);
    if(SetClipboardData(custom,named)!=named)goto close;
    stored=named;named=NULL;
    result=14;
    if (CountClipboardFormats()!=3 || EnumClipboardFormats(0)!=CF_OEMTEXT ||
        EnumClipboardFormats(CF_OEMTEXT)!=CF_TEXT || EnumClipboardFormats(CF_TEXT)!=custom ||
        EnumClipboardFormats(custom)||GetClipboardData(custom)!=stored ||
        EnumClipboardFormats(CF_BITMAP) || IsClipboardFormatAvailable(CF_BITMAP)) goto close;
    result=15;
    if (!CloseClipboard()) goto close;
    if (CountClipboardFormats()!=3 || !IsClipboardFormatAvailable(CF_TEXT) ||
        !IsClipboardFormatAvailable(CF_OEMTEXT) || !IsClipboardFormatAvailable(custom)||
        GetClipboardFormatName(custom,label,sizeof(label))!=9||lstrcmp(label,"W16 Named")||
        EnumClipboardFormats(0)) return 16;
    if (!OpenClipboard(parent)) return 17;
    result=18;
    if(GetClipboardData(custom)!=stored||(bytes=(LPSTR)GlobalLock(stored))==NULL)goto close;
    match=bytes[0]=='Q';GlobalUnlock(stored);
    if(!match||!EmptyClipboard()||CountClipboardFormats()||
       IsClipboardFormatAvailable(CF_OEMTEXT)||IsClipboardFormatAvailable(custom)||
       GetClipboardFormatName(custom,label,sizeof(label))!=9||lstrcmp(label,"W16 Named"))goto close;
    result=0;
close:
    if (text) GlobalFree(text);
    if (other) GlobalFree(other);
    if (named) GlobalFree(named);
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
    int rc=0,initial,second;
    if(!m||!other)return 32;
    next=GetSystemMenu(other,FALSE);
    if(!next||m==next||GetSystemMenu(owner,FALSE)!=m)rc=33;
    else if((initial=GetMenuItemCount(m))<=0 || (second=GetMenuItemCount(next))<=0 || GetMenuItemCount(NULL)!=-1)rc=33;
    else{
        EnableMenuItem(m,SC_CLOSE,MF_BYCOMMAND|MF_GRAYED);
        if(!(GetMenuState(m,SC_CLOSE,MF_BYCOMMAND)&MF_GRAYED)||
            GetMenuState(next,SC_CLOSE,MF_BYCOMMAND)!=0)rc=34;
        else if(!AppendMenu(m,MF_STRING,0x220,"Custom menu")||
                GetMenuState(m,0x220,MF_BYCOMMAND)==(UINT)-1 ||
                GetMenuItemCount(m)!=initial+1 || GetMenuItemCount(next)!=second)rc=35;
        else if(GetSystemMenu(owner,TRUE)||GetMenuState(m,SC_CLOSE,MF_BYCOMMAND)!=(UINT)-1 || GetMenuItemCount(m)!=-1)rc=36;
        else{
            fresh=GetSystemMenu(owner,FALSE);
            if(!fresh||GetMenuState(fresh,SC_CLOSE,MF_BYCOMMAND)||
                GetMenuState(fresh,0x220,MF_BYCOMMAND)!=(UINT)-1 || GetMenuItemCount(fresh)!=initial)rc=37;
        }
    }
    DestroyWindow(other);
    if(!rc&&(GetMenuState(next,SC_CLOSE,MF_BYCOMMAND)!=(UINT)-1 || GetMenuItemCount(next)!=-1))rc=38;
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

static void message_wait(void)
{
    DWORD begin=GetTickCount();
    while ((DWORD)(GetTickCount()-begin)<120UL) {}
}

static int message_matches(MSG *m,int code,int x,int y)
{
    return m->message==WM_USER+7 && m->wParam==code && m->pt.x==x && m->pt.y==y &&
           GetMessagePos()==MAKELONG(x,y) && (DWORD)GetMessageTime()==m->time;
}

/* Opt-in because it deliberately posts WM_QUIT and moves the guest cursor. */
static int message_state(HINSTANCE inst)
{
    HWND hwnd=CreateWindow(classname,"Message snapshot",WS_OVERLAPPED,
                           10,10,120,70,NULL,NULL,inst,NULL);
    MSG m;
    DWORD first,second;
    int rc=0;
    if(!hwnd)return 39;
    if(GetMessageTime() || GetMessagePos()){rc=40;goto end;}

    SetCursorPos(30,40);
    message_wait();
    if(!PostMessage(hwnd,WM_USER+7,1,0)){rc=41;goto end;}
    message_wait();
    SetCursorPos(70,30);
    if(!PostMessage(hwnd,WM_USER+7,2,0)){rc=42;goto end;}
    message_wait();
    SetCursorPos(100,50);
    if(!PeekMessage(&m,hwnd,WM_USER+7,WM_USER+7,PM_NOREMOVE) ||
       !message_matches(&m,1,30,40)){rc=43;goto end;}
    first=m.time;
    if(!PeekMessage(&m,hwnd,WM_USER+7,WM_USER+7,PM_REMOVE) ||
       !message_matches(&m,1,30,40) || m.time!=first){rc=44;goto end;}
    if(!GetMessage(&m,hwnd,WM_USER+7,WM_USER+7) ||
       !message_matches(&m,2,70,30)){rc=45;goto end;}
    second=m.time;
    if((DWORD)(second-first)<100 || (DWORD)(GetTickCount()-second)<100){rc=46;goto end;}
    if(PeekMessage(&m,hwnd,WM_USER+7,WM_USER+7,PM_REMOVE) ||
       (DWORD)GetMessageTime()!=second || GetMessagePos()!=MAKELONG(70,30)){rc=47;goto end;}
    PostQuitMessage(7);
    if(!PeekMessage(&m,NULL,0,0,PM_NOREMOVE) || m.message!=WM_QUIT ||
       m.wParam!=7 || m.time!=second || GetMessagePos()!=MAKELONG(70,30)){rc=48;goto end;}
    if(GetMessage(&m,NULL,0,0) || m.message!=WM_QUIT || m.wParam!=7 ||
       m.time!=second || m.pt.x!=70 || m.pt.y!=30 ||
       (DWORD)GetMessageTime()!=second || GetMessagePos()!=MAKELONG(70,30))rc=49;
end:
    DestroyWindow(hwnd);
    return rc;
}

/* Timer delivery must continue without a Nano-X input event or repaint. */
static int idle_timer_state(HINSTANCE inst)
{
    HWND hwnd=CreateWindow(classname,"Idle timer",WS_OVERLAPPED,
                           10,10,120,70,NULL,NULL,inst,NULL);
    MSG m;
    DWORD start,last,tm;
    UINT timer;
    int n=0,steps=0,rc=0;
    if(!hwnd)return 51;
    timer=SetTimer(hwnd,17,60,NULL);
    if(!timer){DestroyWindow(hwnd);return 52;}
    start=last=GetTickCount();
    while(n<8 && steps++<100 && GetMessage(&m,NULL,0,0)){
        if(m.hwnd==hwnd && m.message==WM_TIMER && m.wParam==timer){
            tm=(DWORD)GetMessageTime();
            if(tm!=m.time || (DWORD)(tm-last)<50 || (DWORD)(tm-last)>400){rc=53;break;}
            last=tm;
            ++n;
        }
    }
    KillTimer(hwnd,timer);
    DestroyWindow(hwnd);
    return rc?rc:(n==8 && (DWORD)(last-start)>=440 ? 0 : 54);
}

static int global_capacity(void)
{
    HGLOBAL marker,probe,large[8],slots[48];
    DWORD n,after;
    LPSTR text;
    int i=0,j=0,result=0;
    marker=GlobalAlloc(GMEM_MOVEABLE,32);
    if(!marker)return 55;
    text=(LPSTR)GlobalLock(marker);
    if(!text){GlobalFree(marker);return 56;}
    text[0]=0x5a;
    n=GlobalCompact(0);
    if(!n || n>65520UL || (n&15) || text[0]!=0x5a){result=57;goto end;}
    while(i<8 && n==65520UL){
        large[i]=GlobalAlloc(GMEM_MOVEABLE,n);
        if(!large[i]){result=58;goto end;}
        ++i;
        n=GlobalCompact(0x100000UL);
        if(n>65520UL || (n&15)){result=59;goto end;}
    }
    if(!n){ /* It may be completely exhausted; let one block go. */
        if(!i){result=60;goto end;}
        GlobalFree(large[--i]);
        n=GlobalCompact(0);
    }
    probe=GlobalAlloc(GMEM_MOVEABLE,n);
    if(!probe){result=61;goto end;}
    GlobalFree(probe);
    if(n<65520UL){
        probe=GlobalAlloc(GMEM_MOVEABLE,n+16);
        if(probe){GlobalFree(probe);result=62;goto end;}
    }
    while(j<48 && (slots[j]=GlobalAlloc(GMEM_MOVEABLE,0))!=NULL)++j;
    if(!j || GlobalCompact(0)!=0){result=63;goto end;}
    GlobalFree(slots[--j]);
    after=GlobalCompact(0);
    if(after!=n || text[0]!=0x5a)result=64;
end:
    while(j)GlobalFree(slots[--j]);
    while(i)GlobalFree(large[--i]);
    GlobalUnlock(marker);
    GlobalFree(marker);
    return result;
}

static int raw_keyboard_state(HINSTANCE inst)
{
    HWND hwnd=CreateWindow(classname,"W16 raw keyboard",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                           10,10,200,90,NULL,NULL,inst,NULL);
    MSG m;
    UINT timer;
    int down=0,up=0,chars=0,rc=0;
    if(!hwnd)return 65;
    SetFocus(hwnd);
    timer=SetTimer(hwnd,21,8000,NULL);
    if(!timer){DestroyWindow(hwnd);return 66;}
    while((down<2 || up<2 || chars<2) && GetMessage(&m,NULL,0,0)){
        if(m.message==WM_TIMER){rc=67;break;}
        if(m.message==WM_KEYDOWN && (m.wParam=='N'||m.wParam=='X')){
            if(m.wParam!=(down==0?'N':'X') || !(GetKeyState(m.wParam)&0x8000)){
                rc=68;break;
            }
            ++down;
            TranslateMessage(&m);
        }else if(m.message==WM_KEYUP && (m.wParam=='N'||m.wParam=='X')){
            if(m.wParam!=(up==0?'N':'X') || (GetKeyState(m.wParam)&0x8000)){
                rc=69;break;
            }
            ++up;
        }else if(m.message==WM_CHAR){
            if(m.wParam!=(chars==0?'n':'x')){rc=70;break;}
            ++chars;
        }else DispatchMessage(&m);
    }
    KillTimer(hwnd,timer);
    DestroyWindow(hwnd);
    return rc?rc:(down==2 && up==2 && chars==2 ? 0 : 71);
}

/* Requires w16 -H 8192. The EXE's linked minimum is only 1 KiB. */
static int reserved_heap(void)
{
    HLOCAL h=LocalAlloc(LMEM_FIXED|LMEM_ZEROINIT,4096);
    if(!h)return 73;
    if(LocalSize(h)<4096 || LocalFree(h))return 74;
    return 0;
}

/* Real multiline controls expose their task-local text handle. */
static int multiline_state(HINSTANCE inst)
{
    HWND parent,edit;
    HLOCAL old,newbuf;
    LPSTR p;
    char buf[40];
    int rc=0;
    parent=CreateWindow(classname,"Edit test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                        10,10,200,112,NULL,NULL,inst,NULL);
    if(!parent)return 76;
    edit=CreateWindow("EDIT","",WS_CHILD|WS_VISIBLE|ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL,
                      2,2,150,68,parent,(HMENU)15,inst,NULL);
    if(!edit){rc=77;goto done;}
    SetFocus(edit);
    old=(HLOCAL)SendMessage(edit,EM_GETHANDLE,0,0);
    if(!old||!LocalSize(old)||SendMessage(edit,EM_GETLINECOUNT,0,0)!=1){rc=78;goto done;}
    SetWindowText(edit,"abc\r\ndef\r\n");
    if(GetWindowText(edit,buf,sizeof(buf))!=10 || lstrcmp(buf,"abc\r\ndef\r\n") ||
       SendMessage(edit,EM_GETLINECOUNT,0,0)!=3 ||
       SendMessage(edit,EM_GETSEL,0,0)!=0 || SendMessage(edit,EM_GETMODIFY,0,0)){rc=79;goto done;}
    SendMessage(edit,EM_SETSEL,0,MAKELONG(3,3));
    SendMessage(edit,WM_CHAR,'!',1);
    SendMessage(edit,WM_CHAR,VK_RETURN,1);
    if(SendMessage(edit,EM_GETLINECOUNT,0,0)!=4 || GetWindowTextLength(edit)!=13 ||
       !SendMessage(edit,EM_GETMODIFY,0,0)){rc=80;goto done;}
    SendMessage(edit,WM_CHAR,VK_BACK,1);
    if(GetWindowText(edit,buf,sizeof(buf))!=11 || lstrcmp(buf,"abc!\r\ndef\r\n") ||
       SendMessage(edit,EM_LINEINDEX,1,0)!=6){rc=81;goto done;}
    newbuf=LocalAlloc(LMEM_MOVEABLE|LMEM_ZEROINIT,64);
    p=(LPSTR)LocalLock(newbuf);
    if(!p){rc=82;goto done;}
    lstrcpy(p,"one\r\ntwo");
    LocalUnlock(newbuf);
    if(!SendMessage(edit,EM_SETHANDLE,newbuf,0)){LocalFree(newbuf);rc=83;goto done;}
    if(SendMessage(edit,EM_GETHANDLE,0,0)!=newbuf||!LocalSize(old)||
       SendMessage(edit,EM_GETMODIFY,0,0)||SendMessage(edit,EM_GETSEL,0,0)!=0){rc=84;goto done;}
    LocalFree(old);
    SendMessage(edit,EM_SETSEL,0,MAKELONG(0,3));
    SendMessage(edit,EM_REPLACESEL,0,(LPARAM)(LPCSTR)"XYZ");
    if(GetWindowText(edit,buf,sizeof(buf))!=8 || lstrcmp(buf,"XYZ\r\ntwo") ||
       SendMessage(edit,EM_GETSEL,0,0)!=MAKELONG(3,3)){rc=85;goto done;}
    SendMessage(edit,EM_SETSEL,0,MAKELONG(0,3));
    SendMessage(edit,WM_COPY,0,0);
    if(GetClipboardOwner()!=edit || !IsClipboardFormatAvailable(CF_TEXT)){rc=94;goto done;}
    SendMessage(edit,WM_CUT,0,0);
    if(GetWindowText(edit,buf,sizeof(buf))!=5||lstrcmp(buf,"\r\ntwo")){rc=95;goto done;}
    SendMessage(edit,WM_PASTE,0,0);
    if(GetWindowText(edit,buf,sizeof(buf))!=8||lstrcmp(buf,"XYZ\r\ntwo")){rc=96;goto done;}
    if(!SendMessage(edit,EM_CANUNDO,0,0) || !SendMessage(edit,WM_UNDO,0,0) ||
       GetWindowText(edit,buf,sizeof(buf))!=5 || lstrcmp(buf,"\r\ntwo")){rc=98;goto done;}
    if(!SendMessage(edit,EM_UNDO,0,0) || GetWindowText(edit,buf,sizeof(buf))!=8 ||
       lstrcmp(buf,"XYZ\r\ntwo") || SendMessage(edit,EM_GETSEL,0,0)!=MAKELONG(0,3)){rc=99;goto done;}
    SendMessage(edit,EM_EMPTYUNDOBUFFER,0,0);
    if(SendMessage(edit,EM_CANUNDO,0,0) || SendMessage(edit,EM_UNDO,0,0)){rc=100;goto done;}
    DestroyWindow(edit);
    if(LocalSize(newbuf))rc=86;
    else if(GetClipboardOwner() || !IsClipboardFormatAvailable(CF_TEXT))rc=97;
done:
    DestroyWindow(parent);
    return rc;
}

static int display_escape_state(void)
{
    HDC screen=CreateDC("display",NULL,NULL,NULL),memory;
    unsigned code;
    DWORD rgb=0x87654321UL;
    int rc=0;
    if(!screen)return 87;
    if(CreateDC("NoSuchPrinter","NoSuchPrinter","LPT1",NULL) ||
       CreateDC(NULL,NULL,NULL,NULL)){rc=88;goto release;}
    memory=CreateCompatibleDC(screen);
    if(!memory){rc=89;goto release;}
    code=GETCOLORTABLE;
    if(Escape(screen,QUERYESCSUPPORT,2,(LPCSTR)&code,NULL)!=1 ||
       Escape(memory,QUERYESCSUPPORT,2,(LPCSTR)&code,NULL) ||
       Escape(screen,QUERYESCSUPPORT,1,(LPCSTR)&code,NULL)){rc=90;goto dispose;}
    code=STARTDOC;
    if(Escape(screen,QUERYESCSUPPORT,2,(LPCSTR)&code,NULL) ||
       Escape(screen,STARTDOC,4,"Test",&rgb) || rgb!=0x87654321UL){rc=91;goto dispose;}
    code=0xffff;
    if(Escape(screen,GETCOLORTABLE,2,(LPCSTR)&code,&rgb) || rgb!=0x87654321UL){rc=92;goto dispose;}
    code=0;
    if(Escape(screen,GETCOLORTABLE,2,(LPCSTR)&code,&rgb)!=1 ||
       (rgb&0xff000000UL) || Escape(memory,GETCOLORTABLE,2,(LPCSTR)&code,&rgb))
        rc=93;
dispose:
    DeleteDC(memory);
release:
    DeleteDC(screen);
    return rc;
}

static int dialog_control_state(HINSTANCE inst)
{
    HWND parent,a,b,c,d,e;
    HMENU m;
    int rc=101;
    parent=CreateWindow(classname,"Dialog navigation",WS_VISIBLE|WS_OVERLAPPEDWINDOW,
                        8,8,200,126,NULL,NULL,inst,NULL);
    if(!parent)return rc;
    a=CreateWindow(classname,"A",WS_CHILD|WS_VISIBLE|WS_TABSTOP,1,1,60,12,parent,(HMENU)15,inst,NULL);
    b=CreateWindow(classname,"B",WS_CHILD|WS_TABSTOP,1,14,60,12,parent,(HMENU)81,inst,NULL);
    c=CreateWindow(classname,"C",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_DISABLED,1,27,60,12,parent,(HMENU)30,inst,NULL);
    d=CreateWindow(classname,"D",WS_CHILD|WS_VISIBLE|WS_TABSTOP,1,40,60,12,parent,(HMENU)12,inst,NULL);
    if(!a||!b||!c||!d)goto done;
    rc=102;
    if(GetDlgCtrlID(a)!=15||GetDlgCtrlID(d)!=12||GetDlgCtrlID(parent)||
       GetNextDlgTabItem(parent,a,FALSE)!=d||GetNextDlgTabItem(parent,d,TRUE)!=a)goto done;
    DestroyWindow(b);
    e=CreateWindow(classname,"E",WS_CHILD|WS_VISIBLE|WS_TABSTOP,1,53,60,12,parent,(HMENU)77,inst,NULL);
    rc=103;
    if(!e||GetDlgCtrlID(e)!=77||GetNextDlgTabItem(parent,d,FALSE)!=e||
       GetNextDlgTabItem(parent,e,FALSE)!=a||GetNextDlgTabItem(parent,a,TRUE)!=e)goto done;
    m=GetSystemMenu(parent,FALSE);
    rc=104;
    if(!m||!ChangeMenu(m,0,"Sample",0x210,MF_APPEND)||
       !ChangeMenu(m,0x210,"Edited",0x211,MF_CHANGE)||
       !ChangeMenu(m,0x211,NULL,0,MF_DELETE)||
       ChangeMenu(m,0x211,NULL,0,MF_DELETE))goto done;
    rc=0;
done:
    DestroyWindow(parent);
    return rc;
}

static int keyboard_module_state(void)
{
    HMODULE k=GetModuleHandle("KEYBOARD");
    UINT (FAR PASCAL *map)(UINT,UINT);
    int (FAR PASCAL *name)(LONG,LPSTR,int);
    char text[16];
    if(!k)return 105;
    map=(UINT(FAR PASCAL *)(UINT,UINT))GetProcAddress(k,"MapVirtualKey");
    name=(int(FAR PASCAL *)(LONG,LPSTR,int))GetProcAddress(k,(LPCSTR)133UL);
    if(!map||!name||GetProcAddress(k,"NoSuchFunction"))return 106;
    if(map('A',0)!=0x1e||map(0x1e,1)!='A'||map('A',2)!='A'||map(0xffff,0))return 107;
    if(name(0x011c0000L,text,sizeof(text))<1||lstrcmp(text,"Num Enter"))return 108;
    if(name(0x000e0000L,text,5)!=4||lstrcmp(text,"Back"))return 109;
    return 0;
}

static int popup_state(HINSTANCE inst)
{
    HWND owner, child, free_popup, owned;
    if(AnyPopup())return 110;
    owner=CreateWindow(classname,"Owner",WS_VISIBLE|WS_OVERLAPPEDWINDOW,
                       8,8,192,100,NULL,NULL,inst,NULL);
    if(!owner)return 111;
    child=CreateWindow(classname,"Child",WS_VISIBLE|WS_CHILD,
                       4,4,64,32,owner,(HMENU)1,inst,NULL);
    free_popup=CreateWindow(classname,"Unowned",WS_VISIBLE|WS_POPUP,
                            8,8,64,32,NULL,NULL,inst,NULL);
    owned=CreateWindow(classname,"Owned",WS_POPUP,
                       8,8,64,32,owner,NULL,inst,NULL);
    if(!child||!free_popup||!owned||AnyPopup())return 112;
    ShowWindow(owned,SW_SHOW);
    if(!AnyPopup())return 113;
    ShowWindow(owned,SW_HIDE);
    if(AnyPopup())return 114;
    ShowWindow(owned,SW_SHOW);
    DestroyWindow(owned);
    if(AnyPopup())return 115;
    owned=CreateWindow(classname,"Owned overlap",WS_VISIBLE|WS_OVERLAPPEDWINDOW,
                       8,8,64,42,owner,NULL,inst,NULL);
    if(!owned||!AnyPopup())return 116;
    DestroyWindow(owner);
    DestroyWindow(free_popup);
    return AnyPopup()?117:0;
}

static int same_rect(const RECT *a,const RECT *b)
{
    return a->left==b->left && a->top==b->top &&
           a->right==b->right && a->bottom==b->bottom;
}

static int update_rect_state(HINSTANCE inst)
{
    HWND w;
    RECT dirty,actual;
    int rc=119;
    probe_erase=1;
    w=CreateWindow(classname,"Update rectangle",WS_VISIBLE|WS_OVERLAPPEDWINDOW,
                   8,8,160,100,NULL,NULL,inst,NULL);
    if(!w)return rc;
    ValidateRect(w,NULL);
    SetRect(&actual,99,99,99,99);
    if(GetUpdateRect(w,&actual,TRUE)||!IsRectEmpty(&actual))goto done;
    erase_calls=0;
    rc=120;
    SetRect(&dirty,5,6,25,26);
    InvalidateRect(w,&dirty,FALSE);
    if(!GetUpdateRect(w,&actual,TRUE)||!same_rect(&dirty,&actual)||erase_calls)goto done;
    rc=121;
    InvalidateRect(w,&dirty,TRUE);
    if(!GetUpdateRect(w,&actual,FALSE)||!same_rect(&dirty,&actual)||erase_calls)goto done;
    if(!GetUpdateRect(w,&actual,TRUE)||!same_rect(&dirty,&actual)||erase_calls!=1)goto done;
    if(!GetUpdateRect(w,&actual,TRUE)||!same_rect(&dirty,&actual)||erase_calls!=2)goto done;
    rc=122;
    accept_erase=1;
    if(!GetUpdateRect(w,&actual,TRUE)||!same_rect(&dirty,&actual)||erase_calls!=3)goto done;
    if(!GetUpdateRect(w,&actual,TRUE)||!same_rect(&dirty,&actual)||erase_calls!=3)goto done;
    ValidateRect(w,NULL);
    if(GetUpdateRect(w,&actual,FALSE)||!IsRectEmpty(&actual))goto done;
    rc=0;
done:
    DestroyWindow(w);
    return rc;
}


static int rectvisible_state(void)
{
    HDC screen=GetDC(NULL),mem=NULL,dead;
    HBITMAP bitmap=NULL,previous=NULL;
    RECT rc;int w=0,h=0,result=123;
    if(!screen)return result;
    w=GetDeviceCaps(screen,HORZRES);h=GetDeviceCaps(screen,VERTRES);
    if(w<2||h<2)goto done;
    result=124;
    SetRect(&rc,0,0,1,1);if(!RectVisible(screen,&rc))goto done;
    SetRect(&rc,-2,-2,1,1);if(!RectVisible(screen,&rc))goto done;
    SetRect(&rc,w-1,h-1,w+1,h+1);if(!RectVisible(screen,&rc))goto done;
    SetRect(&rc,w,0,w+1,1);if(RectVisible(screen,&rc))goto done;
    SetRect(&rc,0,h,1,h+1);if(RectVisible(screen,&rc))goto done;
    SetRect(&rc,0,0,0,1);if(RectVisible(screen,&rc))goto done;
    if(RectVisible(screen,NULL)||RectVisible(NULL,&rc))goto done;
    SetViewportOrg(screen,5,6);
    SetRect(&rc,-5,-6,-4,-5);if(!RectVisible(screen,&rc))goto done;
    SetViewportOrg(screen,0,0);
    result=125;
    if(!SetMapMode(screen,MM_ANISOTROPIC))goto done;
    SetWindowExt(screen,10,10);SetViewportExt(screen,-10,10);SetViewportOrg(screen,10,0);
    SetRect(&rc,9,0,10,1);if(!RectVisible(screen,&rc))goto done;
    SetRect(&rc,10,0,11,1);if(RectVisible(screen,&rc))goto done;
    SetMapMode(screen,MM_TEXT);SetViewportOrg(screen,0,0);
    result=126;
    mem=CreateCompatibleDC(screen);if(!mem)goto done;
    SetRect(&rc,0,0,1,1);if(!RectVisible(mem,&rc))goto done;
    SetRect(&rc,1,0,2,1);if(RectVisible(mem,&rc))goto done;
    bitmap=CreateCompatibleBitmap(screen,13,7);if(!bitmap)goto done;
    previous=(HBITMAP)SelectObject(mem,bitmap);if(!previous)goto done;
    SetRect(&rc,12,6,13,7);if(!RectVisible(mem,&rc))goto done;
    SetRect(&rc,13,6,14,7);if(RectVisible(mem,&rc))goto done;
    SetRect(&rc,-1,-1,1,1);if(!RectVisible(mem,&rc))goto done;
    result=127;
    SetWindowOrg(mem,20,10);SetViewportOrg(mem,2,3);
    SetRect(&rc,18,7,19,8);if(!RectVisible(mem,&rc))goto done;
    SetRect(&rc,31,7,32,8);if(RectVisible(mem,&rc))goto done;
    SelectObject(mem,previous);previous=NULL;
    if(!DeleteObject(bitmap))goto done;
    bitmap=NULL;
    dead=mem;if(!DeleteDC(mem))goto done;
    mem=NULL;SetRect(&rc,0,0,1,1);if(RectVisible(dead,&rc))goto done;
    result=0;
done:
    if(mem&&previous)SelectObject(mem,previous);
    if(bitmap)DeleteObject(bitmap);
    if(mem)DeleteDC(mem);
    SetMapMode(screen,MM_TEXT);SetViewportOrg(screen,0,0);
    ReleaseDC(NULL,screen);return result;
}

/* Ordinary Win16 brush origin queries. Only documented 0..7 device units. */
static int brushorigin_state(void)
{
    static WORD rows[8]={0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055};
    HDC screen=GetDC(NULL),mem=NULL;
    HBITMAP pattern=NULL;
    HBRUSH brush=NULL,sp=NULL,mp=NULL;
    int result=128,sl,ml;
    if(!screen)return result;
    mem=CreateCompatibleDC(screen);
    if(!mem)goto done;
    pattern=CreateBitmap(8,8,1,1,rows);
    if(!pattern)goto done;
    brush=CreatePatternBrush(pattern);
    if(!brush)goto done;
    sp=(HBRUSH)SelectObject(screen,brush);
    mp=(HBRUSH)SelectObject(mem,brush);
    if(!sp||!mp)goto done;
    result=129;
    if(GetBrushOrg(screen)||GetBrushOrg(mem))goto done;
    if(SetBrushOrg(screen,2,7)||SetBrushOrg(mem,6,1))goto done;
    if(GetBrushOrg(screen)!=MAKELONG(2,7)||GetBrushOrg(mem)!=MAKELONG(6,1))goto done;
    /* The mapping origin is unrelated to this device-coordinate attribute. */
    SetWindowOrg(screen,5,6);SetViewportOrg(screen,3,4);
    SetWindowOrg(mem,4,5);SetViewportOrg(mem,1,2);
    if(GetBrushOrg(screen)!=MAKELONG(2,7)||GetBrushOrg(mem)!=MAKELONG(6,1))goto done;
    result=130;
    sl=SaveDC(screen);ml=SaveDC(mem);
    if(!sl||!ml)goto done;
    if(SetBrushOrg(screen,1,4)!=MAKELONG(2,7)||SetBrushOrg(mem,7,3)!=MAKELONG(6,1))goto done;
    if(GetBrushOrg(screen)!=MAKELONG(1,4)||GetBrushOrg(mem)!=MAKELONG(7,3))goto done;
    result=131;
    if(!SaveDC(screen)||!SaveDC(mem))goto done;
    if(SetBrushOrg(screen,3,5)!=MAKELONG(1,4)||SetBrushOrg(mem,5,6)!=MAKELONG(7,3))goto done;
    if(!RestoreDC(screen,-1)||!RestoreDC(mem,-1))goto done;
    if(GetBrushOrg(screen)!=MAKELONG(1,4)||GetBrushOrg(mem)!=MAKELONG(7,3))goto done;
    if(!RestoreDC(screen,sl)||!RestoreDC(mem,ml))goto done;
    if(GetBrushOrg(screen)!=MAKELONG(2,7)||GetBrushOrg(mem)!=MAKELONG(6,1))goto done;
    result=132;
    if(SetBrushOrg(screen,0,0)!=MAKELONG(2,7)||SetBrushOrg(mem,0,0)!=MAKELONG(6,1))goto done;
    if(GetBrushOrg(screen)||GetBrushOrg(mem))goto done;
    result=0;
done:
    if(mem&&mp)SelectObject(mem,mp);
    if(screen&&sp)SelectObject(screen,sp);
    if(mem)DeleteDC(mem);
    SetWindowOrg(screen,0,0);SetViewportOrg(screen,0,0);
    ReleaseDC(NULL,screen);
    if(brush)DeleteObject(brush);
    if(pattern)DeleteObject(pattern);
    return result;
}

/* Dynamic menu strings like a Win3 application's bounded font list. */
static int menu_mutation_state(HINSTANCE instance)
{
    HWND parent=CreateWindow(classname,"Menu mutation",WS_OVERLAPPEDWINDOW,
                            4,4,180,100,NULL,NULL,instance,NULL);
    HMENU menu,font,style,nest,size;
    char label[4],actual[24];int i,result=133;
    if(!parent)return result;
    menu=LoadMenu(instance,MAKEINTRESOURCE(101));
    if(!menu||!SetMenu(parent,menu))goto done;
    font=GetSubMenu(menu,0);style=GetSubMenu(menu,1);size=GetSubMenu(menu,2);
    nest=GetSubMenu(style,0);
    if(!font||!style||!nest||!size||GetMenuItemCount(menu)!=3||
       GetMenuItemCount(font)!=1||GetMenuItemCount(style)!=2||GetMenuItemCount(size)!=1)goto done;
    result=134;
    label[0]='F';label[3]=0;
    for(i=0;i<15;i++){
        label[1]='0'+i/10;label[2]='0'+i%10;
        if(!InsertMenu(font,301,MF_BYCOMMAND,400+i,label))goto done;
        if(GetSubMenu(menu,1)!=style||GetSubMenu(menu,2)!=size||GetSubMenu(style,0)!=nest)goto done;
    }
    if(GetMenuItemCount(font)!=16||GetMenuItemCount(menu)!=3||
       GetMenuItemCount(style)!=2||GetMenuItemCount(nest)!=1)goto done;
    result=135;
    for(i=0;i<15;i++){
        label[1]='0'+i/10;label[2]='0'+i%10;
        if(GetMenuString(font,i,actual,sizeof(actual),MF_BYPOSITION)!=3||lstrcmp(actual,label))goto done;
    }
    if(!GetMenuString(font,301,actual,sizeof(actual),MF_BYCOMMAND)||lstrcmp(actual,"Placeholder"))goto done;
    for(i=14;i>=0;i--)if(!DeleteMenu(font,400+i,MF_BYCOMMAND))goto done;
    if(GetMenuItemCount(font)!=1||GetSubMenu(menu,1)!=style||GetSubMenu(menu,2)!=size)goto done;
    result=136;
    if(!InsertMenu(font,0,MF_BYPOSITION,420,"First")||
       !InsertMenu(font,(UINT)-1,MF_BYPOSITION,421,"Last")||
       !ChangeMenu(font,301,"Middle",422,MF_INSERT|MF_BYCOMMAND))goto done;
    if(GetMenuItemCount(font)!=4||GetMenuString(font,0,actual,sizeof(actual),MF_BYPOSITION)!=5||lstrcmp(actual,"First"))goto done;
    if(GetMenuString(font,1,actual,sizeof(actual),MF_BYPOSITION)!=6||lstrcmp(actual,"Middle"))goto done;
    if(GetMenuString(font,3,actual,sizeof(actual),MF_BYPOSITION)!=4||lstrcmp(actual,"Last"))goto done;
    if(!DeleteMenu(font,0,MF_BYPOSITION)||!DeleteMenu(font,421,MF_BYCOMMAND)||
       !DeleteMenu(font,422,MF_BYCOMMAND)||GetMenuItemCount(font)!=1)goto done;
    result=137;
    if(!DeleteMenu(style,0,MF_BYPOSITION)||GetMenuItemCount(nest)!=-1||
       GetMenuItemCount(style)!=1||GetSubMenu(menu,2)!=size)goto done;
    if(!DeleteMenu(menu,0,MF_BYPOSITION)||GetMenuItemCount(font)!=-1||
       GetMenuItemCount(menu)!=2||GetSubMenu(menu,0)!=style||GetSubMenu(menu,1)!=size)goto done;
    if(!GetMenuString(style,502,actual,sizeof(actual),MF_BYCOMMAND)||lstrcmp(actual,"&Xray"))goto done;
    if(!GetMenuString(size,601,actual,sizeof(actual),MF_BYCOMMAND)||lstrcmp(actual,"Size"))goto done;
    result=0;
done:
    DestroyWindow(parent);return result;
}

/* Exact ordinary and edge case observations of the Windows 3.0 GDI
 * arithmetic API; Watcom consumes its documented signed AX result. */
static int muldiv_state(void)
{
#define MIN16 (-32767-1)
    static const int cases[][4]={
        {0,7,3,0},
        {1,1,2,1},
        {-1,1,2,-1},
        {1,-1,2,-1},
        {1,1,-2,-1},
        {-1,-1,2,1},
        {-1,1,-2,1},
        {-1,-1,-2,-1},
        {1,1,3,0},
        {2,1,3,1},
        {3,1,2,2},
        {-3,1,2,-2},
        {7,11,5,15},
        {-7,11,5,-15},
        {12345,23456,32767,8837},
        {10000,30000,10001,29997},
        {30000,20000,32767,18311},
        {-30000,20000,-32767,18311},
        {32767,2,2,32767},
        {MIN16,2,2,MIN16},
        {32767,32767,32767,32767},
        {32767,32767,32766,32767},
        {32767,32767,1,32767},
        {-32767,32767,1,MIN16},
        {32767,32767,-1,MIN16},
        {MIN16,MIN16,1,32767},
        {1,1,0,32767},
        {-1,1,0,MIN16},
        {0,-1,0,MIN16},
        {0,0,0,32767},
        {MIN16,1,1,MIN16},
        {MIN16,-1,1,32767},
        {MIN16,1,2,-16384},
        {32767,1,2,16384},
        {1,1,MIN16,-1},
        {MIN16,1,MIN16,2},
        {32767,1,MIN16,-2},
        {0,1,MIN16,-1},
        {0,-1,MIN16,1},
        {MIN16,MIN16,MIN16,MIN16},
        {MIN16,MIN16,32767,32767},
        {32767,32767,MIN16,-32767},
        {32767,MIN16,MIN16,32767},
        {MIN16,32767,MIN16,32767},
        {2,4,3,3},
        {-2,-4,-3,-3},
    };
    unsigned i;
    for(i=0;i<sizeof cases/sizeof cases[0];i++)
        if(MulDiv(cases[i][0],cases[i][1],cases[i][2])!=cases[i][3])return 138+i;
    return 0;
#undef MIN16
}

/* A line longer than the runtime's small internal text buffer must be
 * measured in full; compare independent one-character font extents. */
static char metric_line[257];
static int metric_plain(HDC dc)
{
    static const char chars[]="Wi .";
    static const int lengths[]={127,128,129,257};
    DWORD e;WORD widths[4],height=0;
    int i,j,n,expected;
    for(i=0;i<4;i++){
        e=GetTextExtent(dc,chars+i,1);
        if(!LOWORD(e)||!HIWORD(e)||(height&&height!=HIWORD(e)))return 0;
        widths[i]=LOWORD(e);height=HIWORD(e);
    }
    for(i=0;i<sizeof(metric_line);i++)metric_line[i]=chars[i&3];
    for(j=0;j<sizeof(lengths)/sizeof(lengths[0]);j++){
        n=lengths[j];expected=0;
        for(i=0;i<n;i++)expected+=widths[i&3];
        e=GetTextExtent(dc,metric_line,n);
        if(LOWORD(e)!=expected||HIWORD(e)!=height)return 0;
    }
    return 1;
}
static int metric_justify(HDC dc)
{
    DWORD plain,e;int result=0;
    /* There are 64 spaces, 32 on each side of the first chunk boundary.
     * 37 pixels over 64 breaks distinguishes carrying the rounding error
     * from incorrectly restarting the justification on each chunk. */
    plain=GetTextExtent(dc,metric_line,sizeof(metric_line));
    if(!LOWORD(plain)||!SetTextJustification(dc,37,64))goto done;
    e=GetTextExtent(dc,metric_line,sizeof(metric_line));
    if(HIWORD(e)!=HIWORD(plain)||LOWORD(e)!=LOWORD(plain)+37||
       GetTextExtent(dc,metric_line,sizeof(metric_line))!=e)goto done;
    if(!SetTextJustification(dc,-37,64))goto done;
    e=GetTextExtent(dc,metric_line,sizeof(metric_line));
    if(HIWORD(e)!=HIWORD(plain)||LOWORD(e)!=LOWORD(plain)-37||
       GetTextExtent(dc,metric_line,sizeof(metric_line))!=e)goto done;
    result=1;
 done:
    SetTextJustification(dc,0,0);return result;
}

/* Compare an actual visible trailing glyph against its short-call raster,
 * beyond the former 128-character screen TextOut boundary. */
static int same_text_pixels(HDC dc,int x,int y,int z,int width,int height)
{
    int i,j,ink=0;COLORREF a,b;
    for(j=0;j<height;j++)for(i=0;i<width;i++){
        a=GetPixel(dc,x+i,y+j);b=GetPixel(dc,x+i,z+j);
        if(a==0xffffffffUL||a!=b)return 0;
        if(a==RGB(255,255,255))ink=1;
    }
    return ink;
}
static int long_screen_text(HDC dc,HDC mem)
{
    DWORD e,cp,refcp,refnext,memcp;TEXTMETRIC tm;
    int sw,gw,gh,full,start,i,total;
    e=GetTextExtent(dc," ",1);sw=LOWORD(e);
    e=GetTextExtent(dc,"W",1);gw=LOWORD(e);gh=HIWORD(e);
    if(!sw||!gw||!gh||gh>16||!GetTextMetrics(dc,&tm))return 0;
    if(!PatBlt(dc,0,0,48,150,BLACKNESS))return 0;
    SetTextColor(dc,RGB(255,255,255));SetBkColor(dc,RGB(0,0,0));
    SetBkMode(dc,TRANSPARENT);SetTextJustification(dc,0,0);
    for(i=0;i<257;i++)metric_line[i]=' ';
    metric_line[128]='W';full=128*sw+gw;
    SetTextAlign(dc,TA_LEFT|TA_TOP|TA_NOUPDATECP);
    if(!TextOut(dc,4,2,"W",1))return 0;
    SetTextAlign(dc,TA_LEFT|TA_TOP|TA_UPDATECP);MoveTo(dc,4-128*sw,20);
    if(!TextOut(dc,90,90,metric_line,129)||
       !same_text_pixels(dc,4,2,20,gw,gh)||GetCurrentPosition(dc)!=MAKELONG(4+gw,20))return 0;
    if(!PatBlt(dc,0,20,48,gh,BLACKNESS))return 0;
    SetTextAlign(dc,TA_RIGHT|TA_TOP|TA_UPDATECP);MoveTo(dc,4+gw,20);
    if(!TextOut(dc,90,90,metric_line,129)||!same_text_pixels(dc,4,2,20,gw,gh)||
       GetCurrentPosition(dc)!=MAKELONG(4-128*sw,20))return 0;
    cp=GetCurrentPosition(dc);
    SetTextAlign(dc,TA_RIGHT|TA_TOP|TA_NOUPDATECP);
    if(!TextOut(dc,4+gw,38,metric_line,129)||!same_text_pixels(dc,4,2,38,gw,gh))return 0;
    SetTextAlign(dc,TA_CENTER|TA_BASELINE|TA_NOUPDATECP);
    if(!TextOut(dc,4-128*sw+full/2,56+tm.tmAscent,metric_line,129)||
       !same_text_pixels(dc,4,2,56,gw,gh)||GetCurrentPosition(dc)!=cp)return 0;
    /* A space at the end of one chunk and the glyph in the next must both
     * participate in opaque drawing, with bottom alignment preserved. */
    if(!PatBlt(dc,0,73,48,36,WHITENESS))return 0;
    SetBkMode(dc,OPAQUE);SetTextAlign(dc,TA_LEFT|TA_TOP|TA_NOUPDATECP);
    if(!TextOut(dc,4,74," W",2))return 0;
    SetTextAlign(dc,TA_LEFT|TA_BOTTOM|TA_NOUPDATECP);
    if(!TextOut(dc,4-127*sw,92+gh,metric_line,129)||
       !same_text_pixels(dc,4,74,92,sw+gw,gh)||GetCurrentPosition(dc)!=cp)return 0;
    /* Independent short calls establish exact justified rendering, full
     * current position and the rounding state used by a following space. */
    metric_line[128]=' ';metric_line[256]='W';
    SetBkMode(dc,TRANSPARENT);SetTextAlign(dc,TA_LEFT|TA_TOP|TA_UPDATECP);
    for(total=37;total>=-37;total-=74){
        if(!PatBlt(dc,0,110,48,40,BLACKNESS)||!SetTextJustification(dc,total,257))return 0;
        e=GetTextExtent(dc,metric_line,257);start=4-(LOWORD(e)-gw);
        MoveTo(dc,start,112);
        if(!TextOut(dc,0,0,metric_line,128)||!TextOut(dc,0,0,metric_line+128,128)||
           !TextOut(dc,0,0,metric_line+256,1))return 0;
        refcp=GetCurrentPosition(dc);
        if(refcp!=MAKELONG(4+gw,112)||!TextOut(dc,0,0," ",1))return 0;
        refnext=GetCurrentPosition(dc);
        if(!SetTextJustification(dc,total,257))return 0;
        MoveTo(dc,start,130);
        if(!TextOut(dc,0,0,metric_line,257)||!same_text_pixels(dc,4,112,130,gw,gh)||
           GetCurrentPosition(dc)!=MAKELONG(LOWORD(refcp),130)||!TextOut(dc,0,0," ",1)||
           GetCurrentPosition(dc)!=MAKELONG(LOWORD(refnext),130))return 0;
    }
    SetTextJustification(dc,0,0);
    /* Existing memory-DDB long output remains explicitly unsupported. */
    memcp=GetCurrentPosition(mem);
    if(TextOut(mem,0,0,metric_line,257)||GetCurrentPosition(mem)!=memcp)return 0;
    /* No claims of long output under an unsupported non-default transform. */
    cp=GetCurrentPosition(dc);SetViewportOrg(dc,1,0);
    if(TextOut(dc,0,0,metric_line,257)||GetCurrentPosition(dc)!=cp){SetViewportOrg(dc,0,0);return 0;}
    SetViewportOrg(dc,0,0);return 1;
}

/* Pair the real text-align query with ordinary output on two owned DCs. */
static int textalign_state(void)
{
    HDC screen=GetDC(NULL),mem=NULL;
    HBITMAP bitmap=NULL,previous=NULL;
    UINT a=TA_RIGHT|TA_BASELINE|TA_NOUPDATECP,b=TA_CENTER|TA_BOTTOM|TA_NOUPDATECP;
    UINT move=TA_LEFT|TA_TOP|TA_UPDATECP,center=TA_CENTER|TA_TOP|TA_NOUPDATECP;
    DWORD ext,position;
    int sl,ml,result=184;
    if(!screen)return result;
    mem=CreateCompatibleDC(screen);if(!mem)goto done;
    bitmap=CreateCompatibleBitmap(screen,96,40);if(!bitmap)goto done;
    previous=(HBITMAP)SelectObject(mem,bitmap);if(!previous)goto done;
    result=185;
    if(GetTextAlign(screen)||GetTextAlign(mem)||GetTextAlign(NULL))goto done;
    if(SetTextAlign(screen,a)||SetTextAlign(mem,b))goto done;
    if(GetTextAlign(screen)!=a||GetTextAlign(mem)!=b)goto done;
    result=186;
    sl=SaveDC(screen);ml=SaveDC(mem);if(!sl||!ml)goto done;
    if(SetTextAlign(screen,move)!=a||SetTextAlign(mem,TA_RIGHT)!=b)goto done;
    if(GetTextAlign(screen)!=move||GetTextAlign(mem)!=TA_RIGHT)goto done;
    if(!SaveDC(screen)||!SaveDC(mem))goto done;
    if(SetTextAlign(screen,center)!=move||SetTextAlign(mem,move)!=TA_RIGHT)goto done;
    if(GetTextAlign(screen)!=center||GetTextAlign(mem)!=move)goto done;
    if(!RestoreDC(screen,-1)||!RestoreDC(mem,-1))goto done;
    if(GetTextAlign(screen)!=move||GetTextAlign(mem)!=TA_RIGHT)goto done;
    if(!RestoreDC(screen,sl)||!RestoreDC(mem,ml))goto done;
    if(GetTextAlign(screen)!=a||GetTextAlign(mem)!=b)goto done;
    result=187;
    if(SetTextAlign(screen,move)!=a||SetTextAlign(mem,move)!=b)goto done;
    ext=GetTextExtent(screen,"ABC",3);
    if(!LOWORD(ext))goto done;
    MoveTo(screen,20,20);position=GetCurrentPosition(screen);
    if(GetTextAlign(screen)!=move||GetCurrentPosition(screen)!=position||
       position!=MAKELONG(20,20)||!TextOut(screen,100,100,"ABC",3))goto done;
    if(GetTextAlign(screen)!=move||GetCurrentPosition(screen)!=MAKELONG(20+LOWORD(ext),20))goto done;
    result=188;
    ext=GetTextExtent(mem,"ABC",3);
    if(!LOWORD(ext))goto done;
    MoveTo(mem,10,10);position=GetCurrentPosition(mem);
    if(GetTextAlign(mem)!=move||GetCurrentPosition(mem)!=position||
       position!=MAKELONG(10,10)||!TextOut(mem,90,90,"ABC",3))goto done;
    position=MAKELONG(10+LOWORD(ext),10);
    if(GetTextAlign(mem)!=move||GetCurrentPosition(mem)!=position)goto done;
    if(SetTextAlign(mem,center)!=move||!TextOut(mem,40,15,"ABC",3))goto done;
    if(GetTextAlign(mem)!=center||GetCurrentPosition(mem)!=position||
       GetTextAlign(screen)!=move)goto done;
    result=189;
    if(!metric_plain(screen)||!metric_justify(screen))goto done;
    result=190;
    if(!metric_plain(mem)||!metric_justify(mem)||GetCurrentPosition(mem)!=position||
       GetTextAlign(mem)!=center||GetTextAlign(screen)!=move)goto done;
    result=192;
    if(!long_screen_text(screen,mem))goto done;
    result=191;
    /* Preserve Calendar's existing read-only use of a released common DC. */
    if(!ReleaseDC(NULL,screen))goto done;
    {HDC released=screen;screen=NULL;if(!metric_plain(released))goto done;}
    result=0;
done:
    if(mem&&previous)SelectObject(mem,previous);
    if(mem)DeleteDC(mem);
    if(bitmap)DeleteObject(bitmap);
    if(screen)ReleaseDC(NULL,screen);return result;
}

/* DrawText's mnemonic prefix is not a printable glyph. Compare the
 * formatted label to independent plain TextOut and a one-cell underline. */
static int prefix_pixels(HDC dc,int x,int ref,int y,int w,int h,int pre,int mw,int row)
{
    int i,j,ink=0;COLORREF a,b;
    for(j=0;j<h;j++)for(i=0;i<w;i++){
        a=GetPixel(dc,x+i,ref+j);b=GetPixel(dc,x+i,y+j);
        if(a==0xffffffffUL||b==0xffffffffUL)return 0;
        if(j==row&&i>=pre&&i<pre+mw)a=RGB(255,255,255);
        if(a!=b)return 0;
        if(b==RGB(255,255,255))ink=1;
    }
    return ink;
}
static int drawprefix_state(void)
{
    static const char plain[]="AB&C",prefix[]="A&B&&C",escaped[]="AB&&C";
    HDC dc=GetDC(NULL);RECT r;DWORD e,cp;TEXTMETRIC tm;
    int w,h,pre,mw,rc=199;
    if(!dc)return rc;
    e=GetTextExtent(dc,plain,4);w=LOWORD(e);h=HIWORD(e);
    pre=LOWORD(GetTextExtent(dc,"A",1));mw=LOWORD(GetTextExtent(dc,"B",1));
    if(!w||!h||h>16||!pre||!mw||!GetTextMetrics(dc,&tm)||tm.tmAscent+1>=h)goto done;
    rc=193;
    SetRect(&r,4,4,100,20);
    if(DrawText(dc,prefix,6,&r,DT_SINGLELINE|DT_CALCRECT)!=h||
       r.left!=4||r.top!=4||r.right!=4+w||r.bottom!=4+h)goto done;
    rc=194;
    SetRect(&r,4,4,100,20);
    if(DrawText(dc,escaped,-1,&r,DT_SINGLELINE|DT_CALCRECT)!=h||r.right!=4+w)goto done;
    SetRect(&r,4,4,100,20);
    if(DrawText(dc,prefix,6,&r,DT_SINGLELINE|DT_CALCRECT|DT_NOPREFIX)!=h||
       r.right!=4+LOWORD(GetTextExtent(dc,prefix,6)))goto done;
    rc=195;
    if(!PatBlt(dc,0,0,120,152,BLACKNESS))goto done;
    SetTextColor(dc,RGB(255,255,255));SetBkColor(dc,RGB(0,0,0));
    SetBkMode(dc,OPAQUE);SetTextAlign(dc,TA_LEFT|TA_TOP|TA_NOUPDATECP);
    if(!TextOut(dc,4,4,plain,4)||!TextOut(dc,4,104,prefix,6))goto done;
    SetTextAlign(dc,TA_RIGHT|TA_UPDATECP);MoveTo(dc,17,19);cp=GetCurrentPosition(dc);
    SetRect(&r,4,24,100,40);
    if(DrawText(dc,prefix,6,&r,DT_SINGLELINE|DT_NOCLIP)!=h||
       !prefix_pixels(dc,4,4,24,w,h,pre,mw,tm.tmAscent+1))goto done;
    rc=196;
    SetRect(&r,0,44,4+w,60);
    if(DrawText(dc,prefix,-1,&r,DT_SINGLELINE|DT_RIGHT|DT_NOCLIP)!=h||
       !prefix_pixels(dc,4,4,44,w,h,pre,mw,tm.tmAscent+1))goto done;
    SetRect(&r,0,64,8+w,80);
    if(DrawText(dc,prefix,6,&r,DT_SINGLELINE|DT_CENTER|DT_NOCLIP)!=h||
       !prefix_pixels(dc,4,4,64,w,h,pre,mw,tm.tmAscent+1))goto done;
    rc=197;
    SetRect(&r,4,84,100,100);
    if(DrawText(dc,escaped,5,&r,DT_SINGLELINE|DT_NOCLIP)!=h||
       !prefix_pixels(dc,4,4,84,w,h,0,0,-1))goto done;
    SetRect(&r,4,124,100,140);
    if(DrawText(dc,prefix,6,&r,DT_SINGLELINE|DT_NOCLIP|DT_NOPREFIX)!=h||
       !prefix_pixels(dc,4,104,124,LOWORD(GetTextExtent(dc,prefix,6)),h,0,0,-1)||
       GetCurrentPosition(dc)!=cp||GetTextAlign(dc)!=(TA_RIGHT|TA_UPDATECP))goto done;
    rc=198;
    SetRect(&r,4,144,100,160);
    if(DrawText(dc,"A&",2,&r,DT_SINGLELINE|DT_NOCLIP)||
       DrawText(dc,"&A&B",4,&r,DT_SINGLELINE|DT_NOCLIP)||
       DrawText(dc,"A&\t",3,&r,DT_SINGLELINE|DT_NOCLIP)||
       DrawText(dc,prefix,6,&r,DT_SINGLELINE)||GetCurrentPosition(dc)!=cp||
       GetPixel(dc,4,144)!=RGB(0,0,0))goto done;
    rc=0;
done:
    ReleaseDC(NULL,dc);return rc;
}

/* InvertRect takes logical coordinates; inspect physical pixels only
 * after restoring the untransformed display DC. */
static void invert_identity(HDC dc)
{
    SetMapMode(dc,MM_TEXT);SetWindowOrg(dc,0,0);SetViewportOrg(dc,0,0);
}
static int invert_pixel(HDC dc,int x,int y,int l,int t,int r,int b)
{
    COLORREF expected=x>=l&&x<r&&y>=t&&y<b?RGB(255,255,255):RGB(0,0,0);
    return GetPixel(dc,x,y)==expected;
}
static int invert_area(HDC dc,int l,int t,int r,int b)
{
    int x,y;
    for(y=0;y<30;y+=3)for(x=0;x<36;x+=3)
        if(!invert_pixel(dc,x,y,l,t,r,b))return 0;
    for(y=t-1;y<=b;y++)for(x=l-1;x<=r;x++)
        if(x>=0&&y>=0&&!invert_pixel(dc,x,y,l,t,r,b))return 0;
    return 1;
}
static int invert_mapping_state(void)
{
    HDC dc=GetDC(NULL);RECT r;POINT p[2];DWORD cp;int result=200;
    if(!dc)return result;
    if(!PatBlt(dc,0,0,40,32,BLACKNESS))goto done;
    SetRect(&r,2,3,8,9);SetWindowOrg(dc,1,2);SetViewportOrg(dc,10,14);
    p[0].x=r.left;p[0].y=r.top;p[1].x=r.right;p[1].y=r.bottom;
    LPtoDP(dc,p,2);
    if(p[0].x!=11||p[0].y!=15||p[1].x!=17||p[1].y!=21)goto done;
    MoveTo(dc,7,8);cp=GetCurrentPosition(dc);
    result=201;InvertRect(dc,&r);
    if(r.left!=2||r.top!=3||r.right!=8||r.bottom!=9||GetCurrentPosition(dc)!=cp)goto done;
    invert_identity(dc);
    if(!invert_area(dc,11,15,17,21))goto done;
    result=202;SetWindowOrg(dc,1,2);SetViewportOrg(dc,10,14);InvertRect(dc,&r);
    invert_identity(dc);if(!invert_area(dc,0,0,0,0))goto done;
    /* Mirrored X and positive Y scale: independently verify the mapped
     * corners and the exclusive physical rectangle. */
    result=203;SetRect(&r,2,2,6,4);SetMapMode(dc,MM_ANISOTROPIC);
    SetWindowExt(dc,2,2);SetViewportExt(dc,-4,6);SetViewportOrg(dc,30,3);
    p[0].x=2;p[0].y=2;p[1].x=6;p[1].y=4;LPtoDP(dc,p,2);
    if(p[0].x!=26||p[0].y!=9||p[1].x!=18||p[1].y!=15)goto done;
    InvertRect(dc,&r);invert_identity(dc);
    if(!invert_area(dc,18,9,26,15))goto done;
    result=204;SetMapMode(dc,MM_ANISOTROPIC);SetWindowExt(dc,2,2);
    SetViewportExt(dc,-4,6);SetViewportOrg(dc,30,3);InvertRect(dc,&r);
    SetRect(&r,6,4,2,2);InvertRect(dc,&r);invert_identity(dc);
    if(!invert_area(dc,0,0,0,0))goto done;
    /* Translate across the physical screen origin; clipping is applied
     * after mapping and the second inversion restores the exact area. */
    result=205;SetRect(&r,-3,-2,5,4);SetViewportOrg(dc,-2,-1);InvertRect(dc,&r);
    invert_identity(dc);if(!invert_area(dc,0,0,3,3))goto done;
    SetViewportOrg(dc,-2,-1);InvertRect(dc,&r);invert_identity(dc);
    if(!invert_area(dc,0,0,0,0))goto done;
    /* A transformed endpoint outside signed device coordinates must
     * leave all visible pixels alone. Win3 InvertRect has a void ABI. */
    result=206;SetRect(&r,5,5,30,8);SetViewportOrg(dc,32760,0);
    InvertRect(dc,&r);invert_identity(dc);
    if(!invert_area(dc,0,0,0,0)||GetCurrentPosition(dc)!=cp)goto done;
    result=0;
done:
    invert_identity(dc);ReleaseDC(NULL,dc);return result;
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
    stress_click=*line=='R';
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
    if (*line=='M') return message_state(instance);
    if (*line=='T') return idle_timer_state(instance);
    if (*line=='G') return global_capacity();
    if (*line=='K') return raw_keyboard_state(instance);
    if (*line=='H') return reserved_heap();
    if (*line=='E') return multiline_state(instance);
    if (*line=='P') return display_escape_state();
    if (*line=='F') return dialog_control_state(instance);
    if (*line=='Y') return keyboard_module_state();
    if (*line=='U') return update_rect_state(instance);
    if (*line=='V') return rectvisible_state();
    if (*line=='B') return brushorigin_state();
    if (*line=='N') return menu_mutation_state(instance);
    if (*line=='D') return muldiv_state();
    if (*line=='L') return textalign_state();
    if (*line=='J') return drawprefix_state();
    if (*line=='I') return invert_mapping_state();
    if (*line=='A') {
        int i;
        for(i=0;i<256;i++)if(IsTwoByteCharPrefix((BYTE)i))return 118;
        return popup_state(instance);
    }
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
        UINT timer=SetTimer(parent,1,stress_click?20000UL:6000UL,NULL);
        if (!timer) result=22;
        else {
            while (GetMessage(&msg,NULL,0,0)) {
                if (msg.message>=WM_MOUSEMOVE && msg.message<=WM_MBUTTONDBLCLK &&
                    ((DWORD)GetMessageTime()!=msg.time || GetMessagePos()!=MAKELONG(msg.pt.x,msg.pt.y))) {
                    result=50;
                    break;
                }
                DispatchMessage(&msg);
            }
            if (!result) result=msg.wParam;
            KillTimer(parent,timer);
        }
    }
    DestroyWindow(parent);
    return result;
}
