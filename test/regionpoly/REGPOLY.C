/* Independently authored Win16 native test; requires the optional region pair. */
#include <windows.h>
static POINT twice[]={{10,10},{20,10},{20,20},{10,20},{10,10},{20,10},{20,20},{10,20}};
static POINT concave[]={{10,10},{34,10},{34,18},{18,18},{18,34},{10,34}};
static POINT slope[]={{10,10},{38,14},{30,36},{12,32}};
static POINT bad[]={{-8192,0},{0,0},{1,1}};
static int check_box(HDC dc,int l,int t,int r,int b)
{
    RECT rc;
    return GetClipBox(dc,&rc)!=ERROR &&rc.left==l&&rc.top==t&&rc.right==r&&rc.bottom==b;
}
/* The existing immutable device clip must still protect the mapped
 * point, rather than accepting or rejecting its unmapped coordinates. */
static int mapped_pixel_region(HDC dc)
{
    HRGN r=0;int result=30;
    if(!PatBlt(dc,0,0,32,32,BLACKNESS))goto done;
    r=CreateRectRgn(10,10,20,20);
    if(!r||SelectClipRgn(dc,r)==ERROR)goto done;
    SetViewportOrg(dc,10,10);result=31;
    if(SetPixel(dc,1,1,RGB(255,255,255))!=RGB(255,255,255))goto done;
    result=32;
    if(SetPixel(dc,15,15,RGB(255,255,255))!=0xffffffffUL)goto done;
    SetViewportOrg(dc,0,0);if(SelectClipRgn(dc,NULL)==ERROR)goto done;
    result=33;
    if(GetPixel(dc,11,11)!=RGB(255,255,255)||GetPixel(dc,25,25)!=RGB(0,0,0)||
       GetPixel(dc,1,1)!=RGB(0,0,0)||GetPixel(dc,15,15)!=RGB(0,0,0))goto done;
    result=0;
done:
    SetViewportOrg(dc,0,0);SelectClipRgn(dc,NULL);
    if(r)DeleteObject(r);
    return result;
}
static int mapped_read_region(HDC dc)
{
    HRGN r=0;int rc=40;COLORREF white=RGB(255,255,255);
    if(!PatBlt(dc,0,0,32,32,BLACKNESS))goto done;
    r=CreateRectRgn(10,10,20,20);
    if(!r||SelectClipRgn(dc,r)==ERROR)goto done;
    SetViewportOrg(dc,10,10);
    if(SetPixel(dc,1,1,white)!=white)goto done;
    rc=41;
    if(GetPixel(dc,1,1)!=white||!PtVisible(dc,1,1))goto done;
    rc=42;
    if(GetPixel(dc,15,15)!=0xffffffffUL||PtVisible(dc,15,15))goto done;
    SetViewportOrg(dc,0,0);rc=43;
    if(GetPixel(dc,11,11)!=white||!PtVisible(dc,11,11))goto done;
    rc=0;
done:
    SetViewportOrg(dc,0,0);SelectClipRgn(dc,NULL);
    if(r)DeleteObject(r);
    return rc;
}
/* A selected region remains in device units when the mapping changes. */
static int mapped_pat_region(HDC dc)
{
    HRGN r=0;int rc=50,x,y;COLORREF white=RGB(255,255,255),black=RGB(0,0,0);
    if(!PatBlt(dc,0,0,32,32,BLACKNESS))goto done;
    r=CreateRectRgn(10,10,20,20);
    if(!r||SelectClipRgn(dc,r)==ERROR)goto done;
    SetViewportOrg(dc,10,10);rc=51;
    if(!PatBlt(dc,-2,-2,7,7,WHITENESS))goto done;
    SetViewportOrg(dc,0,0);if(SelectClipRgn(dc,NULL)==ERROR)goto done;
    for(y=8;y<17;y++)for(x=8;x<17;x++)
        if(GetPixel(dc,x,y)!=((x>=10&&x<15&&y>=10&&y<15)?white:black))goto done;
    rc=0;
done:
    SetViewportOrg(dc,0,0);SelectClipRgn(dc,NULL);if(r)DeleteObject(r);return rc;
}
int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR cmd,int show)
{
    HDC dc=GetDC(NULL);
    HRGN r=NULL;
    RECT rect;
    int result=1;
    (void)instance;(void)previous;(void)cmd;(void)show;
    if(!dc)return result;
    if(cmd[0]=='P'){result=mapped_pat_region(dc);goto done;}
    if(cmd[0]=='M'){result=mapped_pixel_region(dc);goto done;}
    if(cmd[0]=='G'){result=mapped_read_region(dc);goto done;}
    r=CreatePolygonRgn(twice,8,ALTERNATE);
    if(!r||SelectClipRgn(dc,r)!=NULLREGION||PtVisible(dc,15,15))goto done;
    if(!DeleteObject(r))goto done;
    r=NULL;
    result=2;
    r=CreatePolygonRgn(twice,8,WINDING);
    if(!r||SelectClipRgn(dc,r)==ERROR||!check_box(dc,10,10,20,20))goto done;
    if(!PtVisible(dc,15,15)||PtVisible(dc,25,15))goto done;
    if(!DeleteObject(r)||!PtVisible(dc,15,15))goto done;
    r=NULL;
    result=3;
    r=CreatePolygonRgn(concave,6,WINDING);
    if(!r||SelectClipRgn(dc,r)!=COMPLEXREGION||!check_box(dc,10,10,34,34))goto done;
    if(!PtVisible(dc,12,32)||!PtVisible(dc,32,12)||PtVisible(dc,24,24))goto done;
    SetRect(&rect,22,22,28,28);
    if(RectVisible(dc,&rect))goto done;
    SetRect(&rect,15,15,24,24);
    if(!RectVisible(dc,&rect))goto done;
    if(!DeleteObject(r))goto done;
    r=NULL;
    /* Actual clipped native paint, not just a queried region shape. */
    result=4;
    if(SelectClipRgn(dc,NULL)==ERROR||!PatBlt(dc,0,0,48,48,BLACKNESS))goto done;
    r=CreatePolygonRgn(slope,4,ALTERNATE);
    if(!r||SelectClipRgn(dc,r)==ERROR)goto done;
    if(!PtVisible(dc,20,20)||!PtVisible(dc,25,30)||PtVisible(dc,4,20)||PtVisible(dc,37,32))goto done;
    if(!PatBlt(dc,0,0,48,48,WHITENESS)||!DeleteObject(r))goto done;
    r=NULL;
    if(SelectClipRgn(dc,NULL)==ERROR)goto done;
    if(GetPixel(dc,20,20)!=RGB(255,255,255)||GetPixel(dc,25,30)!=RGB(255,255,255)||
       GetPixel(dc,4,20)!=RGB(0,0,0)||GetPixel(dc,37,32)!=RGB(0,0,0))goto done;
    result=5;
    if(CreatePolygonRgn(NULL,4,ALTERNATE)||CreatePolygonRgn(concave,2,WINDING)||
       CreatePolygonRgn(concave,6,0)||CreatePolygonRgn(bad,3,WINDING))goto done;
    result=0;
done:
    SelectClipRgn(dc,NULL);
    if(r)DeleteObject(r);
    ReleaseDC(NULL,dc);
    return result;
}
