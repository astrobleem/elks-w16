/* Original Win16 document-bank witness. Nested EDIT notification, LineDDA
 * callback and bitmap read must survive three live independent native banks. */
#include <windows.h>
#include <string.h>
static HBITMAP image;
static FARPROC lineproc;
static int events,points,bad;
static BYTE raw[4]={0x80,0,0x40,0},got[4];
static const char initial[]="Alpha\r\nBeta";
static char text[80];
static const char klass[]="DocWitness";

void CALLBACK __export line_point(int x,int y,LPARAM value)
{
    if(x!=points+1||y!=2||value!=0x12345678L)bad=1;
    if(GetBitmapBits(image,4,got)!=4L||memcmp(raw,got,4))bad=2;
    ++points;
}
LRESULT CALLBACK __export wnd(HWND h,UINT msg,WPARAM w,LPARAM l)
{
    if(msg==WM_COMMAND&&HIWORD(l)==EN_CHANGE){
        ++events;points=0;
        LineDDA(1,2,6,2,(LINEDDAPROC)lineproc,0x12345678L);
        if(points!=5)bad=3;
        return 0;
    }
    return DefWindowProc(h,msg,w,l);
}
static int edit_is(HWND e,const char *s)
{
    int n=strlen(s);memset(text,0,sizeof(text));
    return SendMessage(e,WM_GETTEXT,sizeof(text),(LPARAM)(LPSTR)text)==n&&
           SendMessage(e,WM_GETTEXTLENGTH,0,0)==n&&!strcmp(text,s);
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int show)
{
    WNDCLASS wc;HWND h=0,e=0;HDC dc=0;RECT r;DWORD extent;int rc=1;
    char mode;HFILE hf;
    (void)prev;(void)show;
    while(args&&*args==' ')args++;mode=args?*args:0;
    memset(&wc,0,sizeof(wc));wc.lpfnWndProc=wnd;wc.hInstance=inst;wc.lpszClassName=klass;
    if(!RegisterClass(&wc))return 1;
    h=CreateWindow(klass,"Document",WS_OVERLAPPEDWINDOW,4,4,220,140,0,0,inst,0);
    if(!h)return 2;
    ShowWindow(h,SW_SHOW);
    image=CreateBitmap(8,2,1,1,raw);
    lineproc=MakeProcInstance((FARPROC)line_point,inst);
    if(!image||!lineproc){rc=3;goto done;}
    e=CreateWindow("EDIT",initial,WS_CHILD|WS_VISIBLE|WS_BORDER|ES_MULTILINE,
                   3,3,150,80,h,(HMENU)5,inst,0);
    if(mode=='x'){
        rc=4;
        if(e||!IsWindow(h)||GetProfileInt("DOCQA","none",77)!=77)goto done;
        memset(text,0xa5,sizeof(text));
        rc=5;
        if(GetProfileString("DOCQA","none","fallback",text,sizeof(text))!=8||
           strcmp(text,"fallback"))goto done;
        rc=6;
        hf=_lopen("C:\\DOCQA.TMP",OF_READ);
        if(hf!=HFILE_ERROR||_llseek((HFILE)5,0,0)!=-1L)goto done;
        events=points=bad=0;
        LineDDA(1,2,6,2,(LINEDDAPROC)lineproc,0x12345678L);
        if(points!=5||bad)goto done;
        rc=0;goto done;
    }
    rc=7;
    if(!e||!edit_is(e,initial)||SendMessage(e,EM_GETLINECOUNT,0,0)!=2)goto done;
    rc=8;
    SendMessage(e,EM_SETSEL,0,MAKELONG(1,4));
    SendMessage(e,WM_CHAR,'X',0);
    if(!edit_is(e,"AXa\r\nBeta")||!events||bad||points!=5)goto done;
    rc=9;
    if(!SendMessage(e,EM_CANUNDO,0,0)||!SendMessage(e,WM_UNDO,0,0)||
       !edit_is(e,initial)||bad)goto done;
    rc=10;
    if(!WriteProfileString("DOCQA","num","42")||GetProfileInt("DOCQA","num",77)!=42||
       !WriteProfileString("DOCQA","word","forty")||
       GetProfileString("DOCQA","word","fallback",text,sizeof(text))!=5||strcmp(text,"forty"))goto done;
    rc=11;
    if(!WriteProfileString("DOCQA",NULL,NULL)||GetProfileInt("DOCQA","num",77)!=77)goto done;
    rc=12;
    strcpy(text,"abc");if(AnsiUpper(text)!=(LPSTR)text||strcmp(text,"ABC")||
       AnsiLower(text)!=(LPSTR)text||strcmp(text,"abc"))goto done;
    dc=GetDC(h);if(!dc)goto done;
    rc=13;
    r.left=4;r.top=5;r.right=100;r.bottom=100;
    extent=GetTextExtent(dc,"abc",3);
    if(!DrawText(dc,"abc",3,&r,DT_SINGLELINE|DT_CALCRECT|DT_NOPREFIX)||
       r.right-4!=LOWORD(extent)||r.bottom-5!=HIWORD(extent))goto done;
    rc=14;
    extent=GetTabbedTextExtent(dc,"a\tb",3,0,NULL);
    if(!extent||TabbedTextOut(dc,4,100,"a\tb",3,0,NULL,4)!=extent)goto done;
    rc=0;
done:
    if(dc)ReleaseDC(h,dc);
    if(e)DestroyWindow(e);
    if(h)DestroyWindow(h);
    if(lineproc)FreeProcInstance(lineproc);
    if(image)DeleteObject(image);
    return rc;
}
