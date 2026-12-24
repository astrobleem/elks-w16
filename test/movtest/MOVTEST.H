#include <windows.h>
typedef unsigned (FAR PASCAL *STEPFN)(unsigned);
extern unsigned FAR PASCAL Outer(unsigned);
extern unsigned FAR PASCAL Inner(unsigned);
extern unsigned FAR PASCAL Idle(unsigned);
extern STEPFN volatile retained;
extern unsigned observations[16];
extern unsigned trace;
extern unsigned readcs(void);
#pragma aux readcs = "mov ax,cs" value [ax] modify exact [ax];
#define PTRSEG(p) ((unsigned)((unsigned long)(p)>>16))
#define PTROFF(p) ((unsigned)(unsigned long)(p))
