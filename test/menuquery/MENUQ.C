#include <windows.h>
int PASCAL WinMain(HINSTANCE self,HINSTANCE prev,LPSTR cmd,int show)
{
    HMENU bar=LoadMenu(self,MAKEINTRESOURCE(100)), sub=GetSubMenu(bar,0), nested=GetSubMenu(sub,2);
    HFILE out;
    WORD r[14];
    static const WORD expect[14]={2,3,1,0xffff,0xffff,101,201,0,
        0xffff,0xffff,0xffff,0xffff,301,0xffff};
    int i;
    (void)prev;(void)cmd;(void)show;
    r[0]=GetMenuItemCount(bar);
    r[1]=GetMenuItemCount(sub);
    r[2]=GetMenuItemCount(nested);
    r[3]=GetMenuItemCount(0);
    r[4]=GetMenuItemID(bar,0);
    r[5]=GetMenuItemID(bar,1);
    r[6]=GetMenuItemID(sub,0);
    r[7]=GetMenuItemID(sub,1);
    r[8]=GetMenuItemID(sub,2);
    r[9]=GetMenuItemID(sub,3);
    r[10]=GetMenuItemID(sub,-1);
    r[11]=GetMenuItemID(0,0);
    r[12]=GetMenuItemID(nested,0);
    r[13]=GetMenuItemID(nested,1);
    out=_lcreat("C:\\MENUQ.BIN",0);
    if(out<0) return 1;
    if(_lwrite(out,(LPSTR)r,sizeof r)!=sizeof r){_lclose(out);return 2;}
    _lclose(out);
    for(i=0;i<14;i++)if(r[i]!=expect[i])return 3;
    return 0;
}
