#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
u32 k_GlobalAlloc(u16,u16),k_GlobalFree(u16,u16),k_GlobalReAlloc(u16,u16);
u32 u_OpenClipboard(u16,u16),u_CloseClipboard(u16,u16),u_EmptyClipboard(u16,u16);
u32 u_SetClipboardData(u16,u16),u_GetClipboardData(u16,u16),u_GetPriorityClipboardFormat(u16,u16);
u32 u_CountClipboardFormats(u16,u16),u_EnumClipboardFormats(u16,u16),u_IsClipboardFormatAvailable(u16,u16);
u32 u_RegisterClipboardFormat(u16,u16),u_GetClipboardFormatName(u16,u16);
u32 u_SetClipboardViewer(u16,u16),u_GetClipboardViewer(u16,u16),u_ChangeClipboardChain(u16,u16),u_GetClipboardOwner(u16,u16);
int gdi_clipboard(u16 h,u16 f,int release){(void)h;(void)f;(void)release;return 0;}
extern int host_live;
struct wnd {u16 hwnd,next;int draws,chain;};
static struct wnd windows[3]={{0x100,0,0,0},{0x102,0,0,0},{0x104,0,0,0}};
struct wnd *win_get(u16 h){int i;for(i=0;i<3;i++)if(windows[i].hwnd==h)return &windows[i];return 0;}
static u16 ss,ds;
static unsigned nmessages;
static u16 message_order[32];
static unsigned chain_response, nested_cleanup;
static unsigned render_calls,all_calls,destroy_notices,decline_render,allow_all,check_transition;
static u16 all_fmt;
static u16 alloc(u16 flags),openclip(u16 h),set(u16 f,u16 h),get(u16 f),available(u16 f);
static u16 give(u16 f){u16 h=alloc(2);u32 ptr;assert(h&&global_pointer(h,&ptr));wr16(ptr>>16,0,f);global_unlock(h);assert(set(f,h)==h);return h;}

u32 win_send(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
 assert(w&&nmessages<32);
 if(msg==0x0308){
  assert(wp==u_GetClipboardOwner(ss,0)&&!lp);
  message_order[nmessages++]=w->hwnd;w->draws++;
  wr16(ss,0,w->hwnd);assert(u_OpenClipboard(ss,0));assert(u_CloseClipboard(ss,0));
  if(w->next)win_send(win_get(w->next),msg,wp,lp);
 }else if(msg==0x030d){
  w->chain++;
  if(nested_cleanup==2){
   /* A nested removal cannot re-register either dying HWND. */
   wr16(ss,0,0x100);assert(!u_SetClipboardViewer(ss,0));
   wr16(ss,0,0x102);assert(!u_SetClipboardViewer(ss,0));
   assert(u_GetClipboardViewer(ss,0)==0x104);
  }
  if(w->next==wp){
   w->next=(u16)lp;
   if(nested_cleanup==1&&wp==0x100){
    nested_cleanup=2;clipboard_window_gone(w->hwnd);nested_cleanup=0;
   }
   return chain_response;
  }
  if(w->next)return win_send(win_get(w->next),msg,wp,lp);
 }else if(msg==0x0307){
  assert(!wp&&!lp&&w->hwnd==u_GetClipboardOwner(ss,0));destroy_notices++;
  if(check_transition){assert(!u_EmptyClipboard(ss,0)&&!u_CloseClipboard(ss,0)&&!openclip(w->hwnd));}
 }else if(msg==0x0305){
  u16 h;u32 ptr;
  assert(!lp&&w->hwnd==u_GetClipboardOwner(ss,0)&&available(wp));render_calls++;
  assert(!get(wp)&&!openclip(w->hwnd)&&!u_CloseClipboard(ss,0)&&!u_EmptyClipboard(ss,0));
  h=alloc(2);assert(h&&global_pointer(h,&ptr));assert(!set(wp,h));global_unlock(h);
  assert(!set(wp==1?7:1,h)&&!global_free(h));
  if(decline_render){decline_render=0;return 0;}
  give(wp);
 }else if(msg==0x0306){
  assert(!wp&&!lp&&w->hwnd==u_GetClipboardOwner(ss,0));all_calls++;
  if(allow_all){assert(openclip(w->hwnd));give(all_fmt);assert(u_CloseClipboard(ss,0));}
 }else assert(!"unexpected message");
 return 0;
}

