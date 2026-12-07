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

static int check_width(HDC dc)
{
    const char *sample="WXYZ";
    int widths[6],i;
    widths[0]=widths[5]=-99;
    if(!GetCharWidth(dc,'W','Z',widths+1))return 5;
    for(i=0;i<4;i++)if(widths[i+1]!=(int)LOWORD(GetTextExtent(dc,sample+i,1)))return 6;
    if(widths[0]!=-99||widths[5]!=-99)return 7;
    if(!GetCharWidth(dc,'i','i',widths+1))return 8;
    if(widths[1]!=(int)LOWORD(GetTextExtent(dc,"i",1)))return 9;
    return 0;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prior,LPSTR cmd,int show)
{
    HDC screen=GetDC(0),mem=CreateCompatibleDC(0);
    int rc;
    (void)h;(void)prior;(void)cmd;(void)show;
    if(!screen||!mem)rc=4;
    else if(!(rc=check_face(screen))&&!(rc=check_face(mem))&&
            !(rc=check_width(screen)))rc=check_width(mem);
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
