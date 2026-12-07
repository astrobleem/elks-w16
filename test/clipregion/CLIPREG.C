#include <windows.h>
int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
 HDC dc=GetDC(0);HRGN rect=CreateRectRgn(10,10,40,40),hole=CreateRectRgn(19,19,31,31);RECT box;int rc=0;
 DWORD white,black;
 (void)h;(void)prev;(void)cmd;(void)show;
 if(!dc||!rect||!hole)return 1;
 PatBlt(dc,0,0,60,60,WHITENESS);
 white=GetPixel(dc,5,5);
 if(SelectClipRgn(dc,rect)!=SIMPLEREGION)rc=2;
 if(!rc&&IntersectClipRect(dc,20,20,48,48)!=SIMPLEREGION)rc=3;
 if(!rc&&(GetClipBox(dc,&box)!=SIMPLEREGION||box.left!=20||box.right!=40||
          box.top!=20||box.bottom!=40))rc=4;
 if(!rc){
    PatBlt(dc,0,0,60,60,BLACKNESS);
    SelectClipRgn(dc,0);
    black=GetPixel(dc,25,25);
    if(black==white||white==0xffffffffUL||black==0xffffffffUL)rc=5;
    if(!rc&&(GetPixel(dc,15,15)!=white||GetPixel(dc,45,45)!=white))rc=6;
 }
 if(!rc&&CombineRgn(rect,rect,hole,RGN_DIFF)!=COMPLEXREGION)rc=7;
 if(!rc&&SelectClipRgn(dc,rect)!=COMPLEXREGION)rc=8;
 if(!rc&&IntersectClipRect(dc,55,55,59,59)!=NULLREGION)rc=9;
 if(!rc&&GetClipBox(dc,&box)!=NULLREGION)rc=10;
 DeleteObject(hole);DeleteObject(rect);ReleaseDC(0,dc);
#ifdef STOCK_REFERENCE
 {
    HFILE f=_lcreat("C:\\CLIPREG.TXT",0);
    char result[8];
    wsprintf(result,"%d\r\n",rc);
    if(f!=HFILE_ERROR){_lwrite(f,result,lstrlen(result));_lclose(f);}
    ExitWindows(0,0);
 }
#endif
 return rc;
}
