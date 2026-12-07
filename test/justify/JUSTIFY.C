#include <windows.h>

static int extent(HDC dc,LPCSTR s)
{ return (int)LOWORD(GetTextExtent(dc,s,lstrlen(s))); }

static int advance(HDC dc,LPCSTR s)
{
    DWORD p;
    MoveTo(dc,10,20);
    if(!TextOut(dc,0,0,s,lstrlen(s)))return -1000;
    p=GetCurrentPosition(dc);
    if(HIWORD(p)!=20)return -1000;
    return (int)LOWORD(p)-10;
}

static int metrics(HDC dc)
{
    int base,full;
    base=extent(dc,"A B");full=extent(dc,"A B C");
    SetTextAlign(dc,TA_UPDATECP);
    if(!SetTextJustification(dc,5,2))return 1;
    if(extent(dc,"A B")-base!=2||extent(dc,"A B")-base!=2||
       extent(dc,"A B C")-full!=5)return 2;
    if(advance(dc,"A B")-base!=3||extent(dc,"A B")-base!=3||
       advance(dc,"A B")-base!=2||extent(dc,"A B")-base!=2)return 3;
    if(!SetTextJustification(dc,-8,3))return 4;
    if(advance(dc,"A B")-base!=-2||advance(dc,"A B")-base!=-3||
       advance(dc,"A B")-base!=-3)return 5;
    if(!SetTextJustification(dc,0,0)||extent(dc,"A B")!=base)return 6;
    MoveTo(dc,-4,23);
    if(GetCurrentPosition(dc)!=MAKELONG(-4,23)||
       GetCurrentPosition(dc)!=MAKELONG(-4,23))return 7;
    return 0;
}

static int pixels(HDC dc)
{
    int x,y,bound=2+extent(dc,"A "),changed=0;
    PatBlt(dc,0,0,92,60,WHITENESS);
    SetTextColor(dc,RGB(0,0,0));SetBkColor(dc,RGB(255,255,255));
    SetTextAlign(dc,TA_LEFT|TA_TOP);
    SetTextJustification(dc,0,0);
    if(!TextOut(dc,2,2,"A A",3))return 8;
    SetTextJustification(dc,4,1);
    if(!TextOut(dc,2,30,"A A",3))return 9;
    for(y=0;y<16;y++){
        for(x=2;x<bound+20;x++){
            COLORREF p=GetPixel(dc,x,2+y);
            if(x<bound){
                if(p!=GetPixel(dc,x,30+y))return 10;
            }else{
                if(p!=GetPixel(dc,x+4,30+y))return 11;
                if(p==RGB(0,0,0))changed=1;
            }
        }
    }
    if(!changed)return 12;
    return 0;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prior,LPSTR cmd,int show)
{
    HDC screen=GetDC(0),memory=CreateCompatibleDC(0);
    HBITMAP canvas=CreateBitmap(96,64,1,1,0),old;
    int rc;
    (void)h;(void)prior;(void)cmd;(void)show;
    if(!screen||!memory||!canvas)return 13;
    old=SelectObject(memory,canvas);
    if(!old)return 14;
    rc=metrics(screen);
    if(!rc){rc=metrics(memory);if(rc)rc+=20;}
    if(!rc)rc=pixels(memory);
    SelectObject(memory,old);DeleteObject(canvas);DeleteDC(memory);ReleaseDC(0,screen);
#ifdef STOCK_REFERENCE
    {
        HFILE f=_lcreat("C:\\JUSTIFY.TXT",0);
        char result[8];
        wsprintf(result,"%d\r\n",rc);
        if(f!=HFILE_ERROR){_lwrite(f,result,lstrlen(result));_lclose(f);}
        ExitWindows(0,0);
    }
#endif
    return rc;
}
