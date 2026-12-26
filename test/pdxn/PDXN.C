/* Original Win16 indexed-screen Pattern-XNOR witness. */
#include <windows.h>
#define PDXN 0x00a50065UL
#define BLACK RGB(0,0,0)
#define WHITE RGB(255,255,255)
static WORD rows[8]={0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055,0x00aa,0x0055};
/* SetPixel's coordinates are logical; inspect only the independently
 * mapped physical pixels after restoring the identity display mapping. */
static void pixel_identity(HDC dc)
{
    SetMapMode(dc,MM_TEXT);SetWindowOrg(dc,0,0);SetViewportOrg(dc,0,0);
}
static int mapped_pixels(HDC dc)
{
    POINT p;DWORD cp;int result=30;
    if(!PatBlt(dc,0,0,40,30,BLACKNESS))goto done;
    SetROP2(dc,R2_NOP);MoveTo(dc,17,19);cp=GetCurrentPosition(dc);
    SetWindowOrg(dc,1,2);SetViewportOrg(dc,10,14);
    p.x=2;p.y=3;LPtoDP(dc,&p,1);
    if(p.x!=11||p.y!=15)goto done;
    result=31;
    if(SetPixel(dc,2,3,WHITE)!=WHITE)goto done;
    pixel_identity(dc);
    if(GetPixel(dc,11,15)!=WHITE||GetPixel(dc,2,3)!=BLACK||
       GetPixel(dc,10,15)!=BLACK||GetPixel(dc,11,14)!=BLACK)goto done;
    /* Negative logical coordinates are valid when their mapped point
     * belongs to the display DC. */
    result=32;SetViewportOrg(dc,10,10);
    if(SetPixel(dc,-2,-3,WHITE)!=WHITE)goto done;
    pixel_identity(dc);
    if(GetPixel(dc,8,7)!=WHITE||GetPixel(dc,9,7)!=BLACK)goto done;
    result=33;SetMapMode(dc,MM_ANISOTROPIC);SetWindowExt(dc,2,2);
    SetViewportExt(dc,-4,6);SetViewportOrg(dc,30,3);
    p.x=2;p.y=2;LPtoDP(dc,&p,1);
    if(p.x!=26||p.y!=9||SetPixel(dc,2,2,WHITE)!=WHITE)goto done;
    pixel_identity(dc);
    if(GetPixel(dc,26,9)!=WHITE||GetPixel(dc,25,9)!=BLACK||GetPixel(dc,2,2)!=BLACK)goto done;
    /* Device-negative, outside-screen and overflowing transformed points
     * are refused rather than inadvertently painting the raw coordinates. */
    result=34;SetViewportOrg(dc,-10,-10);
    if(SetPixel(dc,1,1,WHITE)!=0xffffffffUL)goto done;
    SetViewportOrg(dc,GetDeviceCaps(dc,HORZRES),0);
    if(SetPixel(dc,1,1,WHITE)!=0xffffffffUL)goto done;
    SetViewportOrg(dc,32760,0);
    if(SetPixel(dc,20,1,WHITE)!=0xffffffffUL)goto done;
    SetViewportOrg(dc,10,10);
    if(SetPixel(dc,1,1,0x01000002UL)!=0xffffffffUL)goto done;
    pixel_identity(dc);
    if(GetPixel(dc,1,1)!=BLACK||GetPixel(dc,20,1)!=BLACK||
       GetPixel(dc,11,11)!=BLACK||GetCurrentPosition(dc)!=cp||
       SetROP2(dc,R2_NOP)!=R2_NOP)goto done;
    result=0;
done:
    pixel_identity(dc);return result;
}
/* Read the logical point before restoring mapping, then independently
 * read the expected physical location; neighboring pixels stay unchanged. */
