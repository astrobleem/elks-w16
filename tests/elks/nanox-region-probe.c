#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include "nano-X.h"

static GR_PIXELVAL pixel(GR_WINDOW_ID w,int x,int y)
{
    GR_PIXELVAL p=255;
    GrReadArea(w,x,y,1,1,&p);
    return p;
}
int main(void)
{
    GR_WINDOW_ID w;
    GR_GC_ID g, clone;
    GR_REGION_ID full,hole,clip,empty;
    GR_RECT all={0,0,80,60},cut={20,16,24,18};
    GR_PIXELVAL olda,oldb,a,b;
    unsigned mask=0;
    int fd=open("/dev/ttyS0",O_RDWR);
    if(fd>=0){dup2(fd,1);dup2(fd,2);if(fd>2)close(fd);}
    printf("CLIP-PROBE\r\n");fflush(stdout);
    if(GrOpen()>=0){
        w=GrNewWindow(GR_ROOT_WINDOW_ID,100,100,80,60,0,GR_RGB(0,0,0),GR_RGB(0,0,0));
        GrMapWindow(w);
        g=GrNewGC();
        full=GrNewRegion();hole=GrNewRegion();clip=GrNewRegion();empty=GrNewRegion();
        if(full&&hole&&clip&&empty){
            GrSetGCForeground(g,GR_RGB(255,255,255));
            GrFillRect(w,g,0,0,80,60);
            olda=pixel(w,10,10);oldb=pixel(w,25,20);
            GrUnionRectWithRegion(full,&all);GrUnionRectWithRegion(hole,&cut);
            GrSubtractRegion(clip,full,hole);
            if(GrPointInRegion(clip,10,10)&&!GrPointInRegion(clip,25,20))mask|=1;
            GrSetGCRegion(g,clip);GrSetGCForeground(g,GR_RGB(0,0,0));
            GrFillRect(w,g,0,0,80,60);
            a=pixel(w,10,10);b=pixel(w,25,20);
            if(olda!=255&&oldb!=255&&a!=255&&b!=255&&olda==oldb&&a!=olda&&b==oldb)mask|=2;
            GrSetGCRegion(g,0);GrFillRect(w,g,0,0,80,60);
            if(a!=255&&pixel(w,25,20)==a)mask|=4;
            printf("CLIP-PIXELS before=%u/%u after=%u/%u\r\n",(unsigned)olda,(unsigned)oldb,(unsigned)a,(unsigned)b);
            /* Populate one window with white; keep color constant for the
             * next drawing sequence so no color change can invalidate the GC. */
            GrSetGCForeground(g,GR_RGB(255,255,255));
            GrFillRect(w,g,0,0,80,60);
            GrSetGCForeground(g,GR_RGB(0,0,0));
            GrSetGCRegion(g,full);
            GrFillRect(w,g,0,0,1,1);
            GrSetGCRegion(g,clip);
            GrFillRect(w,g,0,0,80,60);
            if(pixel(w,10,10)==a && pixel(w,25,20)==oldb)mask|=8;
            clone=GrCopyGC(g);
            if(clone){
                /* The clone must retain the old clip when the original GC
                 * is rebound. Restore a white background first. */
                GrSetGCRegion(g,0);
                GrSetGCForeground(g,GR_RGB(255,255,255));
                GrFillRect(w,g,0,0,80,60);
                GrFillRect(w,clone,0,0,80,60);
                if(pixel(w,10,10)==a&&pixel(w,25,20)==oldb)mask|=16;
                GrDestroyGC(clone);
            }
            GrSetGCRegion(g,0);
            GrSetGCForeground(g,GR_RGB(255,255,255));
            GrFillRect(w,g,0,0,80,60);
            GrSetGCForeground(g,GR_RGB(0,0,0));
            GrSetGCRegion(g,empty);
            GrFillRect(w,g,0,0,80,60);
            if(pixel(w,10,10)==olda&&pixel(w,25,20)==oldb)mask|=32;
            GrSetGCRegion(g,0);
            GrFillRect(w,g,0,0,80,60);
            if(pixel(w,25,20)==a)mask|=64;
            GrDestroyRegion(empty);
            GrDestroyRegion(clip);GrDestroyRegion(hole);GrDestroyRegion(full);
        }
        GrDestroyGC(g);GrDestroyWindow(w);GrClose();
    }
    printf("CLIP-RESULT=%u\r\nLEAN-DONE\r\n",mask);fflush(stdout);
    for(;;)sleep(100);
}
