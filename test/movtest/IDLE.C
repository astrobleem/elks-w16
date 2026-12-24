#include "MOVTEST.H"
unsigned FAR PASCAL Idle(unsigned x)
{
    observations[8]=readcs();
    trace=trace*3+1;
    return x+17;
}