static int mapped_readback(HDC d)
{
    int rc=40;
    if(!PatBlt(d,0,0,40,30,BLACKNESS))goto done;
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);
    if(SetPixel(d,2,3,WHITE)!=WHITE)goto done;
    rc=41;
    if(GetPixel(d,2,3)!=WHITE||!PtVisible(d,2,3))goto done;
    pixel_identity(d);rc=42;
    if(GetPixel(d,11,15)!=WHITE||GetPixel(d,2,3)!=BLACK)goto done;
    SetViewportOrg(d,10,10);rc=43;
    if(SetPixel(d,-2,-3,WHITE)!=WHITE||GetPixel(d,-2,-3)!=WHITE||!PtVisible(d,-2,-3))goto done;
    pixel_identity(d);rc=44;
    if(GetPixel(d,8,7)!=WHITE||GetPixel(d,9,7)!=BLACK)goto done;
    SetMapMode(d,MM_ANISOTROPIC);SetWindowExt(d,2,2);SetViewportExt(d,-4,6);SetViewportOrg(d,30,3);rc=45;
    if(SetPixel(d,2,2,WHITE)!=WHITE||GetPixel(d,2,2)!=WHITE||!PtVisible(d,2,2))goto done;
    pixel_identity(d);rc=46;
    if(GetPixel(d,26,9)!=WHITE||GetPixel(d,25,9)!=BLACK)goto done;
    rc=47;SetViewportOrg(d,-10,-10);
    if(GetPixel(d,1,1)!=0xffffffffUL||PtVisible(d,1,1))goto done;
    SetViewportOrg(d,32760,0);
    if(GetPixel(d,20,1)!=0xffffffffUL||PtVisible(d,20,1))goto done;
    rc=0;
done:
    pixel_identity(d);return rc;
}
/* Independent memory pixel witnesses: a round-trip alone would hide
 * the same mistaken raw coordinates in both read and write. */
static int mapped_memory(HDC source,int read_only)
{
    HDC d=CreateCompatibleDC(source);HBITMAP bm=0,old=0;
    int rc=read_only?60:50;
    if(!d||!(bm=CreateBitmap(16,16,1,1,NULL))||!(old=(HBITMAP)SelectObject(d,bm)))goto done;
    if(!PatBlt(d,0,0,16,16,BLACKNESS))goto done;
    if(read_only){
        if(SetPixel(d,11,12,WHITE)!=WHITE||SetPixel(d,8,7,WHITE)!=WHITE)goto done;
        SetWindowOrg(d,1,2);SetViewportOrg(d,10,11);rc=61;
        if(GetPixel(d,2,3)!=WHITE||!PtVisible(d,2,3))goto done;
        pixel_identity(d);SetViewportOrg(d,10,10);rc=62;
        if(GetPixel(d,-2,-3)!=WHITE||!PtVisible(d,-2,-3)||GetPixel(d,6,0)!=0xffffffffUL||PtVisible(d,6,0))goto done;
        SetViewportOrg(d,32760,0);rc=63;
        if(GetPixel(d,20,0)!=0xffffffffUL||PtVisible(d,20,0))goto done;
    }else{
        SetWindowOrg(d,1,2);SetViewportOrg(d,10,11);
        if(SetPixel(d,2,3,WHITE)!=WHITE)goto done;
        pixel_identity(d);rc=51;
        if(GetPixel(d,11,12)!=WHITE||GetPixel(d,2,3)!=BLACK)goto done;
        SetViewportOrg(d,10,10);rc=52;
        if(SetPixel(d,-2,-3,WHITE)!=WHITE||SetPixel(d,6,0,WHITE)!=0xffffffffUL)goto done;
        SetViewportOrg(d,32760,0);rc=53;
        if(SetPixel(d,20,0,WHITE)!=0xffffffffUL)goto done;
        pixel_identity(d);rc=54;
        if(GetPixel(d,8,7)!=WHITE||GetPixel(d,6,0)!=BLACK||GetPixel(d,9,7)!=BLACK)goto done;
    }
    rc=0;
done:
    if(d){if(old)SelectObject(d,old);DeleteDC(d);}if(bm)DeleteObject(bm);
    return rc;
}
/* PatBlt's rectangle is logical; use independently located device
 * pixels with identity restored and preserve the existing brush phase. */
