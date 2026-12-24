/* One small ordinary-file handle must work through both Win16 and DOS.
 * This disposable test never overwrites an existing fixture file. */
#include <windows.h>
#include <i86.h>
static WORD regs[5],samples[22];
static char data[8];
static void query(WORD a,WORD b,WORD c,WORD d,WORD *dest);
#pragma aux query = "push ds" "push es" "push di" "int 21h" "pushf" "pop si" "pop di" "pop es" "pop ds" "mov [di],ax" "mov [di+2],bx" "mov [di+4],cx" "mov [di+6],dx" "mov [di+8],si" parm [ax] [bx] [cx] [dx] [di] modify exact [ax bx cx dx si];
static int seekdos(HFILE h,WORD whence,LONG offset,LONG expected)
{
    query((WORD)(0x4200|whence),(WORD)h,HIWORD(offset),LOWORD(offset),regs);
    return !(regs[4]&1)&&MAKELONG(regs[0],regs[3])==expected;
}
static int xfer(WORD fn,HFILE h,WORD n,WORD expected)
{
    query(fn,(WORD)h,n,_FP_OFF((LPSTR)data),regs);
    return !(regs[4]&1)&&regs[0]==expected;
}
static int failed(WORD fn,HFILE h,WORD n,WORD error)
{
    query(fn,(WORD)h,n,_FP_OFF((LPSTR)data),regs);
    return (regs[4]&1)&&regs[0]==error;
}
static int run(void)
{
    HFILE h=HFILE_ERROR,slots[16],extra;
    OFSTRUCT ofs;
    int i,used=0,created=0,r=1;
    h=_lopen("C:\\MIXIO.TMP",OF_READ);
    if(h!=HFILE_ERROR){_lclose(h);return 1;}
    h=_lcreat("C:\\MIXIO.TMP",0);
    samples[1]=(WORD)h;
    if(h==HFILE_ERROR)return 2;
    created=1;r=3;
    if(h!=5)goto done;
    data[0]='A';data[1]='B';data[2]='C';
    r=4;
    if(_lwrite(h,data,3)!=3||!seekdos(h,0,0,0))goto done;
    data[0]=data[1]=data[2]=0;
    r=5;
    if(!xfer(0x3f00,h,3,3)||data[0]!='A'||data[1]!='B'||data[2]!='C')goto done;
    r=6;
    if(!seekdos(h,2,-1,2))goto done;
    data[0]='Z';data[1]='F';data[2]='G';data[3]='H';
    r=7;
    if(!xfer(0x4000,h,4,4)||_llseek(h,0,1)!=6||_llseek(h,0,0)!=0)goto done;
    r=8;
    if(_lread(h,data,6)!=6||data[0]!='A'||data[1]!='B'||data[2]!='Z'||data[3]!='F'||data[4]!='G'||data[5]!='H')goto done;
    r=9;
    if(!seekdos(h,0,32,32)||!xfer(0x4000,h,0,0)||_llseek(h,0,2)!=32)goto done;
    r=10;
    query(0x3e00,(WORD)h,0,0,regs);
    samples[19]=regs[0];samples[20]=regs[4];
    if(regs[4]&1)goto done; /* DOS close does not define AX on success. */
    extra=h;h=HFILE_ERROR;
    r=11;
    if(!failed(0x3f00,extra,1,6)||_lclose(extra)!=HFILE_ERROR)goto done;
    h=_lopen("C:\\MIXIO.TMP",OF_READ);
    r=12;
    if(h!=5||!failed(0x4000,h,1,5)||_lclose(h)!=0)goto done;
    h=HFILE_ERROR;
    h=_lopen("C:\\MIXIO.TMP",OF_WRITE);
    r=13;
    if(h!=5||!failed(0x3f00,h,1,5)||_lclose(h)!=0)goto done;
    h=HFILE_ERROR;
    r=14;
    for(i=0;i<16;i++){
        extra=_lopen("C:\\MIXIO.TMP",OF_READ|OF_SHARE_DENY_NONE);
        samples[2+i]=(WORD)extra;
        if(extra==HFILE_ERROR){
            query(0x5900,0,0,0,regs);samples[21]=regs[0];
            if((regs[4]&1)||regs[0]!=4)goto done;
            break;
        }
        slots[used++]=extra;
    }
    samples[18]=(WORD)used;
    /* DOS 20-entry table reserves 0..4. Native ELKS can run out of
     * real descriptors sooner (graphics and runtime also use them). */
    if(used<5||used>15)goto done;
#ifdef MIXIO_REFERENCE
    if(used!=15)goto done;
#endif
    for(i=0;i<used;i++)if(slots[i]!=(HFILE)(i+5))goto done;
    r=0;
done:
    while(used)_lclose(slots[--used]);
    if(h!=HFILE_ERROR)_lclose(h);
    if(created&&OpenFile("C:\\MIXIO.TMP",&ofs,OF_DELETE)==HFILE_ERROR&&!r)r=15;
    return r;
}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
    int r;
    (void)a;(void)b;(void)l;(void)n;
    r=run();samples[0]=(WORD)r;
#ifdef MIXIO_REFERENCE
    /* Reference runs use a private disposable Windows disk copy. */
    {
        HFILE out=_lcreat("C:\\MIXIO.DAT",0);
        if(out!=HFILE_ERROR){_lwrite(out,(LPCSTR)samples,sizeof(samples));_lclose(out);}
    }
#endif
    return r;
}
