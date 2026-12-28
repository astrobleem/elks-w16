/* Original Win16 ordinary-application fixture for memory WMF lifecycle. */
#include <windows.h>
#define WHITE RGB(255,255,255)
#define BLACK RGB(0,0,0)
#define TAG 0x1da5274aL
static HMETAFILE meta;
static int calls,creates,err,abort_early,show,seen;

int CALLBACK __export enumerate(HDC dc,HANDLETABLE FAR *table,METARECORD FAR *record,int n,LPARAM data)
{
    int slot=-1,i;
    if(data!=TAG||n!=2||record->rdSize<3||record->rdSize>8||!table)err=1;
    for(i=0;i<n;i++)if(!table->objectHandle[i]&&slot<0)slot=i;
    ++calls;
    if(abort_early)return 0;
    if(calls==1&&DeleteMetaFile(meta))err=2; /* enumeration source owned until return */
    PlayMetaFileRecord(dc,table,record,n);
    if(record->rdFunction==META_CREATEPENINDIRECT||record->rdFunction==META_CREATEBRUSHINDIRECT){
        ++creates;if(slot<0||!table->objectHandle[slot])err=3;
    }
    return 1;
}
/* External, ordinary memory WMF: create, select, draw, restore, delete.
 * A nested enumeration deliberately skips every record. */