static int mapped_patblt(HDC d)
{
    HBRUSH old=0,pat=0;HBITMAP bm=0;int rc=70,x,y;DWORD cp;
    if(!PatBlt(d,0,0,40,30,BLACKNESS))goto done;
    old=(HBRUSH)SelectObject(d,GetStockObject(WHITE_BRUSH));
    if(!old)goto done;
    SetROP2(d,R2_NOP);MoveTo(d,17,19);cp=GetCurrentPosition(d);
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);rc=71;
    if(!PatBlt(d,2,3,4,3,PATCOPY))goto done;
    pixel_identity(d);
    if(GetPixel(d,11,15)!=WHITE||GetPixel(d,14,17)!=WHITE||GetPixel(d,10,15)!=BLACK||
       GetPixel(d,15,17)!=BLACK||GetPixel(d,2,3)!=BLACK)goto done;
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);rc=72;
    if(!PatBlt(d,2,3,4,3,DSTINVERT))goto done;
    pixel_identity(d);if(GetPixel(d,11,15)!=BLACK||GetPixel(d,2,3)!=BLACK)goto done;
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);rc=73;
    if(!PatBlt(d,2,3,4,3,PATINVERT))goto done;
    pixel_identity(d);if(GetPixel(d,14,17)!=WHITE||GetPixel(d,2,3)!=BLACK)goto done;
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);rc=74;
    if(!PatBlt(d,2,3,4,3,BLACKNESS))goto done;
    pixel_identity(d);if(GetPixel(d,14,17)!=BLACK||GetPixel(d,2,3)!=BLACK)goto done;
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,14);rc=75;
    if(!PatBlt(d,2,3,4,3,WHITENESS))goto done;
    pixel_identity(d);if(GetPixel(d,14,17)!=WHITE||GetPixel(d,2,3)!=BLACK)goto done;
    rc=76;if(!PatBlt(d,0,0,40,30,BLACKNESS))goto done;
    SetMapMode(d,MM_ANISOTROPIC);SetWindowExt(d,2,2);SetViewportExt(d,-4,6);SetViewportOrg(d,30,3);
    if(!PatBlt(d,2,2,3,4,PATCOPY))goto done;
    pixel_identity(d);
    if(GetPixel(d,20,9)!=WHITE||GetPixel(d,25,20)!=WHITE||GetPixel(d,19,9)!=BLACK||
       GetPixel(d,26,20)!=BLACK||GetPixel(d,25,21)!=BLACK||GetPixel(d,2,2)!=BLACK)goto done;
    rc=77;SetViewportOrg(d,1,-2);
    if(!PatBlt(d,11,12,-3,-4,WHITENESS))goto done;
    pixel_identity(d);
    if(GetPixel(d,9,6)!=WHITE||GetPixel(d,11,9)!=WHITE||GetPixel(d,8,6)!=BLACK||GetPixel(d,12,9)!=BLACK)goto done;
    rc=78;SetViewportOrg(d,32760,0);
    if(PatBlt(d,20,1,4,4,PATCOPY))goto done;
    pixel_identity(d);if(GetPixel(d,20,1)!=BLACK)goto done;
    rc=79;SetMapMode(d,MM_ANISOTROPIC);SetWindowExt(d,4,4);SetViewportExt(d,1,1);
    if(!PatBlt(d,0,0,1,1,WHITENESS))goto done;
    pixel_identity(d);if(GetPixel(d,0,0)!=BLACK)goto done;
    rc=80;bm=CreateBitmap(8,8,1,1,rows);
    if(!bm||!(pat=CreatePatternBrush(bm))||!SelectObject(d,pat)||!PatBlt(d,0,0,10,10,BLACKNESS))goto done;
    SetTextColor(d,BLACK);SetBkColor(d,WHITE);SetBrushOrg(d,1,2);SetViewportOrg(d,-2,-3);
    if(!PatBlt(d,0,0,7,9,PATCOPY))goto done;
    pixel_identity(d);
    for(y=0;y<7;y++)for(x=0;x<6;x++){
        COLORREF want=(x<5&&y<6&&((((x-1)^(y-2))&1)==0))?WHITE:BLACK;
        if(GetPixel(d,x,y)!=want)goto done;
    }
    rc=81;
    if(GetCurrentPosition(d)!=cp||SetROP2(d,R2_NOP)!=R2_NOP)goto done;
    rc=0;
