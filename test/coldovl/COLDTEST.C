/* Original Win16 cold-API bank witness: real drawing, state and callbacks. */
#include <windows.h>
#include <string.h>
static HDC callback_dc;
static int calls, bad;
static RECT inside={0,0,20,20};
void CALLBACK __export dda(int x,int y,LPARAM data)
{
    POINT p;p.x=x;p.y=y;
    if(data!=0x12345678L||x!=2+calls||y!=3||!PtInRect(&inside,p))bad=1;
    ++calls;
}
int CALLBACK __export fonts(LPLOGFONT lf,LPTEXTMETRIC m,short type,LPARAM data)
{
    char f[12];
    if(data!=0x12345678L||!lf||!m||type!=1||m->tmHeight<=0||!GetTextFace(callback_dc,sizeof(f),f)||strcmp(f,"System"))bad=2;
    ++calls;return 7;
}
int CALLBACK __export objects(LPVOID obj,LPARAM data)
{
    LOGPEN FAR *pen=obj;
    if(data!=0x12345678L||!pen||pen->lopnStyle!=PS_SOLID||GetMapMode(callback_dc)!=MM_TEXT)bad=3;
    ++calls;return 0;
}
LRESULT CALLBACK __export witness(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_KEYDOWN&&wp==VK_ESCAPE){PostQuitMessage(0);return 0;}
    return DefWindowProc(w,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE instance,HINSTANCE prev,LPSTR args,int show)
{
    WNDCLASS wc;HWND w;HDC d,ic;RECT a,b,r;POINT p[2];int rc=1,width[2];char f[32];
    FARPROC proc;UINT fmt,order[2];HGLOBAL clip=0;HPALETTE pal=0;PALETTEENTRY pe[2];HMENU menu,sub;
    struct {WORD version,count;PALETTEENTRY entry[2];} colors;
    MSG msg;(void)prev;(void)show;
    memset(&wc,0,sizeof(wc));wc.lpfnWndProc=witness;wc.hInstance=instance;wc.hCursor=LoadCursor(0,IDC_ARROW);wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);wc.lpszClassName="ColdBank";
    if(!RegisterClass(&wc))return 1;
    w=CreateWindow("ColdBank","Cold bank API witness",WS_OVERLAPPEDWINDOW,24,20,320,184,0,0,instance,0);if(!w)return 2;
    ShowWindow(w,SW_SHOW);UpdateWindow(w);d=GetDC(w);if(!d)return 3;callback_dc=d;
    SetRect(&a,2,3,14,17);CopyRect(&b,&a);if(!IntersectRect(&r,&a,&inside)||r.left!=2||r.bottom!=17||b.left!=2||b.right!=14||IsRectEmpty(&b)){rc=4;goto done;}
    OffsetRect(&b,10,2);InflateRect(&b,1,1);if(!UnionRect(&r,&a,&b)||r.right!=25||r.bottom!=20 ){rc=5;goto done;} SetRectEmpty(&r);if(!IsRectEmpty(&r)){rc=5;goto done;}
    if(GetMapMode(d)!=MM_TEXT||SetMapMode(d,MM_ANISOTROPIC)!=MM_TEXT){rc=6;goto done;}
    SetWindowOrg(d,1,2);SetViewportOrg(d,10,20);SetWindowExt(d,2,4);SetViewportExt(d,6,8);
    p[0].x=3;p[0].y=6;p[1].x=1;p[1].y=2;
    if(!LPtoDP(d,p,2)||p[0].x!=16||p[0].y!=28||p[1].x!=10||p[1].y!=20||!DPtoLP(d,p,2)||p[0].x!=3||p[0].y!=6){rc=7;goto done;}
    SetWindowOrg(d,0,0);SetViewportOrg(d,0,0);if(SetMapMode(d,MM_TEXT)!=MM_ANISOTROPIC){rc=8;goto done;}
    calls=bad=0;proc=MakeProcInstance((FARPROC)dda,instance);LineDDA(2,3,9,3,(LINEDDAPROC)proc,0x12345678L);FreeProcInstance(proc);
    if(calls!=7||bad){rc=9;goto done;}
    calls=bad=0;proc=MakeProcInstance((FARPROC)fonts,instance);if(EnumFonts(d,"System",(FONTENUMPROC)proc,(LPSTR)0x12345678L)!=7){FreeProcInstance(proc);rc=10;goto done;}FreeProcInstance(proc);
    if(calls!=1||bad){rc=11;goto done;}
    calls=bad=0;proc=MakeProcInstance((FARPROC)objects,instance);EnumObjects(d,OBJ_PEN,(GOBJENUMPROC)proc,(LPSTR)0x12345678L);FreeProcInstance(proc);
    if(calls!=1||bad){rc=12;goto done;}
    if(!GetCharWidth(d,'M','N',width)||width[0]<1||width[1]<1||!GetTextFace(d,sizeof(f),f)||strcmp(f,"System")){rc=13;goto done;}
    ic=CreateIC("DISPLAY",0,0,0);if(!ic||GetDeviceCaps(ic,HORZRES)<1||!DeleteDC(ic)){rc=14;goto done;}
    MoveTo(d,12,19);if(GetCurrentPosition(d)!=MAKELONG(12,19)||!SetTextJustification(d,6,2)){rc=15;goto done;}SetTextJustification(d,0,0);
    colors.version=0x300;colors.count=2;colors.entry[0].peRed=255;colors.entry[0].peGreen=0;colors.entry[0].peBlue=0;colors.entry[0].peFlags=0;colors.entry[1].peRed=0;colors.entry[1].peGreen=0;colors.entry[1].peBlue=255;colors.entry[1].peFlags=0;
    pal=CreatePalette((LPLOGPALETTE)&colors);if(!pal||GetPaletteEntries(pal,0,2,pe)!=2||pe[0].peRed!=255||pe[1].peBlue!=255){rc=16;goto done;}DeleteObject(pal);pal=0;
    if(!RegisterWindowMessage("Cold bank message")||!WinHelp(w,0,HELP_QUIT,0)){rc=17;goto done;}
    fmt=RegisterClipboardFormat("ColdFmt");if(!fmt||!OpenClipboard(w)||!EmptyClipboard()||GetClipboardOwner()!=w){rc=18;goto done;}
    clip=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,16);if(!clip||SetClipboardData(fmt,clip)!=clip){rc=19;goto done;}clip=0;
    order[0]=CF_TEXT;order[1]=fmt;
    if(!IsClipboardFormatAvailable(fmt)||CountClipboardFormats()!=1||EnumClipboardFormats(0)!=fmt||GetPriorityClipboardFormat(order,2)!=fmt||!GetClipboardData(fmt)||GetClipboardFormatName(fmt,f,sizeof(f))!=7||strcmp(f,"ColdFmt")||!EmptyClipboard()||!CloseClipboard()){rc=20;goto done;}
    menu=LoadMenu(instance,"ColdMenu");sub=GetSubMenu(menu,0);if(!menu||!sub||!SetMenu(w,menu)||!AppendMenu(sub,MF_STRING,102,"Second")||!InsertMenu(sub,0,MF_BYPOSITION|MF_STRING,103,"First")||!ModifyMenu(sub,102,MF_BYCOMMAND|MF_STRING,104,"Changed")||!DeleteMenu(sub,103,MF_BYCOMMAND)||GetMenuItemCount(sub)!=2){rc=21;goto done;}
    if(!ChangeMenu(sub,104,"Again",105,MF_CHANGE|MF_STRING)||GetMenuString(sub,105,f,sizeof(f),MF_BYCOMMAND)!=5||strcmp(f,"Again")){rc=22;goto done;}
    PatBlt(d,0,0,180,70,WHITENESS);SetTextColor(d,RGB(0,0,0));TextOut(d,4,8,"Cold API bank: PASS",19);MoveTo(d,4,28);LineTo(d,120,28);ReleaseDC(w,d);d=0;
    if(args&&*args=='s'){SetFocus(w);while(GetMessage(&msg,0,0,0)){if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE)break;TranslateMessage(&msg);DispatchMessage(&msg);}}
    rc=0;
done:
    if(clip)GlobalFree(clip);if(pal)DeleteObject(pal);if(d)ReleaseDC(w,d);DestroyWindow(w);return rc;
}
