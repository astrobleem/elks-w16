#include <windows.h>
int FAR PASCAL LibMain(HINSTANCE i,WORD d,WORD h,LPSTR cmd)
{(void)i;(void)d;(void)h;(void)cmd;return 1;}
static volatile int increment=1,scale=2;
int FAR PASCAL __export AddOne(int n){return n+increment;}
int FAR PASCAL __export DoubleIt(int n){return n*scale;}
int FAR PASCAL __export WEP(int n){(void)n;return 1;}
