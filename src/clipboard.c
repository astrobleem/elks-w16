/* Single-task clipboard: movable globals and owned bitmap/palette objects.
 * Bounded registered names use owned movable globals. Delayed text/OEM
 * and registered global formats use the live task-local owner procedure.
 * Numeric private and unimplemented delayed object formats are refused.
 * No system desktop clipboard bridge or implicit format conversion. */
#include "w16.h"
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define u_GetClipboardOwner w16_overlay_u_GetClipboardOwner
#define u_SetClipboardViewer w16_overlay_u_SetClipboardViewer
#define u_GetClipboardViewer w16_overlay_u_GetClipboardViewer
#define u_ChangeClipboardChain w16_overlay_u_ChangeClipboardChain
#define u_OpenClipboard w16_overlay_u_OpenClipboard
#define u_CloseClipboard w16_overlay_u_CloseClipboard
#define u_EmptyClipboard w16_overlay_u_EmptyClipboard
#define u_SetClipboardData w16_overlay_u_SetClipboardData
#define u_GetClipboardData w16_overlay_u_GetClipboardData
#define u_CountClipboardFormats w16_overlay_u_CountClipboardFormats
#define u_EnumClipboardFormats w16_overlay_u_EnumClipboardFormats
#define u_IsClipboardFormatAvailable w16_overlay_u_IsClipboardFormatAvailable
#define u_GetPriorityClipboardFormat w16_overlay_u_GetPriorityClipboardFormat
#define u_RegisterClipboardFormat w16_overlay_u_RegisterClipboardFormat
#define u_GetClipboardFormatName w16_overlay_u_GetClipboardFormatName
#endif
#include <stdlib.h>
#include <string.h>
struct wnd;
extern struct wnd *win_get(u16 hwnd);
extern u32 win_send(struct wnd *w,u16 msg,u16 wp,u32 lp);
#define CLIP_RENDER_FORMAT 0x0305u
#define CLIP_RENDER_ALL 0x0306u
#define CLIP_DESTROY 0x0307u
#define CLIP_DRAW 0x0308u
#define CLIP_CHAIN 0x030du
#define CLIP_FIXED 5
#define CLIP_NAMED 8
#define CLIP_FORMATS (CLIP_FIXED+CLIP_NAMED)
#define CLIP_NAME_BASE 0xc000u
#define CLIP_NAME_MAX 255
static const u16 formats[CLIP_FIXED]={1,7,8,2,9};
static char *names[CLIP_NAMED];
static u16 handles[CLIP_FORMATS],opened_by,owner;
/* Entries are enumerated in insertion order, not by numeric format. */
static u8 opened, order[CLIP_FORMATS], count,changed;
/* One bit per existing supported format, separate from owned handles. */
static u16 pending,render_owner,render_all_owner;
static u8 render_slot,emptying;
static u16 slot_bit(int i){return (u16)(1u<<i);}
static int slot_pending(int i){return !!(pending&slot_bit(i));}
static int slot_present(int i){return handles[i]||slot_pending(i);}
static int delayable(int i){return i==0||i==1||i>=CLIP_FIXED;}
/* Only windows belonging to the existing single-task W16 clipboard can be
 * viewers. Allocate each link on demand; no host clipboard integration. */
struct clip_viewer { u16 hwnd; struct clip_viewer *next; };
static struct clip_viewer *viewers;
/* A viewer may destroy another window synchronously during a notification.
 * Keep all in-progress destruction identities out of the chain until their
 * callbacks return; a recycled HWND cannot inherit a stale link. */