done:
    pixel_identity(d);if(old)SelectObject(d,old);if(pat)DeleteObject(pat);if(bm)DeleteObject(bm);return rc;
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    HDC d=GetDC(NULL),mem=0;
    HBRUSH prior=0,brush=0,solid=0;
    HBITMAP bm=0,mb=0,oldbm=0;
    int rc=10,x,y,n;
    (void)inst;(void)prev;(void)show;
    if(!d)return rc;
    n=GetDeviceCaps(d,NUMCOLORS);
    if((n!=2&&n!=16)||(cmd[0]=='C'&&n!=2)||(cmd[0]=='V'&&n!=16))goto done;
    if(cmd[0]=='P'){rc=mapped_patblt(d);goto done;}
    if(cmd[0]=='M'){rc=mapped_pixels(d);goto done;}
    if(cmd[0]=='G'){rc=mapped_readback(d);goto done;}
    if(cmd[0]=='B'||cmd[0]=='R'){rc=mapped_memory(d,cmd[0]=='R');goto done;}
    rc=11;
    prior=(HBRUSH)SelectObject(d,GetStockObject(BLACK_BRUSH));
    if(!prior||!PatBlt(d,2,2,18,14,BLACKNESS)||GetPixel(d,5,5)!=BLACK)goto done;
    rc=12;
    if(!PatBlt(d,4,4,5,3,PDXN)||GetPixel(d,4,4)!=WHITE||
       GetPixel(d,8,6)!=WHITE||GetPixel(d,3,4)!=BLACK||GetPixel(d,9,6)!=BLACK)goto done;
    rc=13;
    if(!PatBlt(d,4,4,5,3,PDXN)||GetPixel(d,4,4)!=BLACK)goto done;
    SelectObject(d,GetStockObject(WHITE_BRUSH));
    if(!PatBlt(d,4,4,5,3,PDXN)||GetPixel(d,8,6)!=BLACK)goto done;
    /* Nontrivial independent VGA palette indices 4 and 2: ~(4 ^ 2) = 9. */
    if(n==16){
        rc=14;
        if(SetPixel(d,5,5,RGB(128,0,0))!=RGB(128,0,0))goto done;
        solid=CreateSolidBrush(RGB(0,128,0));
        if(!solid||!SelectObject(d,solid)||!PatBlt(d,5,5,1,1,PDXN)||
           GetPixel(d,5,5)!=RGB(0,0,255))goto done;
        if(!PatBlt(d,5,5,1,1,PDXN)||GetPixel(d,5,5)!=RGB(128,0,0))goto done;
    }
    rc=15;
    bm=CreateBitmap(8,8,1,1,rows);
    if(!bm||!(brush=CreatePatternBrush(bm))||!SelectObject(d,brush))goto done;
    if(!DeleteObject(bm))goto done;bm=0;
    SetTextColor(d,BLACK);SetBkColor(d,WHITE);SetBrushOrg(d,1,2);
    if(!PatBlt(d,2,2,18,14,BLACKNESS))goto done;
    /* Copy and XNOR must use the same nonzero device-coordinate brush phase. */
    if(!PatBlt(d,3,3,9,7,PATCOPY))goto done;
    rc=16;
    for(y=3;y<10;y++)for(x=3;x<12;x++)
        if(GetPixel(d,x,y)!=((((x-1)^(y-2))&1)?BLACK:WHITE))goto done;
    if(!PatBlt(d,3,3,9,7,PDXN))goto done;
    rc=17;
    for(y=3;y<10;y++)for(x=3;x<12;x++)if(GetPixel(d,x,y)!=WHITE)goto done;
    if(GetPixel(d,2,3)!=BLACK||GetPixel(d,12,3)!=BLACK)goto done;
    rc=18;
    if(!PatBlt(d,3,3,9,7,PDXN))goto done;
    for(y=3;y<10;y++)for(x=3;x<12;x++)
        if(GetPixel(d,x,y)!=((((x-1)^(y-2))&1)?BLACK:WHITE))goto done;
    /* Text/background both black are a solid inverted pattern, not a copy. */
    rc=19;
    SetBkColor(d,BLACK);
    if(!PatBlt(d,3,3,9,7,PDXN))goto done;
    for(y=3;y<10;y++)for(x=3;x<12;x++)
        if(GetPixel(d,x,y)!=((((x-1)^(y-2))&1)?WHITE:BLACK))goto done;
    /* Then a normal PATCOPY must restore GC COPY and RGB state. */
    rc=20;
    SetBkColor(d,WHITE);
    if(!PatBlt(d,3,3,9,7,PATCOPY))goto done;
    for(y=3;y<10;y++)for(x=3;x<12;x++)
        if(GetPixel(d,x,y)!=((((x-1)^(y-2))&1)?BLACK:WHITE))goto done;
    /* Nontrivial two-colour pattern masks on the VGA palette. */
    rc=22;
    if(n==16){
        SetTextColor(d,RGB(0,128,0));SetBkColor(d,RGB(128,0,0));
        if(!PatBlt(d,3,3,9,7,BLACKNESS)||!PatBlt(d,3,3,9,7,PDXN))goto done;
        for(y=3;y<10;y++)for(x=3;x<12;x++)
            if(GetPixel(d,x,y)!=((((x-1)^(y-2))&1)?RGB(255,0,255):RGB(0,255,255)))goto done;
        if(!PatBlt(d,3,3,9,7,PDXN))goto done;
        for(y=3;y<10;y++)for(x=3;x<12;x++)if(GetPixel(d,x,y)!=BLACK)goto done;
    }
    /* Clip a mapped exclusive rectangle without relocating the brush phase. */
    rc=23;
    SetTextColor(d,BLACK);SetBkColor(d,WHITE);
    if(!PatBlt(d,0,0,10,10,BLACKNESS))goto done;
    SetViewportOrg(d,-2,-3);
    if(!PatBlt(d,0,0,7,9,PDXN))goto done;
    SetViewportOrg(d,0,0);
    for(y=0;y<7;y++)for(x=0;x<6;x++){
        COLORREF want=(x<5&&y<6&&(((x-1)^(y-2))&1))?WHITE:BLACK;
        if(GetPixel(d,x,y)!=want)goto done;
    }
    if(PatBlt(d,32767,4,2,4,PDXN))goto done;
    /* The memory-DDB operation remains unsupported and genuinely inert. */
    rc=21;
    mem=CreateCompatibleDC(d);mb=CreateBitmap(8,8,1,1,NULL);
    if(!mem||!mb||!(oldbm=(HBITMAP)SelectObject(mem,mb))||
       !PatBlt(mem,0,0,8,8,BLACKNESS)||PatBlt(mem,0,0,8,8,PDXN)||GetPixel(mem,2,2)!=BLACK)goto done;
    rc=0;
done:
    if(oldbm)SelectObject(mem,oldbm);if(mb)DeleteObject(mb);if(mem)DeleteDC(mem);
    if(prior)SelectObject(d,prior);if(brush)DeleteObject(brush);if(solid)DeleteObject(solid);if(bm)DeleteObject(bm);
    ReleaseDC(NULL,d);return rc;
}
