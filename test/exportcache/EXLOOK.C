/* Real dynamic DLL exports, alias and ordinal calls, not an imitation DLL. */
#include <windows.h>
typedef int (FAR PASCAL *NumberFn)(int);
extern int FAR PASCAL ImportOne(int);
extern int FAR PASCAL ImportDouble(int);
static int check(void)
{
 HINSTANCE lib;FARPROC one,alias,ord,doub,aliasord,doubleord;int r=0;
 if(ImportOne(30)!=31||ImportDouble(12)!=24)return 5;
 lib=LoadLibrary("EXPDLL.DLL");if(lib<32)return 1;
 one=GetProcAddress(lib,"ADDONE");alias=GetProcAddress(lib,"PLUSONE");
 ord=GetProcAddress(lib,(LPCSTR)1UL);doub=GetProcAddress(lib,"DOUBLEIT");
 aliasord=GetProcAddress(lib,(LPCSTR)3UL);doubleord=GetProcAddress(lib,(LPCSTR)4UL);
 /* Different exported ordinals can have distinct movable-entry stubs even
    when they resolve to the same function. Test each callable entry. */
 if(!one)r=21;else if(!alias)r=22;else if(!ord)r=23;else if(!doub)r=24;
 else if(!aliasord)r=25;else if(!doubleord)r=26;
 else if(one!=ord)r=27;else if(alias!=aliasord)r=28;else if(doub!=doubleord)r=29;
 else if(((NumberFn)one)(27)!=28||((NumberFn)ord)(30)!=31||
    ((NumberFn)alias)(-4)!=-3||((NumberFn)aliasord)(-5)!=-4||
    ((NumberFn)doub)(11)!=22||((NumberFn)doubleord)(12)!=24)r=3;
 else if(GetProcAddress(lib,"MISSING")||GetProcAddress(lib,(LPCSTR)2UL)||GetProcAddress(lib,(LPCSTR)999UL))r=4;
 FreeLibrary(lib);return r;
}
int PASCAL WinMain(HINSTANCE a,HINSTANCE b,LPSTR l,int n)
{
 int r=check();HFILE f;
 (void)a;(void)b;(void)l;(void)n;
 f=_lcreat("EXREF.DAT",0);
 if(f==HFILE_ERROR)return 6;
 if(_lwrite(f,(LPCSTR)&r,2)!=2){_lclose(f);return 7;}
 if(_lclose(f)==HFILE_ERROR)return 8;
 return r;
}