struct clip_gone { u16 hwnd; struct clip_gone *prev; };
static struct clip_gone *destroying_viewers;
static int viewer_destroying(u16 hwnd)
{
 struct clip_gone *g;
 for(g=destroying_viewers;g;g=g->prev)if(g->hwnd==hwnd)return 1;
 return 0;
}
static u16 viewer_head(void){return viewers?viewers->hwnd:0;}
static struct clip_viewer **viewer_link(u16 hwnd)
{
 struct clip_viewer **link=&viewers;
 while(*link&&(*link)->hwnd!=hwnd)link=&(*link)->next;
 return link;
}
static u16 viewer_send(u16 hwnd,u16 msg,u16 wp,u16 next)
{
 struct wnd *w=hwnd?win_get(hwnd):0;
 return w?(u16)win_send(w,msg,wp,(u32)next):0;
}
/* Genuine Win3 supplies the current clipboard owner in wParam. */
static void viewer_draw_to(u16 hwnd)
{viewer_send(hwnd,CLIP_DRAW,owner&&win_get(owner)?owner:0,0);}
static void viewer_draw(void){viewer_draw_to(viewer_head());}
static u16 viewer_remove(u16 hwnd,u16 next,int check_next)
{
 struct clip_viewer **link=viewer_link(hwnd),*node=*link;
 u16 following;int notify;
 if(!node)return 0;
 following=node->next?node->next->hwnd:0;
 if(check_next&&following!=next)return 0;
 notify=link!=&viewers;
 *link=node->next;free(node);
 /* Commit first: WM_CHANGECBCHAIN may synchronously call viewer APIs.
  * The recipient is responsible for forwarding, as with WM_DRAWCLIPBOARD. */
 /* Win16 returns the receiving procedure's result for a non-head removal. */
 if(notify)return viewer_send(viewer_head(),CLIP_CHAIN,hwnd,following);
 return 1;
}
u32 u_SetClipboardViewer(u16 ss,u16 ap)
{
 struct clip_viewer **link,*node;u16 hwnd,prev;
 if(ap>0xfffeu||!(hwnd=AW(0))||viewer_destroying(hwnd)||!win_get(hwnd))return 0;
 link=viewer_link(hwnd);
 if(*link)return (*link)->next?(*link)->next->hwnd:0; /* never duplicate/cycle */
 if(!(node=malloc(sizeof(*node))))return 0;
 prev=viewer_head();node->hwnd=hwnd;node->next=viewers;viewers=node;
 viewer_draw_to(hwnd);
 return prev;
}
u32 u_GetClipboardViewer(u16 ss,u16 ap)
{(void)ss;(void)ap;return viewer_head();}
u32 u_ChangeClipboardChain(u16 ss,u16 ap)
{return ap<=0xfffcu?viewer_remove(AW(2),AW(0),1):0;}

