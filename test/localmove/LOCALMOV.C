#include <windows.h>
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int s)
{
 HLOCAL info,neighbor;
 unsigned char NEAR *old,*ptr;
 unsigned i;
 (void)h;(void)p;(void)l;(void)s;
 info=LocalAlloc(LMEM_MOVEABLE,80);
 neighbor=LocalAlloc(LMEM_FIXED|LMEM_ZEROINIT,500);
 if(!info||!neighbor)return 1;
 old=LocalLock(info);
 if(!old)return 2;
 for(i=0;i<80;i++)old[i]=0x5a;
 LocalUnlock(info);
 if(LocalReAlloc(info,108,LMEM_MOVEABLE|LMEM_ZEROINIT)!=info)return 3;
 ptr=LocalLock(info);
 if(!ptr || LocalSize(info)<108)return 4;
 for(i=0;i<80;i++)if(ptr[i]!=0x5a)return 5;
 for(;i<108;i++)if(ptr[i])return 6;
 LocalUnlock(info);
 if(LocalReAlloc(info,0,LMEM_MOVEABLE)!=info)return 7;
 if(LocalLock(info)||LocalSize(info))return 8;
 if(LocalReAlloc(info,108,LMEM_MOVEABLE|LMEM_ZEROINIT)!=info)return 9;
 ptr=LocalLock(info);
 if(!ptr||LocalSize(info)<108)return 10;
 for(i=0;i<108;i++)if(ptr[i])return 11;
 LocalUnlock(info);
 ptr=LocalLock(neighbor);
 if(!ptr)return 12;
 for(i=0;i<500;i++)if(ptr[i])return 13;
 LocalUnlock(neighbor);
 if(LocalFree(info)||LocalFree(neighbor))return 14;
 return 0;
}
