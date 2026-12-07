#include <windows.h>

static int check_blink_time(void)
{
    static const UINT values[]={375,21,1,0,65535,500};
    UINT initial=GetCaretBlinkTime(),i;
    int rc=0;
    for(i=0;i<sizeof(values)/sizeof(values[0]);i++){
        SetCaretBlinkTime(values[i]);
        if(GetCaretBlinkTime()!=values[i]){rc=1;break;}
    }
    SetCaretBlinkTime(initial);
    if(GetCaretBlinkTime()!=initial)rc=2;
    return rc;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prior,LPSTR cmd,int show)
{
    int rc=check_blink_time();
    (void)h;(void)prior;(void)cmd;(void)show;
#ifdef STOCK_REFERENCE
    {
        HFILE out=_lcreat("C:\\CARETIME.TXT",0);
        char result[8];
        wsprintf(result,"%d\r\n",rc);
        if(out!=HFILE_ERROR){_lwrite(out,result,lstrlen(result));_lclose(out);}
        ExitWindows(0,0);
    }
#endif
    return rc;
}