static u16 alloc(u16 flags){wr32(ss,0,32);wr16(ss,4,flags);return k_GlobalAlloc(ss,0);}
static u16 openclip(u16 h){wr16(ss,0,h);return u_OpenClipboard(ss,0);}
static u16 set(u16 f,u16 h){wr16(ss,0,h);wr16(ss,2,f);return u_SetClipboardData(ss,0);}
static u16 get(u16 f){wr16(ss,0,f);return u_GetClipboardData(ss,0);}
static u16 nextformat(u16 f){wr16(ss,0,f);return u_EnumClipboardFormats(ss,0);}
static u16 available(u16 f){wr16(ss,0,f);return u_IsClipboardFormatAvailable(ss,0);}
static u16 priority(u16 first,u16 second){wr16(ds,0,first);wr16(ds,2,second);wr16(ss,0,2);wr16(ss,2,0);wr16(ss,4,ds);return u_GetPriorityClipboardFormat(ss,0);}
static u16 regname(const char *s){fcopy_out(ds,0,s,strlen(s)+1);wr16(ss,0,0);wr16(ss,2,ds);return u_RegisterClipboardFormat(ss,0);}
static u16 clipname(u16 f,u16 off,u16 n){wr16(ss,0,n);wr16(ss,2,off);wr16(ss,4,ds);wr16(ss,6,f);return u_GetClipboardFormatName(ss,0);}
static u16 viewer(u16 h){wr16(ss,0,h);return u_SetClipboardViewer(ss,0);}
static u16 unviewer(u16 h,u16 next){wr16(ss,2,h);wr16(ss,0,next);return u_ChangeClipboardChain(ss,0);}
static void viewer_test(void)
{
 u16 h;unsigned before;int a,b;
 assert(!u_GetClipboardViewer(ss,0)&&!viewer(0xdead));
 windows[0].next=viewer(0x100);assert(!windows[0].next&&u_GetClipboardViewer(ss,0)==0x100);
 windows[1].next=viewer(0x102);assert(windows[1].next==0x100&&u_GetClipboardViewer(ss,0)==0x102);
 assert(windows[0].draws==1&&windows[1].draws==1);
 before=nmessages;assert(viewer(0x102)==0x100&&nmessages==before);
 a=windows[0].draws;b=windows[1].draws;
 assert(openclip(0x100));assert(u_EmptyClipboard(ss,0));h=alloc(2);assert(set(1,h)==h);
 assert(windows[0].draws==a&&windows[1].draws==b);
 assert(u_CloseClipboard(ss,0));assert(windows[0].draws==a+1&&windows[1].draws==b+1);
 assert(message_order[before]==0x102&&message_order[before+1]==0x100);
 before=nmessages;assert(openclip(0x100)&&u_CloseClipboard(ss,0)&&nmessages==before);
 assert(!unviewer(0x100,0x104)&&windows[1].next==0x100);
 /* Win3 returns the callback result even for a successful non-head unlink. */
 assert(!unviewer(0x100,0)&&!windows[1].next&&windows[1].chain==1);
 assert(u_GetClipboardViewer(ss,0)==0x102);
 wr8(ds,0,'a');assert(clipboard_copy_text(0x100,ds,0,1)&&nmessages==before);
 clipboard_notify_text();assert(nmessages==before+1&&message_order[before]==0x102);
 /* Forgotten viewers cannot survive HWND destruction/reuse. */
 clipboard_window_gone(0x102);assert(!u_GetClipboardViewer(ss,0)&&!unviewer(0x102,0));
 assert(!viewer(0x104)&&u_GetClipboardViewer(ss,0)==0x104);
 assert(unviewer(0x104,0)&&!u_GetClipboardViewer(ss,0)&&!unviewer(0x104,0));
 windows[0].next=viewer(0x100);windows[1].next=viewer(0x102);
 chain_response=7;assert(unviewer(0x100,0)==7&&!windows[1].next);
 assert(unviewer(0x102,0)==1);chain_response=0;
 windows[0].next=viewer(0x100);windows[1].next=viewer(0x102);windows[2].next=viewer(0x104);
 nested_cleanup=1;clipboard_window_gone(0x100);
 assert(nested_cleanup==0&&u_GetClipboardViewer(ss,0)==0x104&&!windows[2].next);
 assert(!unviewer(0x100,0)&&!unviewer(0x102,0)&&unviewer(0x104,0));
 assert(!u_GetClipboardViewer(ss,0));
 clipboard_shutdown();
 puts("Task-local clipboard viewer: registration, commit timing, chain forwarding, removal and live-handle cleanup passed");
}
static void delayed_test(void)
{
 u16 h,k,fmt;u32 ptr;unsigned before,nd;
 nmessages=0;render_calls=all_calls=destroy_notices=0;
 windows[2].next=viewer(0x104);assert(!windows[2].next&&nmessages==1);
 assert(openclip(0x100)&&u_EmptyClipboard(ss,0));
 assert(!set(1,0)&&available(1)&&u_CountClipboardFormats(ss,0)==1);
 assert(!set(7,0)&&available(7)&&u_CountClipboardFormats(ss,0)==2);
 assert(!set(8,0)&&!available(8)&&!set(0xdead,0));
 assert(!set(1,0)&&u_CountClipboardFormats(ss,0)==2&&nextformat(0)==1&&nextformat(1)==7&&!nextformat(7));
 assert(priority(7,1)==7&&nmessages==1&&u_CloseClipboard(ss,0)&&nmessages==2);
 assert(openclip(0x104));h=get(1);assert(h&&render_calls==1&&get(1)==h&&render_calls==1);
 assert(global_pointer(h,&ptr)&&rd16(ptr>>16,0)==1);global_unlock(h);
 assert(global_free(h)==h&&u_CloseClipboard(ss,0)&&nmessages==2);
 allow_all=1;all_fmt=7;clipboard_owner_destroying(0x100);
 assert(!u_GetClipboardOwner(ss,0)&&all_calls==1&&nmessages==3);
 assert(openclip(0x104)&&get(1)==h&&(k=get(7))!=0&&render_calls==1);
 assert(global_pointer(k,&ptr)&&rd16(ptr>>16,0)==7);global_unlock(k);
 assert(u_CloseClipboard(ss,0)&&u_CountClipboardFormats(ss,0)==2);
 assert(openclip(0x102)&&u_EmptyClipboard(ss,0)&&!global_size(h)&&!global_size(k));
 fmt=regname("Delayed retry");assert(fmt&&!set(fmt,0)&&available(fmt)&&u_CloseClipboard(ss,0));
 before=nmessages;decline_render=1;assert(openclip(0x104)&&!get(fmt)&&available(fmt)&&render_calls==2);
 h=get(fmt);assert(h&&render_calls==3&&get(fmt)==h&&render_calls==3);
 assert(u_CloseClipboard(ss,0)&&nmessages==before);
 nd=destroy_notices;check_transition=1;
 assert(openclip(0x104)&&u_EmptyClipboard(ss,0)&&destroy_notices==nd+1&&!global_size(h));
 assert(u_GetClipboardOwner(ss,0)==0x104&&!u_CountClipboardFormats(ss,0));assert(u_CloseClipboard(ss,0));
 assert(openclip(0x102)&&u_EmptyClipboard(ss,0)&&destroy_notices==nd+2);
 check_transition=0;assert(!set(1,0)&&u_CloseClipboard(ss,0));
 allow_all=0;before=nmessages;clipboard_owner_destroying(0x102);
 assert(!u_GetClipboardOwner(ss,0)&&all_calls==2&&nmessages==before+1&&!available(1));
 assert(openclip(0x104)&&!get(1)&&!u_CountClipboardFormats(ss,0)&&u_CloseClipboard(ss,0));
 assert(unviewer(0x104,0)&&!u_GetClipboardViewer(ss,0));clipboard_shutdown();
 puts("Delayed clipboard: registered/standard formats, exact owner callbacks, retry/cache, render-all, empty and ownership cleanup passed");
}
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
 viewer_test();delayed_test();
 wr16(ss,0,fixed);assert(!k_GlobalFree(ss,0));global_shutdown();seg_free(ss);seg_free(ds);assert(!host_live);
 puts("Actual clipboard availability, priority ordering, movable ownership, replacement and cleanup passed");return 0;
}
