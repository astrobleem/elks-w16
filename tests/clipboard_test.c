#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
u32 k_GlobalAlloc(u16,u16),k_GlobalFree(u16,u16),k_GlobalReAlloc(u16,u16);
u32 u_OpenClipboard(u16,u16),u_CloseClipboard(u16,u16),u_EmptyClipboard(u16,u16);
u32 u_SetClipboardData(u16,u16),u_GetClipboardData(u16,u16),u_GetPriorityClipboardFormat(u16,u16);
u32 u_CountClipboardFormats(u16,u16),u_EnumClipboardFormats(u16,u16),u_IsClipboardFormatAvailable(u16,u16);
u32 u_RegisterClipboardFormat(u16,u16),u_GetClipboardFormatName(u16,u16);
int gdi_clipboard(u16 h,u16 f,int release){(void)h;(void)f;(void)release;return 0;}
extern int host_live;
struct wnd {int used;};static struct wnd window;
struct wnd *win_get(u16 h){return h==0x100?&window:0;}
static u16 ss,ds;
static u16 alloc(u16 flags){wr32(ss,0,32);wr16(ss,4,flags);return k_GlobalAlloc(ss,0);}
static u16 openclip(u16 h){wr16(ss,0,h);return u_OpenClipboard(ss,0);}
static u16 set(u16 f,u16 h){wr16(ss,0,h);wr16(ss,2,f);return u_SetClipboardData(ss,0);}
static u16 get(u16 f){wr16(ss,0,f);return u_GetClipboardData(ss,0);}
static u16 nextformat(u16 f){wr16(ss,0,f);return u_EnumClipboardFormats(ss,0);}
static u16 available(u16 f){wr16(ss,0,f);return u_IsClipboardFormatAvailable(ss,0);}
static u16 priority(u16 first,u16 second){wr16(ds,0,first);wr16(ds,2,second);wr16(ss,0,2);wr16(ss,2,0);wr16(ss,4,ds);return u_GetPriorityClipboardFormat(ss,0);}
static u16 regname(const char *s){fcopy_out(ds,0,s,strlen(s)+1);wr16(ss,0,0);wr16(ss,2,ds);return u_RegisterClipboardFormat(ss,0);}
static u16 clipname(u16 f,u16 off,u16 n){wr16(ss,0,n);wr16(ss,2,off);wr16(ss,4,ds);wr16(ss,6,f);return u_GetClipboardFormatName(ss,0);}
int main(void)
{
 u16 h,n,fixed;u32 ptr;
 assert(!seg_alloc(16,&ss)&&!seg_alloc(16,&ds));
 assert(!u_EmptyClipboard(ss,0)&&!u_CloseClipboard(ss,0));
 assert(!u_CountClipboardFormats(ss,0)&&!nextformat(0)&&!available(8));
 assert(priority(8,2)==0);h=alloc(2);fixed=alloc(0);
 assert(!set(8,h)&&!get(8));assert(!openclip(0xdead));
 assert(openclip(0)&&!openclip(0));assert(u_EmptyClipboard(ss,0));assert(!set(8,h));assert(u_CloseClipboard(ss,0));
 assert(openclip(0x100)&&u_EmptyClipboard(ss,0));assert(!set(8,fixed)&&!set(2,h)&&!set(0xc000,h)&&!set(8,0));
 assert(global_pointer(h,&ptr));wr32(ptr>>16,0,0x12345678);assert(!set(8,h));global_unlock(h);
 assert(set(8,h)==h&&get(8)==h&&set(8,h)==h);assert(!set(1,h));
 wr16(ss,0,h);assert(k_GlobalFree(ss,0)==h);
 wr16(ss,0,2);wr32(ss,2,64);wr16(ss,6,h);assert(!k_GlobalReAlloc(ss,0));
 assert(u_CloseClipboard(ss,0));assert(!get(8));assert(priority(2,8)==8&&priority(7,1)==0xffff);
 assert(openclip(0x100));assert(global_pointer(get(8),&ptr)&&rd32(ptr>>16,0)==0x12345678);global_unlock(h);
 n=alloc(2);assert(set(8,n)==n&&!global_size(h));assert(priority(8,1)==8);
 h=alloc(2);assert(set(1,h)==h&&priority(1,8)==1&&priority(8,1)==8);
 assert(u_CountClipboardFormats(ss,0)==2&&nextformat(0)==8&&nextformat(8)==1);
 assert(!nextformat(1)&&!nextformat(7)&&available(8)&&available(1)&&!available(7));
 assert(u_CloseClipboard(ss,0)&&!nextformat(0)&&available(8)&&u_CountClipboardFormats(ss,0)==2);
 assert(openclip(0x100));
 assert(u_EmptyClipboard(ss,0)&&!global_size(h)&&!global_size(n)&&!nextformat(0)&&!available(8));assert(!priority(8,1));
 {
  u16 id=regname("W16 Named"),other,x,y,j;char s[256];
  assert(id==0xc000&&regname("w16 named")==id);
  other=regname("\xc4" "X");assert(other==0xc001&&regname("\xe4" "x")==other);
  wr8(ds,68,0x7f);assert(clipname(id,64,4)==3&&rd8(ds,64)=='W'&&rd8(ds,65)=='1'&&rd8(ds,66)=='6'&&!rd8(ds,67)&&rd8(ds,68)==0x7f);
  assert(clipname(id,64,32)==9);fcopy_in(s,ds,64,10);assert(!strcmp(s,"W16 Named"));
  wr8(ds,64,0x44);assert(!clipname(1,64,8)&&rd8(ds,64)==0x44&&!clipname(0xc100,64,8)&&!clipname(id,0,0)&&!clipname(id,0,0xffff));
  memset(s,'X',255);s[255]=0;assert(regname(s)==0xc002&&clipname(0xc002,0,256)==255&&rd8(ds,254)=='X'&&!rd8(ds,255));
  memset(s,'Q',256);fcopy_out(ds,0,s,256);wr16(ss,0,0);wr16(ss,2,ds);assert(!u_RegisterClipboardFormat(ss,0));
  wr16(ss,0,0);wr16(ss,2,0);assert(!u_RegisterClipboardFormat(ss,0));
  for(j=3;j<8;j++){s[0]='N';s[1]='0'+j;s[2]=0;assert(regname(s)==0xc000+j);}
  assert(!regname("Overflow")&&regname("W16 Named")==id);
  x=alloc(2);assert(global_pointer(x,&ptr));wr32(ptr>>16,0,0x87654321);assert(!set(id,x));global_unlock(x);
  assert(set(id,x)==x&&get(id)==x&&!set(other,x)&&available(id));
  y=alloc(2);assert(global_pointer(y,&ptr));wr32(ptr>>16,0,0xabcdef01);global_unlock(y);
  assert(set(id,y)==y&&!global_size(x));x=alloc(2);assert(set(1,x)==x);
  assert(u_CountClipboardFormats(ss,0)==2&&nextformat(0)==id&&nextformat(id)==1&&!nextformat(1)&&priority(1,id)==1&&priority(id,1)==id);
  assert(u_CloseClipboard(ss,0)&&!get(id)&&available(id)&&clipname(id,64,32)==9);
  assert(openclip(0x100)&&get(id)==y&&global_pointer(y,&ptr)&&rd32(ptr>>16,0)==0xabcdef01);global_unlock(y);
  assert(u_EmptyClipboard(ss,0)&&!global_size(x)&&!global_size(y)&&!available(id)&&regname("W16 Named")==id&&clipname(id,64,32)==9);
 }
 h=alloc(2);assert(set(7,h)==h);assert(u_CloseClipboard(ss,0));clipboard_shutdown();assert(!global_size(h)&&!priority(7,1));
 assert(!clipname(0xc000,64,32));
 wr16(ss,0,fixed);assert(!k_GlobalFree(ss,0));global_shutdown();seg_free(ss);seg_free(ds);assert(!host_live);
 puts("Actual clipboard availability, priority ordering, movable ownership, replacement and cleanup passed");return 0;
}
