/* Original Win16 memory-metafile fixture: same handler in resident and cold
 * builds, nested guest callbacks, exact drawing, refusal, and handle cleanup. */
#include <windows.h>

#define RED RGB(255,0,0)
#define BLACK RGB(0,0,0)
#define MSG_OUTER (WM_USER+1)
#define MSG_INNER (WM_USER+2)
#define MAGIC 0x13579bdfL
static HGLOBAL valid,invalid;
static volatile WORD inner_calls,outer_calls;
static volatile int error_code;
static int expect_unavailable;

/* Memory WMF, 42 words. Red pen, horizontal line (3,5) to (12,5),
 * restore stock pen and delete the temporary object before EOF. */
static const WORD wmf[]={
 1,9,0x300,42,0,1,8,0,0,
 8,0,0x02fa,0,1,0,0x00ff,0,
 4,0,0x012d,0,
 5,0,0x0214,5,3,
 5,0,0x0213,5,12,
 4,0,0x012d,0x8007,
 4,0,0x01f0,0,
 3,0,0
};

static HGLOBAL alloc_meta(int bad)
{
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,(DWORD)sizeof(wmf));
    WORD FAR *p;
    unsigned i;
    if(!h)return 0;
    p=(WORD FAR *)GlobalLock(h);
    if(!p){GlobalFree(h);return 0;}
    for(i=0;i<sizeof(wmf)/sizeof(wmf[0]);i++)p[i]=wmf[i];
    /* Unknown final record: must reject the complete stream before drawing. */
    if(bad)p[sizeof(wmf)/sizeof(wmf[0])-1]=0x0626;
    GlobalUnlock(h);return h;
}

LRESULT CALLBACK __export wnd_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    HDC d;
    int x;
    (void)w;(void)l;
    if(msg==MSG_OUTER){
        ++outer_calls;
        /* Guest callback -> native SendMessage -> nested guest callback ->
         * ordinary API thunk -> real handler -> nested return -> outer return. */
        return SendMessage(hwnd,MSG_INNER,0,0)==MAGIC ? MAGIC : 0;
    }
    if(msg==WM_KEYDOWN&&w==VK_ESCAPE){PostQuitMessage(0);return 0;}
    if(msg!=MSG_INNER)return DefWindowProc(hwnd,msg,w,l);
    ++inner_calls;
    d=GetDC(hwnd);
    if(!d){error_code=3;return 0;}
    if(!PatBlt(d,0,0,24,12,BLACKNESS)){error_code=4;goto done;}
    SetROP2(d,R2_COPYPEN);
    if(PlayMetaFile(d,(HMETAFILE)invalid)){error_code=5;goto done;}
    for(x=2;x<14;x++)if(GetPixel(d,x,5)!=BLACK){error_code=6;goto done;}
    if(expect_unavailable){
        if(PlayMetaFile(d,(HMETAFILE)valid)){error_code=7;goto done;}
        for(x=2;x<14;x++)if(GetPixel(d,x,5)!=BLACK){error_code=8;goto done;}
    }else{
        if(!PlayMetaFile(d,(HMETAFILE)valid)){error_code=9;goto done;}
        for(x=2;x<14;x++)if(GetPixel(d,x,5)!=(x>=3&&x<12?RED:BLACK)){error_code=10;goto done;}
        if(GetPixel(d,5,4)!=BLACK||GetPixel(d,5,6)!=BLACK){error_code=11;goto done;}
    }
    ReleaseDC(hwnd,d);return MAGIC;
done:ReleaseDC(hwnd,d);return 0;
}

int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR args,int show)
{
    WNDCLASS wc;HWND w=0;int rc=1,pressure;
    HGLOBAL hog[24];unsigned nhog=0,i;
    HGLOBAL h;
    const DWORD sizes[]={32768UL,8192UL,2048UL};
    (void)previous;(void)show;
    while(args&&*args==' ')args++;
    pressure=args&&args[0]=='m';
    expect_unavailable=args&&(args[0]=='b'||pressure);
    valid=alloc_meta(0);invalid=alloc_meta(1);
    if(!valid||!invalid)goto done;
    wc.style=0;wc.lpfnWndProc=wnd_proc;wc.cbClsExtra=wc.cbWndExtra=0;
    wc.hInstance=instance;wc.hIcon=0;wc.hCursor=0;wc.hbrBackground=0;
    wc.lpszMenuName=0;wc.lpszClassName="ColdMeta";
    rc=2;if(!RegisterClass(&wc))goto done;
    w=CreateWindow("ColdMeta","Native metafile",WS_OVERLAPPED,16,16,120,60,0,0,instance,0);
    if(!w)goto done;
    ShowWindow(w,SW_SHOW);UpdateWindow(w);
    if(pressure){
        /* Bounded task-owned allocations until even 2 KiB no longer fits.
         * The private overlay needs 2,152 bytes. Free them before retry. */
        for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++){
            while((h=GlobalAlloc(GMEM_FIXED,sizes[i]))!=0){
                if(nhog==sizeof(hog)/sizeof(hog[0])){GlobalFree(h);rc=17;goto done;}
                hog[nhog++]=h;
            }
        }
    }
    rc=12;
    if(SendMessage(w,MSG_OUTER,0,0)!=MAGIC||SendMessage(w,MSG_OUTER,0,0)!=MAGIC){rc=error_code?error_code:12;goto done;}
    if(outer_calls!=2||inner_calls!=2){rc=13;goto done;}
    if(pressure){
        while(nhog)if(GlobalFree(hog[--nhog])){rc=18;goto done;}
        expect_unavailable=0;
        if(SendMessage(w,MSG_OUTER,0,0)!=MAGIC||SendMessage(w,MSG_OUTER,0,0)!=MAGIC){rc=error_code?error_code:19;goto done;}
        if(outer_calls!=4||inner_calls!=4){rc=19;goto done;}
    }
    /* Forked W16 child starts from its pristine task image while the parent
     * still owns its loaded native bank. It must acquire its own bank. */
    if(args&&args[0]=='p'&&WinExec("OVLTEST.EXE c",SW_SHOW)<32){rc=16;goto done;}
    /* Optional screen witness holds final drawing for Escape; automated API
     * fixture ordinarily returns immediately. */
    if(args&&args[0]=='s'){
        MSG msg;
        SetFocus(w);
        while(GetMessage(&msg,0,0,0)){
            if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE)break;
            TranslateMessage(&msg);DispatchMessage(&msg);
        }
    }
    rc=0;
done:
    while(nhog)if(GlobalFree(hog[--nhog]))rc=18;
    if(w)DestroyWindow(w);
    if(valid&&GlobalFree(valid))rc=14;
    if(invalid&&GlobalFree(invalid))rc=15;
    return rc;
}
