#include "MOVTEST.H"
unsigned FAR PASCAL Outer(unsigned x)
{
    unsigned r;
    observations[3]=readcs();
    trace=trace*3+1;
    r=Inner(x+7);
    trace=trace*3+2;
    observations[4]=readcs();
    return r+9;
}
