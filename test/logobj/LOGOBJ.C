/* Original Win16 logical pen/brush GetObject round-trip witness. */
#include <windows.h>
#include <string.h>
static struct { LOGPEN p; BYTE guard[4]; } pen;
static struct { LOGBRUSH b; BYTE guard[4]; } brush;
static int untouched(const BYTE *p,unsigned n)
{ while(n--)if(*p++!=0xa5)return 0;return 1; }
static int bmp_control(void)
{
 BITMAP info;HBITMAP h=CreateBitmap(8,6,1,1,NULL);int ok;
 if(!h)return 0;
 ok=GetObject(h,sizeof(info),&info)==sizeof(info)&&info.bmWidth==8&&info.bmHeight==6&&info.bmBitsPixel==1;
 DeleteObject(h);return ok;
}
static int brush_probe(void)
{
 HBRUSH h,h2;LOGBRUSH src;int rc=51;
 h=CreateSolidBrush(RGB(17,85,153));if(!h)return 50;
 memset(&brush,0xa5,sizeof(brush));
 if(GetObject(h,sizeof(brush.b),&brush.b)!=sizeof(brush.b))goto done;
 rc=52;if(brush.b.lbStyle!=BS_SOLID||brush.b.lbColor!=RGB(17,85,153)||brush.b.lbHatch||!untouched(brush.guard,sizeof(brush.guard)))goto done;
 src=brush.b;h2=CreateBrushIndirect(&src);rc=53;if(!h2)goto done;
 memset(&brush,0xa5,sizeof(brush));if(GetObject(h2,sizeof(brush.b),&brush.b)!=sizeof(brush.b)||memcmp(&brush.b,&src,sizeof(src))) {DeleteObject(h2);goto done;}
 DeleteObject(h2);rc=54;memset(&brush,0xa5,sizeof(brush));
 if(GetObject(h,sizeof(brush.b)-1,&brush.b)||!untouched((BYTE*)&brush,sizeof(brush)))goto done;
 rc=0;
done: DeleteObject(h);return rc;
}
static int pen_probe(void)
{
 HPEN h;int rc=61;
 h=CreatePen(PS_SOLID,1,RGB(153,85,17));if(!h)return 60;
 memset(&pen,0xa5,sizeof(pen));
 if(GetObject(h,sizeof(pen.p),&pen.p)!=sizeof(pen.p))goto done;
 rc=62;if(pen.p.lopnStyle!=PS_SOLID||pen.p.lopnWidth.x!=1||pen.p.lopnWidth.y!=0||pen.p.lopnColor!=RGB(153,85,17)||!untouched(pen.guard,sizeof(pen.guard)))goto done;
 rc=63;memset(&pen,0xa5,sizeof(pen));
 if(GetObject(h,sizeof(pen.p)-1,&pen.p)||!untouched((BYTE*)&pen,sizeof(pen)))goto done;
 rc=0;
done: DeleteObject(h);return rc;
}
static int stocks(void)
{
 HBRUSH h=GetStockObject(BLACK_BRUSH);int rc=71;
 memset(&brush,0xa5,sizeof(brush));
 if(!h||GetObject(h,sizeof(brush.b),&brush.b)!=sizeof(brush.b))return rc;
 if(brush.b.lbStyle!=BS_SOLID||brush.b.lbColor!=RGB(0,0,0)||brush.b.lbHatch||!untouched(brush.guard,sizeof(brush.guard)))return 72;
 h=GetStockObject(NULL_BRUSH);
 if(!h||GetObject(h,sizeof(brush.b),&brush.b)!=sizeof(brush.b)||brush.b.lbStyle!=BS_NULL)return 73;
 if(!GetObject(GetStockObject(BLACK_PEN),sizeof(pen.p),&pen.p)||pen.p.lopnStyle!=PS_SOLID||pen.p.lopnColor!=RGB(0,0,0)||pen.p.lopnWidth.y)return 74;
 if(!GetObject(GetStockObject(NULL_PEN),sizeof(pen.p),&pen.p)||pen.p.lopnStyle!=PS_NULL)return 75;
 if(GetObject(GetStockObject(SYSTEM_FONT),sizeof(pen.p),&pen.p))return 76;
 return 0;
}
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR cmd,int show)
{(void)h;(void)p;(void)show;
 if(!bmp_control())return 49;
 if(*cmd=='P')return pen_probe();
 if(*cmd=='S')return stocks();
 return brush_probe();
}
