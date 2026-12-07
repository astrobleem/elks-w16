/* Single-task clipboard: movable globals and owned bitmap/palette objects.
 * Private and delayed-rendering formats are refused.
 * No system desktop clipboard bridge or implicit format conversion. */
#include "w16.h"
struct wnd;
extern struct wnd *win_get(u16 hwnd);
#define CLIP_FORMATS 5
static const u16 formats[CLIP_FORMATS]={1,7,8,2,9};
static u16 handles[CLIP_FORMATS],opened_by,owner;
/* Entries are enumerated in insertion order, not by numeric format. */
static u8 opened, order[CLIP_FORMATS], count;
static int format_slot(u16 format)
{unsigned i;for(i=0;i<CLIP_FORMATS;i++)if(formats[i]==format)return i;return -1;}
int clipboard_owns_gdi(u16 h)
{return h&&(handles[3]==h||handles[4]==h);}
static int releasable(int i)
{return !handles[i]||i<3||gdi_clipboard(handles[i],formats[i],0);}
static void release_slot(int i)
{
 if(handles[i]){
  if(i<3)global_clipboard_release(handles[i]);
  else gdi_clipboard(handles[i],formats[i],1);
 }
 handles[i]=0;
}
/* GDI teardown already freed its objects; invalid releases are harmless. */
void clipboard_shutdown(void)
{
 unsigned i;for(i=0;i<CLIP_FORMATS;i++){
  release_slot(i);
 }
 opened=count=0;opened_by=owner=0;
}
/* Built-in EDIT's operations use the same clipboard and ownership as USER
 * calls. Do not clear existing data until a complete replacement exists. */
int clipboard_copy_text(u16 hwnd,u16 seg,u16 off,u16 len)
{
 u16 h,n,done=0;u32 ptr;u8 buf[64];unsigned i;
 if(opened||!hwnd||!win_get(hwnd)||len>0xffefu||
    (u32)off+len>0x10000UL||((u32)seg<<4)+off+len>0x100000UL)return 0;
 for(i=0;i<CLIP_FORMATS;i++)if(!releasable(i))return 0;
 h=global_alloc((u32)len+1,2);
 if(!h)return 0;
 if(!global_pointer(h,&ptr)||!ptr){global_free(h);return 0;}
 while(done<len){
  n=len-done;if(n>sizeof(buf))n=sizeof(buf);
  fcopy_in(buf,seg,off+done,n);fcopy_out((u16)(ptr>>16),done,buf,n);
  done+=n;
 }
 wr8((u16)(ptr>>16),len,0);
 global_unlock(h);
 if(!global_clipboard_take(h)){global_free(h);return 0;}
 for(i=0;i<CLIP_FORMATS;i++)release_slot(i);
 owner=hwnd;handles[0]=h;order[0]=0;count=1;
 return 1;
}

u16 clipboard_lock_text(u16 *seg,u16 *capacity)
{
 u32 p;u16 h=handles[0];
 if(opened||!h||!global_pointer(h,&p)||!p)return 0;
 *seg=(u16)(p>>16);*capacity=(u16)global_size(h);
 return h; /* release with GlobalUnlock after use */
}

void clipboard_window_gone(u16 hwnd)
{
 if(owner==hwnd)owner=0; /* CF_TEXT stays on the clipboard */
 if(opened_by==hwnd){opened=0;opened_by=0;}
}

u32 u_GetClipboardOwner(u16 ss,u16 ap)
{
 (void)ss;(void)ap;
 return owner&&win_get(owner)?owner:0;
}
u32 u_OpenClipboard(u16 ss,u16 ap)
{
 if(opened||(AW(0)&&!win_get(AW(0))))return 0;
 opened=1;opened_by=AW(0);return 1;
}
u32 u_CloseClipboard(u16 ss,u16 ap)
{
 (void)ss;(void)ap;if(!opened)return 0;
 opened=0;opened_by=0;return 1;
}
u32 u_EmptyClipboard(u16 ss,u16 ap)
{
 unsigned i;(void)ss;(void)ap;if(!opened)return 0;
 for(i=0;i<CLIP_FORMATS;i++)if(!releasable(i))return 0;
 for(i=0;i<CLIP_FORMATS;i++){
  release_slot(i);
 }
 count=0;owner=opened_by;return 1;
}
u32 u_SetClipboardData(u16 ss,u16 ap)
{
 u16 h=AW(0);int i=format_slot(AW(2));
 if(!opened||!owner||i<0||!h)return 0;
 if(handles[i]==h)return h;
 if(!releasable(i))return 0;
 if(i<3){if(!global_clipboard_take(h))return 0;}
 else if(clipboard_owns_gdi(h)||!gdi_clipboard(h,formats[i],0))return 0;
 if(!handles[i])order[count++]=i;
 release_slot(i);
 handles[i]=h;return h;
}
u32 u_GetClipboardData(u16 ss,u16 ap)
{
 int i=format_slot(AW(0));return opened&&i>=0?handles[i]:0;
}
u32 u_CountClipboardFormats(u16 ss,u16 ap)
{
 (void)ss;(void)ap;return count;
}

u32 u_EnumClipboardFormats(u16 ss,u16 ap)
{
 u16 previous;unsigned i;
 if(!opened||!count||ap>0xfffeu)return 0;
 previous=AW(0);
 if(!previous)return formats[order[0]];
 for(i=1;i<count;i++)
  if(formats[order[i-1]]==previous)return formats[order[i]];
 return 0;
}

u32 u_IsClipboardFormatAvailable(u16 ss,u16 ap)
{
 int i;
 if(ap>0xfffeu)return 0;
 i=format_slot(AW(0));
 return i>=0&&handles[i]!=0;
}

u32 u_GetPriorityClipboardFormat(u16 ss,u16 ap)
{
 u16 count=AW(0),off=AW(2),seg=AW(4),j;int i,any=0;
 for(i=0;i<CLIP_FORMATS;i++)if(handles[i])any=1;
 if(!any)return 0;
 if(!count||count>256||(!off&&!seg)||(u32)off+count*2UL>65536UL||((u32)seg<<4)+off+count*2UL>0x100000UL)return 0xffff;
 for(j=0;j<count;j++){u16 f=rd16(seg,off+j*2);i=format_slot(f);if(i>=0&&handles[i])return f;}
 return 0xffff;
}
