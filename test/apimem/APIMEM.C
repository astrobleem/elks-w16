/* Conventional-memory witness: four simultaneous real global allocations.
 * No simulated backing, unallocated memory access, or borrowed segments. */
#include <windows.h>
#define BLOCKS 4
#define BYTES 20000
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    HGLOBAL h[BLOCKS]={0,0,0,0};
    BYTE FAR *p;
    int i,j,r=0;
    WORD k;
    (void)inst;(void)prev;(void)cmd;(void)show;
    for(i=0;i<BLOCKS;i++){
        h[i]=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT, BYTES);
        if(!h[i]){r=10+i;goto cleanup;}
        if(GlobalSize(h[i])<BYTES){r=20+i;goto cleanup;}
        p=(BYTE FAR*)GlobalLock(h[i]);
        if(!p){r=30+i;goto cleanup;}
        for(k=0;k<BYTES;k++)if(p[k]){r=40+i;break;}
        if(!r)for(k=0;k<BYTES;k++)p[k]=(BYTE)(k^(WORD)(i*37));
        GlobalUnlock(h[i]);
        if(r)goto cleanup;
    }
    for(i=0;i<BLOCKS;i++){
        p=(BYTE FAR*)GlobalLock(h[i]);
        if(!p){r=50+i;goto cleanup;}
        for(k=0;k<BYTES;k++)if(p[k]!=(BYTE)(k^(WORD)(i*37))){r=60+i;break;}
        GlobalUnlock(h[i]);
        if(r)goto cleanup;
    }
cleanup:
    for(j=BLOCKS-1;j>=0;j--)if(h[j]&&GlobalFree(h[j])&&!r)r=70+j;
    return r;
}
