/* Native DOS/Win16 file failure -> AH=59h, and real AH=44h/00h handles.
 * Run in a disposable mapped directory; never overwrite an existing file. */
#include <windows.h>

static WORD regs[5];
static void query(WORD a,WORD b,WORD *dest);
#pragma aux query = "push ds" "push es" "push di" "int 21h" "pushf" "pop si" "pop di" "pop es" "pop ds" "mov [di],ax" "mov [di+2],bx" "mov [di+4],cx" "mov [di+6],dx" "mov [di+8],si" parm [ax] [bx] [di] modify exact [ax bx cx dx si];

static int err(WORD code,WORD details,WORD locus)
{
    query(0x5900,0,regs);
    return !(regs[4]&1)&&regs[0]==code&&regs[1]==details&&(regs[2]>>8)==locus;
}
static int info(HFILE file,WORD expected)
{
    query(0x4400,(WORD)file,regs);
    return !(regs[4]&1)&&regs[0]==expected&&regs[3]==expected;
}
static int rejected(WORD fn,WORD handle,WORD code)
{
    query(fn,handle,regs);
    return (regs[4]&1)&&regs[0]==code;
}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR line,int show)
{
    HFILE file;
    OFSTRUCT ofs;
    char data[]="DOS";
    int r=1,created=0;
    (void)a;(void)b;(void)line;(void)show;
    if(!info(1,0x0082)||!info(2,0x0082))return 1;
    if(!rejected(0x4400,0,6)||!rejected(0x4400,3,6)||
        !rejected(0x4400,4,6)||!err(6,0x0704,1))return 2;
    if(_lopen("DERRNONE/ABSENT.DAT",OF_READ)!=HFILE_ERROR||!err(3,0x0803,2))return 3;
    file=_lopen("DERR.TMP",OF_READ);
    if(file!=HFILE_ERROR){_lclose(file);return 4;}
    if(!err(2,0x0803,2)||!err(2,0x0803,2))return 5;
    query(0x3000,0,regs);
    if(!err(2,0x0803,2))return 6;
    if(_lopen("DERR.TMP",3)!=HFILE_ERROR||!err(12,0x0704,1))return 7;
    if(_lclose((HFILE)0x7fff)!=HFILE_ERROR||!err(6,0x0704,1))return 8;
    file=_lcreat("DERR.TMP",0);
    if(file==HFILE_ERROR)return 9;
    created=1;r=10;
    if(!info(file,0x0042)||!err(6,0x0704,1))goto done;
    r=11;
    if(_lwrite(file,data,3)!=3||!info(file,0x0002))goto done;
    {
        HFILE old=file;
        _lclose(file);file=HFILE_ERROR;
        r=12;
        if(!rejected(0x4400,(WORD)old,6)||!err(6,0x0704,1))goto done;
    }
    file=_lopen("DERR.TMP",OF_READ);
    r=13;
    if(file==HFILE_ERROR||!info(file,0x0042))goto done;
    r=14;
    if(_lwrite(file,data,3)!=HFILE_ERROR||!err(5,0x0303,1)||!info(file,0x0042))goto done;
    r=15;
    if(_lclose(file)!=0)goto done;
    file=HFILE_ERROR;
    if(!err(5,0x0303,1)||!rejected(0x4401,1,1)||!err(1,0x0704,1))goto done;
    r=16;
    if(!rejected(0x5900,1,1))goto done;
    r=0;
done:
    if(file!=HFILE_ERROR)_lclose(file);
    if(created&&OpenFile("DERR.TMP",&ofs,OF_DELETE)==HFILE_ERROR&&!r)r=17;
    return r;
}