static HMETAFILE external;
static int nested_count,external_count,deleted,edit_record,ext_err;
static const WORD small_wmf[]={
    1,9,0x300,42,0,1,8,0,0,
    8,0,0x02fa,0,1,0,0,0,
    4,0,0x012d,0,
    5,0,0x0214,5,3,
    5,0,0x0213,5,12,
    4,0,0x012d,0x8007,
    4,0,0x01f0,0,
    3,0,0
};
int CALLBACK __export skip(HDC dc,HANDLETABLE FAR *table,METARECORD FAR *record,int n,LPARAM data)
{
    (void)dc;(void)record;
    if(data!=TAG||n!=1||table->objectHandle[0])ext_err=1;
    ++nested_count;return 1;
}
int CALLBACK __export ext_enum(HDC dc,HANDLETABLE FAR *table,METARECORD FAR *record,int n,LPARAM data)
{
    if(++external_count==1&&(!EnumMetaFile(dc,external,skip,TAG)||nested_count!=7))ext_err=2;
    if(data!=TAG||n!=1)ext_err=3;
    if(edit_record&&record->rdFunction==META_LINETO)record->rdParm[0]++;
    PlayMetaFileRecord(dc,table,record,n);
    if(record->rdFunction==META_CREATEPENINDIRECT&&!table->objectHandle[0])ext_err=4;
    if(record->rdFunction==META_DELETEOBJECT){if(table->objectHandle[0])ext_err=5;else ++deleted;}
    return 1;
}
static int external_test(HDC d)
{
    WORD FAR *ptr;unsigned i;int x;
    external=(HMETAFILE)GlobalAlloc(GMEM_MOVEABLE,sizeof(small_wmf));
    if(!external||!(ptr=(WORD FAR*)GlobalLock((HGLOBAL)external)))return 0;
    for(i=0;i<sizeof(small_wmf)/sizeof(WORD);i++)ptr[i]=small_wmf[i];
    GlobalUnlock((HGLOBAL)external);
    if(!PatBlt(d,0,0,42,32,WHITENESS))return 0;
    nested_count=external_count=deleted=ext_err=0;edit_record=1;
    if(EnumMetaFile(d,external,ext_enum,TAG)||external_count!=4||nested_count!=7||
       ext_err||deleted||GetPixel(d,5,5)!=WHITE)return 0;
    nested_count=external_count=deleted=ext_err=0;edit_record=0;
    if(!EnumMetaFile(d,external,ext_enum,TAG)||external_count!=7||nested_count!=7||
       ext_err||deleted!=1)return 0;
    for(x=2;x<14;x++)if(GetPixel(d,x,5)!=(x>=3&&x<12?BLACK:WHITE))return 0;
    return DeleteMetaFile(external)&&!DeleteMetaFile(external);
}
static int compare(HDC a,HDC b)
{
    int x,y;
    DWORD want;
    for(y=0;y<32;y++)for(x=0;x<42;x++){
        want=GetPixel(a,x,y);
        if(want!=GetPixel(b,x,y)||(want!=WHITE&&want!=BLACK))return 0;
    }
    return GetPixel(a,10,10)==BLACK&&GetPixel(a,25,6)==BLACK&&GetPixel(a,40,30)==WHITE;
}
LRESULT CALLBACK __export proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT p;
    HDC d;
    (void)lp;
    if(msg==WM_PAINT){
        d=BeginPaint(w,&p);if(!d){seen=-1;return 0;}
        PatBlt(d,0,0,138,42,WHITENESS);
        SetViewportOrg(d,2,5);if(!PlayMetaFile(d,meta))seen=-1;
        SetViewportOrg(d,62,5);calls=creates=err=0;
        if(!EnumMetaFile(d,meta,enumerate,TAG)||err||creates!=2)seen=-1;
        SetViewportOrg(d,0,0);
        EndPaint(w,&p);if(!seen)seen=1;return 0;
    }
    if(msg==WM_TIMER|| (msg==WM_KEYDOWN&&wp==VK_ESCAPE)){DestroyWindow(w);return 0;}
    if(msg==WM_DESTROY){PostQuitMessage(seen!=1?70:0);return 0;}
    return DefWindowProc(w,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int cmd)
{
    HDC m,a,b,scr;HPEN pen;HBRUSH brush;HBITMAP ba,bb,oa,ob;HGLOBAL junk;
    HDC limit[4];int i,rc=0;
    WNDCLASS wc;HWND w;MSG msg;
    (void)prev;(void)cmd;
    show=args&&*args=='s';
    if(CreateMetaFile("PROBE.WMF")||DeleteMetaFile(0))return 21;
    for(i=0;i<4;i++)if(!(limit[i]=CreateMetaFile(NULL)))return 22;
    if(CreateMetaFile(NULL))return 23;
    for(i=0;i<4;i++){meta=CloseMetaFile(limit[i]);if(!meta||!DeleteMetaFile(meta)||CloseMetaFile(limit[i]))return 24;}
    m=CreateMetaFile(NULL);if(!m)return 25;
    pen=CreatePen(PS_SOLID,1,BLACK);brush=CreateSolidBrush(BLACK);
    if(!pen||!brush||SelectObject(m,pen)!=GetStockObject(BLACK_PEN)||
       SelectObject(m,brush)!=GetStockObject(WHITE_BRUSH))return 26;
    if(DeleteObject(pen)||DeleteObject(brush)||!SetBkMode(m,TRANSPARENT)||
       SetTextColor(m,BLACK)!=BLACK||SetBkColor(m,WHITE)!=WHITE||
       !SetROP2(m,R2_COPYPEN))return 27;
    if(!Rectangle(m,4,4,17,17)||!Ellipse(m,20,2,31,12))return 28;
    if(MoveTo(m,4,22)!=0L||!LineTo(m,36,22)||(DWORD)GetCurrentPosition(m)!=((22L<<16)|36))return 29;
    /* More valid records force actual global storage growth. */
    for(i=0;i<20;i++)if(!SetROP2(m,R2_COPYPEN))return 30;
    meta=CloseMetaFile(m);if(!meta||CloseMetaFile(m)||!DeleteObject(pen)||!DeleteObject(brush))return 31;
    junk=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,32);
    if(!junk||DeleteMetaFile((HMETAFILE)junk)||GlobalFree(junk))return 32;
    scr=GetDC(0);a=CreateCompatibleDC(scr);b=CreateCompatibleDC(scr);
    ba=CreateCompatibleBitmap(scr,42,32);bb=CreateCompatibleBitmap(scr,42,32);
    if(!scr||!a||!b||!ba||!bb)return 33;
    oa=SelectObject(a,ba);ob=SelectObject(b,bb);if(!oa||!ob)return 34;
    if(!PatBlt(a,0,0,42,32,WHITENESS)||!PatBlt(b,0,0,42,32,WHITENESS)||!PlayMetaFile(a,meta))return 35;
    calls=creates=err=0;abort_early=1;
    if(EnumMetaFile(b,meta,enumerate,TAG)||calls!=1||creates||err||GetPixel(b,10,10)!=WHITE)return 36;
    abort_early=0;calls=creates=err=0;
    if(!EnumMetaFile(b,meta,enumerate,TAG)||calls!=33||creates!=2||err)return 37;
    if(!compare(a,b))return 38;
    if(!external_test(b))return 43;
    SelectObject(a,oa);SelectObject(b,ob);
    if(!DeleteObject(ba)||!DeleteObject(bb)||!DeleteDC(a)||!DeleteDC(b))return 39;
    ReleaseDC(0,scr);
    if(show){
        wc.style=0;wc.lpfnWndProc=proc;wc.cbClsExtra=wc.cbWndExtra=0;
        wc.hInstance=inst;wc.hIcon=0;wc.hCursor=LoadCursor(0,IDC_ARROW);
        wc.hbrBackground=GetStockObject(WHITE_BRUSH);wc.lpszMenuName=0;wc.lpszClassName="MetaWitness";
        if(!RegisterClass(&wc))return 40;
        w=CreateWindow("MetaWitness","Memory WMF",WS_OVERLAPPEDWINDOW,20,20,180,100,0,0,inst,0);
        if(!w)return 41;
        ShowWindow(w,SW_SHOW);UpdateWindow(w);SetFocus(w);
        while(GetMessage(&msg,0,0,0)){TranslateMessage(&msg);DispatchMessage(&msg);}
        rc=msg.wParam;
    }
    if(!DeleteMetaFile(meta)||DeleteMetaFile(meta))return 42;
    return rc;
}
