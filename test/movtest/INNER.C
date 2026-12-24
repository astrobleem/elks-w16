#include "MOVTEST.H"
unsigned FAR PASCAL Inner(unsigned x)
{
    unsigned r;
    observations[5]=readcs();
    trace=trace*3+1;
    /* Both Outer and Inner still have live far returns. */
    GlobalCompact(0UL);
    observations[6]=readcs();
    r=retained(x+11);
    trace=trace*3+2;
    observations[7]=readcs();
    return r+13;
}
