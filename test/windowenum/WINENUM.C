#include <windows.h>

typedef struct {
    HWND a,b,p,first,second,grand;
    unsigned n,halt,mutate;
    HWND replacement;
    HINSTANCE inst;
    LPCSTR klass,title;
    char seen[8];
} ENUMSTATE;

static BOOL CALLBACK record(HWND w,LPARAM param)
{
    ENUMSTATE FAR *s=(ENUMSTATE FAR *)param;
    char ch=0;
    if(w==s->a)ch='A';
    if(w==s->b)ch='B';
    if(w==s->p)ch='P';
    if(w==s->first)ch='1';
    if(w==s->second)ch='2';
    if(w==s->grand)ch='G';
    if(s->replacement&&w==s->replacement)ch='R';
    if(ch&&s->n<sizeof(s->seen)-1){
        s->seen[s->n++]=ch;
        s->seen[s->n]=0;
    }
    if(s->mutate&&ch=='2'){
        DestroyWindow(s->grand);
        s->replacement=CreateWindow(s->klass,s->title,WS_CHILD,0,0,20,20,
                            s->first,(HMENU)5,s->inst,0);
    }
    return !ch||!s->halt;
}

static void reset(ENUMSTATE *s,UINT stop,UINT mutate)
{
    s->n=0;s->seen[0]=0;s->halt=stop;s->mutate=mutate;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prior,LPSTR cmd,int show)
{
    WNDCLASS wc;
    ENUMSTATE s;
    FARPROC proc;
    LPARAM ctx=(LPARAM)(ENUMSTATE FAR *)&s;
    int rc=0;
    (void)prior;(void)cmd;(void)show;
    wc.style=wc.cbClsExtra=wc.cbWndExtra=0;wc.lpfnWndProc=DefWindowProc;wc.hInstance=h;
    wc.hIcon=0;wc.hCursor=0;wc.hbrBackground=0;wc.lpszMenuName=0;wc.lpszClassName="W16Enum";
    if(!RegisterClass(&wc))return 1;
    s.a=CreateWindow("W16Enum","A",WS_OVERLAPPEDWINDOW,0,0,90,90,0,0,h,0);
    s.b=CreateWindow("W16Enum","B",WS_OVERLAPPEDWINDOW,0,0,90,90,0,0,h,0);
    s.p=CreateWindow("W16Enum","P",WS_POPUP,0,0,40,40,s.a,0,h,0);
    s.first=CreateWindow("W16Enum","1",WS_CHILD,0,0,30,30,s.a,(HMENU)1,h,0);
    s.second=CreateWindow("W16Enum","2",WS_CHILD,0,0,30,30,s.a,(HMENU)2,h,0);
    s.grand=CreateWindow("W16Enum","G",WS_CHILD,0,0,20,20,s.first,(HMENU)3,h,0);
    s.replacement=0;s.inst=h;s.klass="W16Enum";s.title="R";
    if(!s.a||!s.b||!s.p||!s.first||!s.second||!s.grand)return 2;
    proc=MakeProcInstance((FARPROC)record,h);
    if(!proc)return 3;
    reset(&s,0,0);
    if(!EnumWindows((WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"PBA"))rc=4;
    reset(&s,1,0);
    if(!rc&&(EnumWindows((WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"P")))rc=5;
    reset(&s,0,0);
    if(!rc&&(!EnumChildWindows(s.a,(WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"1G2")))rc=6;
    reset(&s,1,0);
    if(!rc&&(EnumChildWindows(s.a,(WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"1")))rc=7;
    reset(&s,0,0);
    if(!rc&&(EnumChildWindows(s.b,(WNDENUMPROC)proc,ctx)||s.n))rc=8;
    if(!rc&&(GetTopWindow(s.a)!=s.first||GetTopWindow(s.first)!=s.grand||
             GetTopWindow(s.b)||GetTopWindow(0)!=GetTopWindow(GetDesktopWindow())))rc=12;
    if(!rc&&(GetNextWindow(s.first,GW_HWNDNEXT)!=s.second||
             GetNextWindow(s.second,GW_HWNDPREV)!=s.first||
             GetNextWindow(s.second,GW_HWNDFIRST)!=s.first||
             GetNextWindow(s.first,GW_HWNDLAST)!=s.second||
             GetNextWindow(s.first,GW_CHILD)!=s.grand||
             GetNextWindow(s.p,GW_OWNER)!=s.a||
             GetNextWindow(s.first,99)))rc=13;
    BringWindowToTop(s.second);
    if(!rc&&GetTopWindow(s.a)!=s.second)rc=14;
    reset(&s,0,0);
    if(!rc&&(!EnumChildWindows(s.a,(WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"21G")))rc=9;
    reset(&s,0,1);
    if(!rc&&(!EnumChildWindows(s.a,(WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"21")||!s.replacement))rc=10;
    reset(&s,0,0);
    if(!rc&&(!EnumChildWindows(s.a,(WNDENUMPROC)proc,ctx)||lstrcmp(s.seen,"21R")))rc=11;
    FreeProcInstance(proc);DestroyWindow(s.p);DestroyWindow(s.a);DestroyWindow(s.b);
#ifdef STOCK_REFERENCE
    {
        HFILE f=_lcreat("C:\\WINENUM.TXT",0);
        char result[8];
        wsprintf(result,"%d\r\n",rc);
        if(f!=HFILE_ERROR){_lwrite(f,result,lstrlen(result));_lclose(f);}
        ExitWindows(0,0);
    }
#endif
    return rc;
}
