#include "MOVTEST.H"
STEPFN volatile retained=Idle;
unsigned observations[16];
unsigned trace;
static STEPFN volatile call_outer=Outer;
static STEPFN volatile call_inner=Inner;
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
    unsigned r;
    HFILE f;
    (void)a;(void)b;(void)l;(void)n;
    observations[0]=PTRSEG(call_outer);
    observations[1]=PTRSEG(call_inner);
    observations[2]=PTRSEG(retained);
    r=call_outer(3);
    if(r!=60 || trace!=125)observations[15]=1;
    observations[9]=r;
    observations[10]=trace;
    GlobalCompact(0UL);
    observations[11]=PTRSEG(retained);
    r=retained(100);
    observations[12]=r;
    observations[13]=trace;
    observations[14]=PTROFF(retained);
    if(r!=117 || trace!=376)observations[15]|=2;
    f=_lcreat("MOVREF.DAT",0);
    if(f==HFILE_ERROR)return 6;
    if(_lwrite(f,(LPCSTR)observations,sizeof(observations))!=sizeof(observations)){_lclose(f);return 7;}
    if(_lclose(f)==HFILE_ERROR)return 8;
    return observations[15];
}