static u16 format_id(int i)
{return i<CLIP_FIXED?formats[i]:(u16)(CLIP_NAME_BASE+i-CLIP_FIXED);}
static int format_slot(u16 f)
{
 unsigned i;
 for(i=0;i<CLIP_FIXED;i++)if(formats[i]==f)return i;
 if(f>=CLIP_NAME_BASE&&f<CLIP_NAME_BASE+CLIP_NAMED&&names[f-CLIP_NAME_BASE])return (int)(CLIP_FIXED+f-CLIP_NAME_BASE);
 return -1;
}
static int clip_global(int i){return i<3||i>=CLIP_FIXED;}
int clipboard_owns_gdi(u16 h)
{return h&&(handles[3]==h||handles[4]==h);}
static int releasable(int i)
{return !handles[i]||clip_global(i)||gdi_clipboard(handles[i],format_id(i),0);}
static void release_slot(int i)
{
 if(handles[i]){
  if(clip_global(i))global_clipboard_release(handles[i]);
  else gdi_clipboard(handles[i],format_id(i),1);
 }
 handles[i]=0;pending&=(u16)~slot_bit(i);
}
/* GDI teardown already freed its objects; invalid releases are harmless. */
void clipboard_shutdown(void)
{
 unsigned i;for(i=0;i<CLIP_FORMATS;i++){
  release_slot(i);
 }
 for(i=0;i<CLIP_NAMED;i++){free(names[i]);names[i]=0;}
 while(viewers){struct clip_viewer *next=viewers->next;free(viewers);viewers=next;}
 opened=count=changed=render_slot=emptying=0;
 opened_by=owner=pending=render_owner=render_all_owner=0;destroying_viewers=0;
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
/* EDIT must finish using its live window/buffer before a synchronous viewer
 * callback can modify or destroy it. The copy itself is already committed. */
void clipboard_notify_text(void){viewer_draw();}

u16 clipboard_lock_text(u16 *seg,u16 *capacity)
{
 u32 p;u16 h=handles[0];
 if(opened||!h||!global_pointer(h,&p)||!p)return 0;
 *seg=(u16)(p>>16);*capacity=(u16)global_size(h);
 return h; /* release with GlobalUnlock after use */
}

/* Genuine Win3 asks the still-live owner to render pending formats before
 * WM_DESTROY, then forgets the owner but keeps already owned clipboard data. */
void clipboard_owner_destroying(u16 hwnd)
{
 unsigned i,kept=0;u16 previous;int removed=0;
 if(!hwnd||owner!=hwnd)return;
 if(pending&&!render_slot&&!emptying&&render_all_owner!=hwnd){
  previous=render_all_owner;render_all_owner=hwnd;
  viewer_send(hwnd,CLIP_RENDER_ALL,0,0);
  render_all_owner=previous;
 }
 if(owner!=hwnd)return;
 for(i=0;i<count;i++){
  int slot=order[i];
  if(slot_pending(slot)){release_slot(slot);removed=1;}
  else order[kept++]=slot;
 }
 count=kept;owner=0;
 if(removed){if(opened)changed=1;else viewer_draw();}
}

void clipboard_window_gone(u16 hwnd)
{
 struct clip_gone gone;int notify=0;
 gone.hwnd=hwnd;gone.prev=destroying_viewers;destroying_viewers=&gone;
 clipboard_owner_destroying(hwnd); /* fallback for built-in control teardown */
 if(opened_by==hwnd){notify=changed;opened=changed=0;opened_by=0;}
 /* Applications normally unlink in WM_DESTROY. Also remove any forgotten
  * link before this Window handle can be reused. */
 viewer_remove(hwnd,0,0);
 if(notify)viewer_draw();
 destroying_viewers=gone.prev;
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
 int notify;(void)ss;(void)ap;if(!opened||render_slot||emptying)return 0;
 notify=changed;opened=changed=0;opened_by=0;
 if(notify)viewer_draw();
 return 1;
}
u32 u_EmptyClipboard(u16 ss,u16 ap)
{
 unsigned i;u16 opener;(void)ss;(void)ap;if(!opened||render_slot||emptying)return 0;
 for(i=0;i<CLIP_FORMATS;i++)if(!releasable(i))return 0;
 /* Notify the outgoing live owner before transfer. A synchronous callback
  * cannot recursively close/empty/replace the clipboard mid-transition. */
 opener=opened_by;emptying=1;
 if(owner&&win_get(owner))viewer_send(owner,CLIP_DESTROY,0,0);
 emptying=0;
 if(!opened||opener!=opened_by)return 0;
 for(i=0;i<CLIP_FORMATS;i++)if(!releasable(i))return 0;
 for(i=0;i<CLIP_FORMATS;i++)release_slot(i);
 count=0;owner=opened_by;changed=1;return 1;
}
u32 u_SetClipboardData(u16 ss,u16 ap)
{
 u16 h;int i;
 if(ap>0xfffcu)return 0;
 h=AW(0);i=format_slot(AW(2));
 if(!opened||!owner||i<0||emptying)return 0;
 if(render_slot){
  /* WM_RENDERFORMAT materializes only the requested pending format for
   * the current owner, without giving a callback a new open interval. */
  if(owner!=render_owner||i+1!=render_slot||!h||!slot_pending(i))return 0;
 }
 if(!h){
  if(!delayable(i)||owner!=opened_by||!win_get(owner)||render_all_owner==owner)return 0;
  if(slot_pending(i))return 0;
  if(!releasable(i))return 0;
  if(!slot_present(i))order[count++]=i;
  release_slot(i);pending|=slot_bit(i);changed=1;
  return 0; /* Win16 registers NULL yet returns NULL. */
 }
 if(handles[i]==h)return h;
 if(!releasable(i))return 0;
 if(clip_global(i)){if(!global_clipboard_take(h))return 0;}
 else if(clipboard_owns_gdi(h)||!gdi_clipboard(h,format_id(i),0))return 0;
 if(!slot_present(i))order[count++]=i;
 release_slot(i);
 handles[i]=h;
 if(!render_slot)changed=1; /* Rendering for an existing reader is silent. */
 return h;
}
u32 u_GetClipboardData(u16 ss,u16 ap)
{
 int i;u16 opener,old;
 if(ap>0xfffeu||!opened||emptying)return 0;
 i=format_slot(AW(0));if(i<0)return 0;
 if(slot_pending(i)&&!render_slot&&owner&&win_get(owner)){
  opener=opened_by;old=owner;render_slot=i+1;render_owner=old;
  viewer_send(old,CLIP_RENDER_FORMAT,format_id(i),0);
  render_slot=0;render_owner=0;
  if(!opened||opened_by!=opener||(owner&&owner!=old))return 0;
 }
 return handles[i];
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
 if(!previous)return format_id(order[0]);
 for(i=1;i<count;i++)
  if(format_id(order[i-1])==previous)return format_id(order[i]);
 return 0;
}

u32 u_IsClipboardFormatAvailable(u16 ss,u16 ap)
{
 int i;
 if(ap>0xfffeu)return 0;
 i=format_slot(AW(0));
 return i>=0&&slot_present(i);
}

u32 u_GetPriorityClipboardFormat(u16 ss,u16 ap)
{
 u16 count=AW(0),off=AW(2),seg=AW(4),j;int i,any=0;
 for(i=0;i<CLIP_FORMATS;i++)if(slot_present(i))any=1;
 if(!any)return 0;
 if(!count||count>256||(!off&&!seg)||(u32)off+count*2UL>65536UL||((u32)seg<<4)+off+count*2UL>0x100000UL)return 0xffff;
 for(j=0;j<count;j++){u16 f=rd16(seg,off+j*2);i=format_slot(f);if(i>=0&&slot_present(i))return f;}
 return 0xffff;
}

/* Win3 English Western ANSI case folding; keep the first spelling. */
static u8 clip_name_fold(u8 c)
{
 return ((c>='A'&&c<='Z')||(c>=0xc0&&c<=0xde&&c!=0xd7))?c+32:c;
}
static int clip_name_eq(const char *a,const char *b)
{
 while(*a&&*b&&clip_name_fold((u8)*a)==clip_name_fold((u8)*b)){a++;b++;}
 return !*a&&!*b;
}
u32 u_RegisterClipboardFormat(u16 ss,u16 ap)
{
 char name[CLIP_NAME_MAX+1],*copy;
 u16 off,seg,n,i,slot=CLIP_NAMED;u32 linear;
 if(ap>0xfffcu)return 0;
 off=AW(0);seg=AW(2);if(!off&&!seg)return 0;
 linear=((u32)seg<<4)+off;
 for(n=0;n<=CLIP_NAME_MAX;n++){
  if((u32)off+n>0xffffUL||linear+n>0xfffffUL)return 0;
  name[n]=(char)rd8(seg,off+n);if(!name[n])break;
 }
 if(!n||n>CLIP_NAME_MAX)return 0;
 for(i=0;i<CLIP_NAMED;i++){
  if(names[i]){if(clip_name_eq(names[i],name))return CLIP_NAME_BASE+i;}
  else if(slot==CLIP_NAMED)slot=i;
 }
 if(slot==CLIP_NAMED||!(copy=malloc(n+1)))return 0;
 memcpy(copy,name,n+1);names[slot]=copy;return CLIP_NAME_BASE+slot;
}
u32 u_GetClipboardFormatName(u16 ss,u16 ap)
{
 const char *name;u16 count,off,seg,n;int i;
 if(ap>0xfff8u)return 0;
 count=AW(0);off=AW(2);seg=AW(4);i=format_slot(AW(6));
 if(i<CLIP_FIXED||(i16)count<=0||(!off&&!seg)||
    (u32)off+count>0x10000UL||((u32)seg<<4)+off+count>0x100000UL)return 0;
 name=names[i-CLIP_FIXED];n=strlen(name);if(n>=count)n=count-1;
 if(n)fcopy_out(seg,off,name,n);
 wr8(seg,off+n,0);return n;
}
