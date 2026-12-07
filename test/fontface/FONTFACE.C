#include <windows.h>

static int check_face(HDC dc)
{
    char face[8];
    face[1]='*';face[4]='*';face[7]='*';
    if(GetTextFace(dc,1,face)!=0||face[0]||face[1]!='*')return 1;
    if(GetTextFace(dc,4,face)!=3||lstrcmp(face,"Sys")||face[4]!='*')return 2;
    if(GetTextFace(dc,8,face)!=6||lstrcmp(face,"System")||face[7]!='*')return 3;
    return 0;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prior,LPSTR cmd,int show)
{
    HDC screen=GetDC(0),mem=CreateCompatibleDC(0);
    int rc;
    (void)h;(void)prior;(void)cmd;(void)show;
    if(!screen||!mem)rc=4;
    else if(!(rc=check_face(screen)))rc=check_face(mem);
    if(screen)ReleaseDC(0,screen);
    if(mem)DeleteDC(mem);
#ifdef STOCK_REFERENCE
    {
        HFILE out=_lcreat("C:\\FONTFACE.TXT",0);
        char result[8];
        wsprintf(result,"%d\r\n",rc);
        if(out!=HFILE_ERROR){_lwrite(out,result,lstrlen(result));_lclose(out);}
        ExitWindows(0,0);
    }
#endif
    return rc;
}
