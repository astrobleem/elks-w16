/*
 * user.c - USER: window classes, windows, the message queue and painting,
 * mapped onto Nano-X. Each Win16 top-level window is an undecorated Nano-X
 * window (frame, caption and border drawn here) with a child Nano-X window
 * for the client area, so GDI output is clipped to the client like on Windows.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/time.h>
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_SetClassWord w16_doc_u_SetClassWord
#define u_GetKeyboardState w16_doc_u_GetKeyboardState
#define u_DefFrameProc w16_edit_u_DefFrameProc
#define u_DefMDIChildProc w16_edit_u_DefMDIChildProc
#define u_TranslateMDISysAccel w16_edit_u_TranslateMDISysAccel
#define u_GetInternalWindowPos w16_edit_u_GetInternalWindowPos
#define u_SetInternalWindowPos w16_edit_u_SetInternalWindowPos
#define u_ArrangeIconicWindows w16_edit_u_ArrangeIconicWindows
#define u_GetWindowText w16_doc_u_GetWindowText
#define u_GetWindowTextLength w16_doc_u_GetWindowTextLength
#define u_SetWindowText w16_doc_u_SetWindowText
#define u_GetClassName w16_doc_u_GetClassName
#define u_FindWindow w16_doc_u_FindWindow
#define u_GetNextDlgTabItem w16_edit_u_GetNextDlgTabItem
#define u_MapDialogRect w16_edit_u_MapDialogRect
#define u_GetDlgItemInt w16_edit_u_GetDlgItemInt
#define u_SetDlgItemInt w16_edit_u_SetDlgItemInt
#define u_GetDlgItem w16_edit_u_GetDlgItem
#define u_GetDlgItemText w16_edit_u_GetDlgItemText
#define u_SendDlgItemMessage w16_edit_u_SendDlgItemMessage
#define u_CheckRadioButton w16_edit_u_CheckRadioButton
#define u_CheckDlgButton w16_edit_u_CheckDlgButton
#define u_IsDlgButtonChecked w16_edit_u_IsDlgButtonChecked
#define u_SetDlgItemText w16_edit_u_SetDlgItemText
#endif
#if W16_NATIVE_OVL >= 3 && !defined(W16_HOST)
#define u_LoadIconHandler w16_asset_u_LoadIconHandler
#define u_CopyIcon w16_asset_u_CopyIcon
#define u_GetIconId w16_asset_u_GetIconId
#endif
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define u_DialogBoxIndirect w16_overlay_u_DialogBoxIndirect
#define u_DialogBox w16_overlay_u_DialogBox
#define u_DialogBoxParam w16_overlay_u_DialogBoxParam
#define u_CreateDialog w16_overlay_u_CreateDialog
#define u_MessageBox w16_overlay_u_MessageBox
#define u_IsDialogMessage w16_overlay_u_IsDialogMessage
#endif
#include "launch.h"
#include "filelist.h"
#include "dib.h"

/* Registered private modeless dialogs fit the current compact normal profile.
 * Other profiles still refuse named private dialog classes as before. */
#if W16_NATIVE_OVL == 4 && !W16_RM_CLIP
#define PRIVATE_MODELESS_CLASS 1
#else
#define PRIVATE_MODELESS_CLASS 0
#endif

#define WM_MDICREATE 0x0220
#define WM_MDIDESTROY 0x0221
#define WM_MDIACTIVATE 0x0222
#define WM_MDINEXT 0x0224
#define WM_MDIGETACTIVE 0x0229
static u32 mdi_message(struct wnd *,u16,u16,u32);
static int valid_coords(u16,u16,u16);
static struct wnd *mdi_child(struct wnd *);
static int mdi_activate(struct wnd *,u16);
static void mdi_release(struct wnd *);
static u16 set_focus(struct wnd *);
static int window_enable(struct wnd *,int);
/* Sparse normal/icon geometry: ordinary windows allocate no placement record. */
struct placement {
 struct placement *next;u16 hwnd;GR_WINDOW_ID frame;
 int x,y,w,h,ix,iy;u8 busy,restoremax;u32 click;
};
static struct placement *placements;
static struct placement *placement_get(struct wnd *,int);
static void placement_moved(struct wnd *);
static void placement_forget(struct wnd *);
static int show_window(struct wnd *,u16);
static int show_bars(struct wnd *,u32,u32);
static u16 mdi_serial;
u32 u_CreateWindow(u16,u16),u_DefWindowProc(u16,u16);
struct wnd wins[MAXWIN];
static struct wclass classes[MAXCLASS];
#ifdef W16_LAZY_UI
/* Keep storage until task shutdown: callbacks may still hold this slot's
 * address/text after DestroyWindow. Reuse preserves the fixed-table lifetime. */
static int window_text_prepare(struct wnd *w)
{
    char *text = w->title;
    if (!text && !(text = calloc(100, 1))) return 0;
    memset(w, 0, sizeof(*w));
    w->title = text;
    text[0] = 0;
    return 1;
}
static void window_text_shutdown(void)
{
    int i;
    for (i = 0; i < MAXWIN; i++) { free(wins[i].title); wins[i].title = 0; }
}
#endif


#define QSIZE 24
struct qmsg { u16 hwnd, msg, wp; u32 lp; i16 x, y; u32 time; u8 ch, input, buttons; u16 mods; };
static struct qmsg queue[QSIZE];
static int qhead, qcount;
static int quit_pending;
static u16 quit_code;
static u32 last_msg_time, last_msg_pos;
/* characters of the key-down messages most recently handed to the program, for TranslateMessage;
 * the character travels in the queue entry until then, so a burst of keys cannot overwrite it */
static struct qmsg keychars[8];
static int kcnext;
static u16 keyup_hwnd, keyup_vk, f10_default;
static u32 keyup_lp;
static int keyup_pending;
static u16 keyup_mods;
static int npaints;
int font_h = 13;
static int scr_w = 320, scr_h = 200;
static u16 sysmodal_hwnd;
static u16 modal_owner, modal_hwnd;                  /* the modal dialog running, or 0: other windows get no input */
char opt_dump[40];
int  opt_ready;
static char readyfile[40] = "/tmp/w16.ready";
static u16 activation_serial;
static u32 window_order;
static u16 capture_hwnd, focus_hwnd;    /* SetCapture / SetFocus */
int user_window_focused(u16 hwnd){return focus_hwnd==hwnd;}
static u16 key_mods;                    /* MWKMOD_* of the latest key event (GetKeyState, accelerators) */

#define CAPH  (font_h + 1)

u32 now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, 0);
    return (u32)tv.tv_sec * 1000ul + (u32)(tv.tv_usec / 1000);
}

/* ---------------------------------------------------------------- windows */
struct wnd *win_get(u16 hwnd)
{
    u16 i = (u16)(hwnd - HWND_BASE) >> 2;
    if (hwnd < HWND_BASE || ((hwnd - HWND_BASE) & 3) || i >= MAXWIN || !wins[i].used)
        return 0;
    return &wins[i];
}

/* Registered windows and built-in controls use the same fixed table.
 * Keep the first-free choice separate from committing text/identity so
 * callers retain their own validation and failure reporting. */
static int win_free_slot(void)
{
    int i;
    for (i = 0; i < MAXWIN && wins[i].used; i++)
        ;
    return i;
}
static struct wnd *win_init_slot(int i,int cls)
{
    struct wnd *w=&wins[i];
#ifdef W16_LAZY_UI
    if (!window_text_prepare(w)) return 0;
#else
    memset(w, 0, sizeof(*w));
#endif
    w->used = 1;
    w->order = ++window_order;
    w->hwnd = HWND_BASE + 4 * i;
    w->cls = cls;
    return w;
}

u32 u_GetDesktopHwnd(u16 ss,u16 ap) { (void)ss;(void)ap;return DESKTOP_HWND; }
u32 u_IsWindow(u16 ss,u16 ap) { return AW(0)==DESKTOP_HWND || win_get(AW(0)) != 0; }

u32 u_IsWindowVisible(u16 ss,u16 ap)
{
    struct wnd *w=win_get(AW(0)); int n=0;
    if(AW(0)==DESKTOP_HWND)return 1;
    while(w && n++<MAXWIN) {
        if(!w->visible) return 0;
        if(!w->parent) return 1;
        w=win_get(w->parent);
    }
    return 0;
}

/* Ownership of a top-level popup is not a child relationship. */
static int window_child_of(struct wnd *w,u16 parent)
{
    int n;
    if(!win_get(parent))return 0;
    for(n=0;w&&w->parent&&n<MAXWIN;n++){
        if(w->parent==parent)return 1;
        w=win_get(w->parent);
    }
    return 0;
}
u32 u_IsChild(u16 ss,u16 ap)
{
    if(ap>0xfffcu)return 0;
    return window_child_of(win_get(AW(0)),AW(2));
}

/* Check owned top-level windows in this Win16 session. Obscuring a
 * visible window does not change its visibility for AnyPopup. */
u32 u_AnyPopup(u16 ss,u16 ap)
{
    int i;
    (void)ss; (void)ap;
    for(i=0;i<MAXWIN;i++) {
        struct wnd *w=&wins[i];
        if(w->used && w->visible && !w->parent && w->owner) return 1;
    }
    return 0;
}

u32 u_IsWindowEnabled(u16 ss,u16 ap)
{
    struct wnd *w;
    u16 hwnd;
    if(ap>0xfffeu)return 0;
    hwnd=AW(0);
    if(hwnd==DESKTOP_HWND)return 1;
    w=win_get(hwnd);
    return w&&!(w->style&WS_DISABLED);
}

u32 u_GetParent(u16 ss,u16 ap)
{
 struct wnd *w;if(ap>0xfffeu)return 0;w=win_get(AW(0));
 return w?(w->parent?w->parent:((w->style&WS_POPUP)?w->owner:0)):0;
}

/* Win16 SetParent reparents an ordinary existing child without changing
 * its parent-relative position. MDI/modal ownership stays with its manager. */
u32 u_SetParent(u16 ss,u16 ap)
{
 struct wnd *w,*old,*parent;
 GR_WINDOW_INFO info;
 u16 previous;
 if(ap>0xfffcu)return 0;
 w=win_get(AW(2));parent=win_get(AW(0));
 if(!w||!parent||w==parent||!(w->style&WS_CHILD)||w->isdialog||
    !(old=win_get(w->parent))||w->active||old->active||parent->active||
    old->cls==CLASS_MDICLIENT||parent->cls==CLASS_MDICLIENT||
    window_child_of(parent,w->hwnd)||!w->frame||!parent->client)return 0;
 previous=old->hwnd;
 if(old==parent)return previous;
 GrReparentWindow(w->frame,parent->client,w->x,w->y);
 GrGetWindowInfo(w->frame,&info);
 if(info.wid!=w->frame||info.parent!=parent->client)return 0;
 w->parent=parent->hwnd;
 if(w->visible) {
    win_invalidate_all(old,1);win_invalidate_all(parent,1);
    win_invalidate_all(w,1);
 }
 return previous;
}

/* Native order includes foreign windows and non-HWND frame/client surfaces.
 * Enumerate only this task's matching frame windows, without slot-order guesses. */
static u16 window_relative(u16 hwnd,u16 cmd)
{
 struct wnd *w,*p;GR_WINDOW_INFO info;GR_WINDOW_ID native,id;u16 parent,previous=0,last=0;int i,seen=0;
 w=win_get(hwnd);
 if(!w && hwnd!=DESKTOP_HWND)return 0;
 if(cmd==4)return w?w->owner:0; /* GW_OWNER */
 if(cmd==5) {parent=hwnd==DESKTOP_HWND?0:hwnd;native=w?w->client:GR_ROOT_WINDOW_ID;cmd=0;}
 else {
  if(!w || cmd>3)return 0;
  parent=w->parent;p=win_get(parent);if(parent&&!p)return 0;
  native=p?p->client:GR_ROOT_WINDOW_ID;
 }
 GrGetWindowInfo(native,&info);if(info.wid!=native)return 0;id=info.child;
 while(id) {
  GrGetWindowInfo(id,&info);if(info.wid!=id)return 0;
  for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==parent&&wins[i].frame==id)break;
  if(i<MAXWIN) {
   u16 found=wins[i].hwnd;
   if(cmd==0 || (cmd==2&&seen))return found;
   if(found==hwnd){if(cmd==3)return previous;seen=1;}
   previous=last=found;
  }
  id=info.sibling;
 }
 return cmd==1?last:0;
}

u32 u_GetWindow(u16 ss,u16 ap)
{ return ap>0xfffcu?0:window_relative(AW(2),AW(0)); }

static u32 window_proc_value(struct wnd*w)
{
    return w->ctl&&!w->procseg ? W16_NATIVE_CONTROL_PROC(w->ctl) :
                                 ((u32)w->procseg<<16)|w->procoff;
}
/* Extra WORDs and DWORDs overlap the same class-owned byte storage.
 * Win16 permits unaligned offsets, but the complete value must fit. */
static int window_extra_span(struct wnd *w,i16 index,u16 bytes)
{
    return index>=0 && w->extra && w->cls>=0 && w->cls<MAXCLASS &&
        classes[w->cls].cbwndextra>=bytes &&
        (u16)index<=classes[w->cls].cbwndextra-bytes;
}
static u32 window_extra_long(struct wnd *w,i16 index,int set,u32 value)
{
    u8 *p;u32 old;
    if(!window_extra_span(w,index,4))return 0;
    p=w->extra+(u16)index;
    old=(u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);
    if(set){p[0]=(u8)value;p[1]=(u8)(value>>8);p[2]=(u8)(value>>16);p[3]=(u8)(value>>24);}
    return old;
}
/* GWL_STYLE and GWL_WNDPROC are DWORD values even in 16-bit Windows.
 * A style write alone does not move, resize or recreate the native frame. */
u32 u_GetWindowLong(u16 ss,u16 ap)
{
    struct wnd *w; i16 index;
    if(ap>0xfffcu) return 0;
    w=win_get(AW(2)); index=(i16)AW(0); if(!w) return 0;
    if(index==-16) return w->style;
    if(index==-4) return window_proc_value(w);
    return window_extra_long(w,index,0,0);
}
u32 u_SetWindowLong(u16 ss,u16 ap)
{
    struct wnd *w; i16 index; u32 old,v;
    if(ap>0xfff8u) return 0;
    w=win_get(AW(6)); index=(i16)AW(4); v=AL(0); if(!w) return 0;
    if(index==-16) {old=w->style; w->style=v; if(v&WS_DISABLED)mdi_release(w); return old;}
    if(index==-4 && v) {
        old=window_proc_value(w);
        if(w->ctl&&v==W16_NATIVE_CONTROL_PROC(w->ctl)){w->procoff=w->procseg=0;return old;}
        if(!task_callback_instance((u16)(v>>16),(u16)v))return 0;
        w->procoff=(u16)v; w->procseg=(u16)(v>>16);return old;
    }
    return window_extra_long(w,index,1,v);
}

/* Window words: nonnegative byte offsets address class-owned extra storage.
 * Keep the storage alive through WM_NCDESTROY and permit unaligned words. */
static u32 window_word(u16 ss,u16 ap,int set)
{
    struct wnd *w; i16 index; u16 old, value=0; u16 *field=0;
    if(ap>(set?0xfffau:0xfffcu)) return 0;
    w=win_get(AW(set?4:2)); index=(i16)AW(set?2:0);
    if(!w) return 0;
    if(set) value=AW(0);
    if(index==-6) field=&w->hinst;
    else if(index==-12) field=&w->id;
    else if(index==-8 && !set) return w->parent?w->parent:w->owner;
    if(field) {old=*field; if(set)*field=value; return old;}
    if(!window_extra_span(w,index,2))return 0;
    old=w->extra[index]|((u16)w->extra[index+1]<<8);
    if(set) {w->extra[index]=(u8)value; w->extra[index+1]=(u8)(value>>8);}
    return old;
}
u32 u_GetWindowWord(u16 ss,u16 ap) {return window_word(ss,ap,0);}
u32 u_SetWindowWord(u16 ss,u16 ap) {return window_word(ss,ap,1);}

/* Child frame positions are relative to the parent's client, not the screen. */
static void client_origin(struct wnd *w, int *x, int *y)
{
    int n = 0;
    u16 px = 0, py = 0;
    while (w && n++ < MAXWIN) {
        px += (u16)w->x + (u16)w->cx; py += (u16)w->y + (u16)w->cy;
        w = w->parent ? win_get(w->parent) : 0;
    }
    *x = (i16)px; *y = (i16)py;
}

void win_client_origin(struct wnd *w,int *x,int *y)
{ client_origin(w,x,y); }

static struct wnd *top_window(struct wnd *w)
{
    int n = 0;
    struct wnd *p;
    while (w && w->parent && n++ < MAXWIN && (p = win_get(w->parent)) != 0)
        w = p;
    return w;
}

static struct wnd *win_by_nx(GR_WINDOW_ID wid, int *isclient)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && (wins[i].frame == wid || wins[i].client == wid)) {
            *isclient = wins[i].client == wid;
            return &wins[i];
        }
    return 0;
}

u32 win_send(struct wnd *w, u16 msg, u16 wp, u32 lp)
{
    u16 words[5], instance=w->hinst;
    if(w->cls==CLASS_MDICLIENT)return mdi_message(w,msg,wp,lp);
    if(!w->procoff&&!w->procseg)return 0;
    if(w->ctl && (!(instance=task_callback_instance(w->procseg,w->procoff)) || w16_app_sp<18))
        return 0;
    words[0] = w->hwnd; words[1] = msg; words[2] = wp;
    words[3] = (u16)(lp >> 16); words[4] = (u16)lp;
    return w16_call16(w->procoff,w->procseg,instance,5,words);
}

void win_invalidate_all(struct wnd *w, int erase)
{
    w->ul = 0; w->ut = 0; w->ur = w->cw; w->ub = w->ch;
    w->invalid = w->cw > 0 && w->ch > 0;
    if (erase)
        w->erase = 1;
}

static void union_update(struct wnd *w, int l, int t, int r, int b)
{
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > w->cw) r = w->cw;
    if (b > w->ch) b = w->ch;
    if (l >= r || t >= b)
        return;
    if (!w->invalid) {
        w->ul = l; w->ut = t; w->ur = r; w->ub = b;
    } else {
        if (l < w->ul) w->ul = l;
        if (t < w->ut) w->ut = t;
        if (r > w->ur) w->ur = r;
        if (b > w->ub) w->ub = b;
    }
    w->invalid = 1;
}

static int border_of(u32 style)
{
    return (style & WS_THICKFRAME) ? 3 : (style & (WS_BORDER | WS_CAPTION)) ? 1 : 0;
}

/* the system menu box at the left of the caption; drawn inverted while its menu is open */
void nc_sysbox(struct wnd *w, int open)
{
    GR_WINDOW_ID f = w->frame;
    int b = border_of(w->style);
    if (!(w->style & WS_SYSMENU) || (w->style & WS_CAPTION) != WS_CAPTION)
        return;
    gdi_fill(f, open ? GR_RGB(0, 0, 0) : GR_RGB(170, 170, 170), b, b, CAPH, CAPH);
    gdi_fill(f, GR_RGB(255, 255, 255), b + 3, b + CAPH / 2 - 1, CAPH - 6, 2);
    gdi_fg(GR_RGB(0, 0, 0));
    if (!open)
        GrLine(f, gdi_gc, b + 4, b + CAPH / 2 + 1, b + CAPH - 3, b + CAPH / 2 + 1);
    GrLine(f, gdi_gc, b + CAPH, b, b + CAPH, b + CAPH - 1);
}

/* Windows 3.0 style non-client area: frame, caption, system menu and min/max boxes */
static void draw_nc(struct wnd *w)
{
    GR_WINDOW_ID f = w->frame;
    GR_GC_ID gc = gdi_gc;
    int b = border_of(w->style), W = w->w, H = w->h, n = strlen(w->title);
    GR_COLOR black = GR_RGB(0, 0, 0), gray = GR_RGB(170, 170, 170), white = GR_RGB(255, 255, 255);
    GR_SIZE tw, th, tb;

    if(w->style&WS_MINIMIZE){
        u16 len,hicon=w->cls>=0&&w->cls<MAXCLASS?classes[w->cls].hicon:0;
        const u8 *data=0;u8 *snapshot=0;
        gdi_fill(f,gray,0,0,W,H);
        if(hicon)data=snapshot=image_snapshot(hicon,&len);
        if(data)gdi_draw_icon(f,(W-32)/2,0,data,len);
        else { /* generic window icon when the class supplies none */
            gdi_fg(black);GrRect(f,gc,(W-28)/2,2,28,28);
            gdi_fill(f,GR_RGB(0,0,170),(W-26)/2,3,26,6);
            gdi_fill(f,white,(W-26)/2,9,26,19);
        }
        free(snapshot);gdi_text_size(w->title,n,&tw,&th,&tb);gdi_fg(black);gdi_usebg(0);
        GrText(f,gc,tw<W?(W-tw)/2:0,34,w->title,n,GR_TFASCII|GR_TFTOP);
        return;
    }

    /* Nano-X does not clip a window's drawing against its own children, so paint only the
     * non-client strips and never the client area (or the controls inside it). */
    {
        int top = b + ((w->style & WS_CAPTION) == WS_CAPTION ? CAPH + 1 : 0);
        gdi_fill(f, gray, 0, 0, W, top);
        gdi_fill(f, gray, 0, H - b, W, b);
        gdi_fill(f, gray, 0, top, b, H - b - top);
        gdi_fill(f, gray, W - b, top, b, H - b - top);
    }
    gdi_fg(black);
    scrollbar_draw(w);
    GrRect(f, gc, 0, 0, W, H);
    if (b > 1)
        GrRect(f, gc, b - 1, b - 1, W - 2 * (b - 1), H - 2 * (b - 1));
    if ((w->style & WS_CAPTION) == WS_CAPTION) {
        int x0 = b, x1 = W - b, y = b;
        gdi_fill(f, w->flashed ? gray : GR_RGB(0, 0, 170), x0, y, x1 - x0, CAPH);
        if (w->style & WS_SYSMENU) {
            nc_sysbox(w, 0);
            x0 += CAPH + 1;
        }
        if (w->style & WS_MAXIMIZEBOX) {
            int bx = x1 - CAPH, k;
            gdi_fill(f, gray, bx, y, CAPH, CAPH);
            gdi_fg(black);
            GrLine(f, gc, bx - 1, y, bx - 1, y + CAPH - 1);
            for (k = 0; k < 4; k++)                    /* up arrow */
                GrLine(f, gc, bx + CAPH / 2 - k, y + 4 + k, bx + CAPH / 2 + k, y + 4 + k);
            x1 = bx - 1;
        }
        if (w->style & WS_MINIMIZEBOX) {
            int bx = x1 - CAPH, k;
            gdi_fill(f, gray, bx, y, CAPH, CAPH);
            gdi_fg(black);
            GrLine(f, gc, bx - 1, y, bx - 1, y + CAPH - 1);
            for (k = 0; k < 4; k++)                    /* down arrow */
                GrLine(f, gc, bx + CAPH / 2 - k, y + CAPH - 5 - k, bx + CAPH / 2 + k, y + CAPH - 5 - k);
            x1 = bx - 1;
        }
        gdi_text_size(w->title, n, &tw, &th, &tb);
        gdi_fg(w->flashed ? black : white);
        gdi_usebg(0);
        GrText(f, gc, x0 + ((x1 - x0) - tw) / 2 > x0 ? x0 + ((x1 - x0) - tw) / 2 : x0, y + 1, w->title, n,
               GR_TFASCII | GR_TFTOP);
        gdi_fg(black);
        GrLine(f, gc, b, b + CAPH, W - b - 1, b + CAPH);
    }
    if (w->hmenu)
        menu_draw_bar(w, b + ((w->style & WS_CAPTION) == WS_CAPTION ? CAPH + 1 : 0));
}

/* ---------------------------------------------------------------- queue */
static int post(u16 hwnd, u16 msg, u16 wp, u32 lp, int x, int y)
{
    struct qmsg *m;
    if (qcount == QSIZE) {
        wlog("w16: message queue full, dropping message %04x\n", msg);
        return 0;
    }
    m = &queue[(qhead + qcount++) % QSIZE];
    m->hwnd = hwnd; m->msg = msg; m->wp = wp; m->lp = lp; m->x = x; m->y = y; m->ch = 0;
    m->time = now_ms()-w16_t0; m->input = 0;
    if (!x && !y) {
        u32 pos=pointer_message_position();
        m->x=(i16)pos; m->y=(i16)(pos>>16);
    }
    return 1;
}

/* Queue-relative state is deliberately separate from the live Nano-X state. */
#define INPUT_KEY 1
#define INPUT_MOUSE 2
static u8 queue_keys[256];

static void queue_input(int kind,u16 mods,u16 buttons)
{
    struct qmsg *m=&queue[(qhead+qcount-1)%QSIZE];
    m->input=kind;m->mods=mods;m->buttons=buttons;
}

static void queue_key_state(const struct qmsg *m)
{
    u16 mods;
    if(!m->input)return;
    mods=m->mods;
    queue_keys[0x10]=(mods&MWKMOD_SHIFT)?0x80:0;
    queue_keys[0x11]=(mods&MWKMOD_CTRL)?0x80:0;
    queue_keys[0x12]=(mods&MWKMOD_ALT)?0x80:0;
    queue_keys[0x14]=(queue_keys[0x14]&0x80)|!!(mods&MWKMOD_CAPS);
    queue_keys[0x90]=(queue_keys[0x90]&0x80)|!!(mods&MWKMOD_NUM);
    queue_keys[0x91]=(queue_keys[0x91]&0x80)|!!(mods&MWKMOD_SCR);
    if(m->input==INPUT_KEY && m->wp<256 && (m->wp<0x10 || m->wp>0x12)){
        int down=m->msg==WM_KEYDOWN || m->msg==WM_SYSKEYDOWN;
        queue_keys[m->wp]=(queue_keys[m->wp]&1)|(down?0x80:0);
    }else if(m->input==INPUT_MOUSE){
        queue_keys[1]=(m->buttons&MWBUTTON_L)?0x80:0;
        queue_keys[2]=(m->buttons&MWBUTTON_R)?0x80:0;
        queue_keys[4]=(m->buttons&MWBUTTON_M)?0x80:0;
    }
}

static void post_tty_keyup(void)
{
    keyup_pending=0;
    if(post(keyup_hwnd, ((keyup_lp&0x20000000UL)||keyup_vk==0x79)?WM_SYSKEYUP:WM_KEYUP,
            keyup_vk, keyup_lp|0xC0000000ul,0,0))
        queue_input(INPUT_KEY,keyup_mods & ~(MWKMOD_SHIFT|MWKMOD_CTRL|MWKMOD_ALT),0);
}

/* MSG.time is a real clock tick, not a unique key ID. Match the rest of
 * the envelope as well, newest first for repeated identical key messages. */
static void remember_key(const struct qmsg *m)
{
    if (m->msg==WM_KEYDOWN || m->msg==WM_SYSKEYDOWN) {
        keychars[kcnext] = *m;
        kcnext = (kcnext+1)&7;
    }
}

static u8 key_message_char(const struct qmsg *m)
{
    int i;
    for (i=1;i<=8;i++) {
        const struct qmsg *k=&keychars[(kcnext+8-i)&7];
        if (k->time==m->time && k->hwnd==m->hwnd && k->msg==m->msg &&
            k->wp==m->wp && k->lp==m->lp && k->x==m->x && k->y==m->y)
            return k->ch;
    }
    return 0;
}

static void remember_message(const struct qmsg *m)
{
    if (m->msg==WM_QUIT) return;
    last_msg_time=m->time;
    last_msg_pos=(u16)m->x|((u32)(u16)m->y<<16);
}

static void dequeue(struct qmsg *m)
{
    *m = queue[qhead];
    qhead = (qhead + 1) % QSIZE;
    qcount--;
    queue_key_state(m);
    remember_key(m);
}

void w16_post(u16 hwnd, u16 msg, u16 wp, u32 lp)
{
    post(hwnd, msg, wp, lp, 0, 0);
}

/* ---------------------------------------------------------------- timers */
#define MAXTIMER 8
static struct { u8 used; u16 hwnd, id, procoff, procseg; u32 period, due; } timers[MAXTIMER];

static void kill_timers(u16 hwnd)
{
    int i;
    for (i = 0; i < MAXTIMER; i++)
        if (timers[i].used && timers[i].hwnd == hwnd)
            timers[i].used = 0;
}

/* SetTimer(hWnd, nIDEvent, wElapse, lpTimerFunc) */
u32 u_SetTimer(u16 ss, u16 ap)
{
    u16 poff = AW(0), pseg = AW(2), ms = AW(4), id = AW(6), hwnd = AW(8);
    int i, f = -1;
    if (hwnd && !win_get(hwnd))
        return 0;
    for (i = 0; i < MAXTIMER; i++) {
        if (timers[i].used && hwnd && timers[i].hwnd == hwnd && timers[i].id == id)
            break;                              /* same window and id: reset that timer */
        if (!timers[i].used && f < 0)
            f = i;
    }
    if (i == MAXTIMER) {
        if (f < 0) {
            wlog("w16: SetTimer: all %d timers are in use\n", MAXTIMER);
            return 0;
        }
        i = f;
    }
    if (!hwnd)
        id = (u16)(0x100 + i);                  /* windowless timers get an id of their own */
    timers[i].used = 1;
    timers[i].hwnd = hwnd; timers[i].id = id;
    timers[i].procoff = poff; timers[i].procseg = pseg;
    timers[i].period = ms ? ms : 1;
    timers[i].due = now_ms() + timers[i].period;
    vlog("w16: SetTimer(%04x, %u, %u ms%s) -> %u\n", hwnd, id, ms, pseg ? ", callback" : "", id);
    return id ? id : 1; /* window-owned timer ID zero still means success */
}

/* KillTimer(hWnd, nIDEvent) */
u32 u_KillTimer(u16 ss, u16 ap)
{
    u16 id = AW(0), hwnd = AW(2);
    int i;
    for (i = 0; i < MAXTIMER; i++)
        if (timers[i].used && timers[i].hwnd == hwnd && timers[i].id == id) {
            timers[i].used = 0;
            vlog("w16: KillTimer(%04x, %u)\n", hwnd, id);
            return 1;
        }
    return 0;
}

/* ---------------------------------------------------------------- measurements (-m) */
int opt_metrics, opt_quit_s;
u32 w16_t0;
u32 u_GetCurrentTime(u16 ss,u16 ap)
{ (void)ss;(void)ap; return now_ms()-w16_t0; }

u32 u_GetLastActivePopup(u16 ss,u16 ap)
{
    u16 hwnd=AW(0);
    if (modal_hwnd && hwnd==modal_owner) return modal_hwnd;
    return hwnd==DESKTOP_HWND || win_get(hwnd) ? hwnd : 0;
}

static u32 lat_t;
static u8 lat_on;
static const char *lat_what;
static u32 tk_n, tk_sum, tk_max, tk_hist[6];

static void lat_input(const char *what)
{
    if (!opt_metrics)
        return;
    lat_t = now_ms();
    lat_on = 1;
    lat_what = what;
}

/* the screen shows the response to the last input: report the delay once */
void lat_shown(const char *what, int synced)
{
    GR_SCREEN_INFO si;
    char line[64];
    u32 dt;
    if (!lat_on)
        return;
    if (!synced) {                          /* round trip: the server has drawn everything */
        GrFlush();
        GrGetScreenInfo(&si);
    }
    lat_on = 0;
    dt = now_ms() - lat_t;
    sprintf(line, "@@LAT %s %s %lu\n", lat_what, what, (unsigned long)dt);
    if (opt_debugport)
        e9puts(line);
    wlog("w16: latency from %s to %s: %lu ms\n", lat_what, what, (unsigned long)dt);
}

static void tick_done(u32 t)
{
    GR_SCREEN_INFO si;
    static const u16 lim[5] = { 10, 50, 100, 200, 500 };
    u32 dt;
    int k;
    GrFlush();
    GrGetScreenInfo(&si);
    dt = now_ms() - t;
    tk_n++;
#ifdef W16_COMPACT_LOG
    if (!(tk_n & 63)) wlog("w16: timer messages %lu, latest %lu ms\n",
                            (unsigned long)tk_n,(unsigned long)dt);
#else
    tk_sum += dt;
    if (dt > tk_max)
        tk_max = dt;
    for (k = 0; k < 5 && dt >= lim[k]; k++)
        ;
    tk_hist[k]++;
    if (!(tk_n & 63))                       /* about every half minute at CLOCK's 450 ms */
        wlog("w16: timer messages %lu, %lu ms in all, longest %lu ms; under 10/50/100/200/500 ms and over: "
             "%lu %lu %lu %lu %lu %lu\n", (unsigned long)tk_n, (unsigned long)tk_sum, (unsigned long)tk_max,
             (unsigned long)tk_hist[0], (unsigned long)tk_hist[1], (unsigned long)tk_hist[2],
             (unsigned long)tk_hist[3], (unsigned long)tk_hist[4], (unsigned long)tk_hist[5]);
#endif
}

static void purge(u16 hwnd)
{
    int i, n = qcount, k = 0;
    struct qmsg tmp[QSIZE];
    for (i = 0; i < n; i++) {
        struct qmsg *m = &queue[(qhead + i) % QSIZE];
        if (m->hwnd != hwnd)
            tmp[k++] = *m;
    }
    for (i = 0; i < k; i++)
        queue[i] = tmp[i];
    qhead = 0; qcount = k;
}

static void read_msg(u16 seg,u16 off,struct qmsg *m)
{
    m->hwnd=rd16(seg,off); m->msg=rd16(seg,off+2); m->wp=rd16(seg,off+4);
    m->lp=rd32(seg,off+6); m->time=rd32(seg,off+10);
    m->x=(i16)rd16(seg,off+14); m->y=(i16)rd16(seg,off+16);
}

static void synthetic_msg(struct qmsg *m, u16 msg, u32 ms, u32 pos)
{
    memset(m,0,sizeof(*m));
    m->msg=msg; m->time=ms;
    m->x=(i16)pos; m->y=(i16)(pos>>16);
}

static void write_msg(u16 seg, u16 off, struct qmsg *m)
{
    remember_message(m);
    wr16(seg, off + 0, m->hwnd);
    wr16(seg, off + 2, m->msg);
    wr16(seg, off + 4, m->wp);
    wr32(seg, off + 6, m->lp);
    wr32(seg, off + 10, m->time);
    wr16(seg, off + 14, (u16)m->x);
    wr16(seg, off + 16, (u16)m->y);
}

static u16 vk_from_key(GR_KEY ch, u8 *ascii)
{
    *ascii = 0;
    if (ch >= 'a' && ch <= 'z') { *ascii = (u8)ch; return ch - 32; }
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) { *ascii = (u8)ch; return ch; }
    switch (ch) {
    case ' ':  *ascii = ' '; return 0x20;
    case 13:   *ascii = 13;  return 0x0D;   /* VK_RETURN */
    case 27:   *ascii = 27;  return 0x1B;   /* VK_ESCAPE */
    case 8:    *ascii = 8;   return 0x08;   /* VK_BACK */
    case 9:    *ascii = 9;   return 0x09;   /* VK_TAB */
    case MWKEY_CAPSLOCK: return 0x14;
    case MWKEY_NUMLOCK: return 0x90;
    case MWKEY_SCROLLOCK: return 0x91;
    case MWKEY_LSHIFT: case MWKEY_RSHIFT: return 0x10;
    case MWKEY_LCTRL: case MWKEY_RCTRL: return 0x11;
    case MWKEY_LALT: case MWKEY_RALT: return 0x12;
    case MWKEY_LEFT:  return 0x25;
    case MWKEY_UP:    return 0x26;
    case MWKEY_RIGHT: return 0x27;
    case MWKEY_DOWN:  return 0x28;
    case MWKEY_DELETE: return 0x2E;
    case MWKEY_INSERT: return 0x2D;
    case MWKEY_HOME:   return 0x24;
    case MWKEY_END:    return 0x23;
    case MWKEY_PAGEUP: return 0x21;
    case MWKEY_PAGEDOWN: return 0x22;
    }
    /* Nano-X's named F12 skips one value; the ELKS tty ESC-l encoding
     * still uses F1+11. Both are Win16 VK_F12, never VK_F13. */
    if (ch >= MWKEY_F1 && ch <= MWKEY_F12)
        return ch == MWKEY_F12 ? 0x7b : (u16)(0x70 + (ch - MWKEY_F1));
    if (ch > ' ' && ch < 127) { u16 v=keyscan_us((u8)ch);if(v!=0xffffu){*ascii=(u8)ch;return (u8)v;} }
    return 0;
}

/* Win16 button types used by dialog templates. */
#define BS_CHECKBOX      2
#define BS_AUTOCHECKBOX  3
#define BS_RADIOBUTTON   4
#define BS_GROUPBOX      7
#define BUTTON_TYPE(w) ((int)((w)->style & 0xF))

static void toggle_button(struct wnd *w)
{
    if (BUTTON_TYPE(w) == BS_AUTOCHECKBOX)
        w->checked = !w->checked;
}

static void paint_control(struct wnd *w);
static u8 single_edit_hit(struct wnd *,int);
static u32 control_message(struct wnd *w,u16 msg,u16 wp,u32 lp);
static struct wnd *find_ctl(u16 hdlg,u16 id);
static u32 list_message(struct wnd *w,u16 msg,u16 wp,u32 lp);

/* Client-area double clicks are opt-in per registered window class.
 * Keep the event timestamp, not the time the slower client paints. */
#define DBLCLICK_DEFAULT 500
#define DBLCLICK_SIZE 4
#define CS_DBLCLKS 0x0008
#define CS_OWNDC   0x0020
static u16 double_time=DBLCLICK_DEFAULT, click_seq;
static struct {u32 time;u16 hwnd,seq,msg;GR_WINDOW_ID frame;int x,y;u8 released;} last_click;

u32 u_SetDoubleClickTime(u16 ss,u16 ap)
{
    u16 value;
    if(ap>0xfffeu)return 0;
    value=AW(0);
    double_time=value?value:DBLCLICK_DEFAULT;
    last_click.hwnd=0;
    return 0;                            /* Win16: VOID */
}

u32 u_GetDoubleClickTime(u16 ss,u16 ap)
{
    (void)ss;(void)ap;return double_time;
}

static void post_button(struct wnd *w,int down,u16 changed,u16 buttons,int x,int y,int rx,int ry,u32 time,u16 mods)
{
    u16 msg, mk;
    if(changed&MWBUTTON_R)msg=WM_RBUTTONDOWN;
    else if(changed&MWBUTTON_L)msg=WM_LBUTTONDOWN;
    else if(changed&MWBUTTON_M)msg=WM_MBUTTONDOWN;
    else return;
    if(down && w->cls>=0 && w->cls<MAXCLASS && (classes[w->cls].style&CS_DBLCLKS)){
        i32 dx=(i32)rx-last_click.x,dy=(i32)ry-last_click.y;
        if(last_click.hwnd==w->hwnd && last_click.frame==w->frame &&
           last_click.msg==msg && last_click.released &&
           (u16)(click_seq-last_click.seq)==1 && time-last_click.time<=double_time &&
           dx>=-DBLCLICK_SIZE/2 && dx<=DBLCLICK_SIZE/2 &&
           dy>=-DBLCLICK_SIZE/2 && dy<=DBLCLICK_SIZE/2){
            msg+=2;                       /* second DOWN becomes DBLCLK */
            last_click.hwnd=0;
        }else{
            last_click.time=time;last_click.hwnd=w->hwnd;last_click.seq=click_seq;last_click.frame=w->frame;
            last_click.msg=msg;last_click.x=rx;last_click.y=ry;last_click.released=0;
        }
    }else if(!down){
        if(last_click.hwnd==w->hwnd && last_click.msg==msg)
            last_click.released=1;
        msg++;
    }
    mk=(buttons&MWBUTTON_L?1:0)|(buttons&MWBUTTON_R?2:0)|(buttons&MWBUTTON_M?16:0);
    mk|=(mods&MWKMOD_SHIFT?4:0)|(mods&MWKMOD_CTRL?8:0);
    if(post(w->hwnd,msg,mk,((u32)(u16)y<<16)|(u16)x,rx,ry))
        queue_input(INPUT_MOUSE,mods,buttons);
}

/* Input to a system-modal window includes its children and owned popups.
 * Disabled ancestors and a nested application-modal dialog remain effective. */
static int blocked(struct wnd *w)
{
 struct wnd *p;int n=0,inside=!sysmodal_hwnd;
 if(!w)return 1;
 if(modal_hwnd&&top_window(w)->hwnd!=modal_hwnd)return 1;
 for(p=w;p&&n++<MAXWIN;p=win_get(p->parent))if(p->style&WS_DISABLED)return 1;
 if(inside)return 0;
 n=0;
 for(p=w;p&&n++<MAXWIN;p=win_get(p->parent?p->parent:p->owner))if(p->hwnd==sysmodal_hwnd)return 0;
 return 1;
}
int user_input_blocked(struct wnd *w){return blocked(w);}
u16 user_window_relative(u16 h,u16 cmd){return window_relative(h,cmd);}
u32 u_SetSysModalWindow(u16 ss,u16 ap)
{
 u16 h,old=sysmodal_hwnd;struct wnd *w;
 if(ap>0xfffeu)return 0;
 h=AW(0);w=win_get(h);if(h&&!w)return 0;
 sysmodal_hwnd=h;
 w=win_get(capture_hwnd);if(w&&blocked(w))capture_hwnd=0;
 return old;
}
u32 u_GetSysModalWindow(u16 ss,u16 ap){(void)ss;(void)ap;return sysmodal_hwnd;}

/* This separate far section leaves the third code bank's remaining
 * space available to the region + large-window profile. */
static void __attribute__((noinline, noclone)) frame_press(struct wnd *w, GR_EVENT *ev)
{
    int b = border_of(w->style), x = ev->button.x, y = ev->button.y;
    if ((w->style & WS_SYSMENU) && x >= b && x < b + CAPH && y >= b && y < b + CAPH)
        menu_sys_open(w, 0, ev->button.time ? ev->button.time : 1);   /* a second click closes */
    else if ((ev->button.changebuttons & MWBUTTON_L) && !w->parent &&
             (w->style & WS_CAPTION) == WS_CAPTION && y >= b && y < b + CAPH) {
        int left = b + ((w->style & WS_SYSMENU) ? CAPH + 1 : 0);
        int right = w->w - b - ((w->style & WS_MINIMIZEBOX) ? CAPH + 1 : 0)
                             - ((w->style & WS_MAXIMIZEBOX) ? CAPH + 1 : 0);
        /* The application owns any resulting capture and move. Do not
         * start a second move loop or deliver a client button click. */
        if (x >= left && x < right &&
            post(w->hwnd, 0x00a1, 2, /* WM_NCLBUTTONDOWN, HTCAPTION */
                 (u16)ev->button.rootx | ((u32)(u16)ev->button.rooty << 16),
                 ev->button.rootx, ev->button.rooty))
            queue_input(INPUT_MOUSE,ev->button.modifiers,ev->button.buttons);
    }
}

/* Independent of the message queue: a key can go down and up before a
 * caller polls it. Store the current state and the unreported press separately. */
static u8 async_down[32], async_pressed[32];

static void async_button(u16 vk, int down, int has_release)
{
    u8 mask=(u8)(1u<<(vk&7)), *state=async_down+(vk>>3);
    if(down && !(*state&mask)) async_pressed[vk>>3]|=mask;
    if(down && has_release) *state|=mask;
    else *state&=(u8)~mask;
}

static void async_observe(GR_EVENT *ev)
{
    int down, held;
    u16 vk, mods, buttons;
    u8 ascii;
    switch(ev->type){
    case GR_EVENT_TYPE_KEY_DOWN:
    case GR_EVENT_TYPE_KEY_UP:
        down=ev->type==GR_EVENT_TYPE_KEY_DOWN;
        /* The tty driver emits presses only and sets scancode to zero. */
        held=ev->keystroke.scancode!=0;
        mods=ev->keystroke.modifiers;
        async_button(0x10,mods&MWKMOD_SHIFT,held);
        async_button(0x11,mods&MWKMOD_CTRL,held);
        async_button(0x12,mods&MWKMOD_ALT,held);
        vk=vk_from_key(ev->keystroke.ch,&ascii);
        if(vk)async_button(vk,down,held);
        break;
    case GR_EVENT_TYPE_BUTTON_DOWN:
    case GR_EVENT_TYPE_BUTTON_UP:
        buttons=ev->button.buttons;
        async_button(1,buttons&MWBUTTON_L,1);
        async_button(2,buttons&MWBUTTON_R,1);
        async_button(4,buttons&MWBUTTON_M,1);
        break;
    case GR_EVENT_TYPE_FOCUS_OUT:
        /* Don't retain a key whose release may be sent to a different client. */
        memset(async_down,0,sizeof(async_down));
        break;
    }
}

static void translate_event(GR_EVENT *ev)
{
    struct wnd *w;
    int isclient = 0;

    if (ev->type == GR_EVENT_TYPE_BUTTON_DOWN){
        click_seq++;
        lat_input("click");
    }else if (ev->type == GR_EVENT_TYPE_KEY_DOWN)
        lat_input("key");
    async_observe(ev);
    pointer_event(ev);
    if (menu_event(ev))                    /* an open menu takes the input */
        return;
    switch (ev->type) {
    case GR_EVENT_TYPE_EXPOSURE:
        w = win_by_nx(ev->exposure.wid, &isclient);
        if (!w)
            break;
        if (w->ctl)
            paint_control(w);
        else if (isclient) {
            union_update(w, ev->exposure.x, ev->exposure.y, ev->exposure.x + ev->exposure.width,
                         ev->exposure.y + ev->exposure.height);
            w->erase = 1;
        } else
            draw_nc(w);
        break;
    case GR_EVENT_TYPE_KEY_DOWN: {
        u8 ascii;
        u16 vk = vk_from_key(ev->keystroke.ch, &ascii);
        u32 lp = 1ul | ((u32)(ev->keystroke.scancode & 0xFF) << 16);
        key_mods = ev->keystroke.modifiers;
        w = win_by_nx(ev->keystroke.wid, &isclient);
        if (opt_debugport) wlog("KEY nx=%u mapped=%04x vk=%04x blocked=%u\n",ev->keystroke.wid,w?w->hwnd:0,vk,w?blocked(w):0);
        if (w && blocked(w))
            break;
        if(key_mods&MWKMOD_ALT)lp|=0x20000000UL;
        if (!w || !vk)
            break;
        if (keyup_pending)                 /* tty never sends real key-up */
            post_tty_keyup();
        if (post(w->hwnd, ((lp&0x20000000UL)||vk==0x79)?WM_SYSKEYDOWN:WM_KEYDOWN, vk, lp, 0, 0)) {
            queue[(qhead + qcount - 1) % QSIZE].ch = ascii;
            queue_input(INPUT_KEY,key_mods,0);
            keyup_pending = !ev->keystroke.scancode;
            keyup_hwnd = w->hwnd; keyup_vk = vk; keyup_lp = lp; keyup_mods = key_mods;
        }
        if (opt_verbose)
            wlog("w16: key %04x -> msg %04x vk %02x\n", ev->keystroke.ch, ((lp&0x20000000UL)||vk==0x79)?WM_SYSKEYDOWN:WM_KEYDOWN, vk);
        break;
    }
    case GR_EVENT_TYPE_KEY_UP: {
        u8 ascii;
        u16 vk = vk_from_key(ev->keystroke.ch, &ascii);
        w = win_by_nx(ev->keystroke.wid, &isclient);
        if (w && blocked(w))
            break;
        key_mods = ev->keystroke.modifiers;
        if (w && vk) {
            u32 lp=vk==keyup_vk?keyup_lp:(1ul|((u32)(ev->keystroke.scancode&0xff)<<16)|
                       ((ev->keystroke.modifiers&MWKMOD_ALT)?0x20000000UL:0));
            if(post(w->hwnd, ((lp&0x20000000UL)||vk==0x79)?WM_SYSKEYUP:WM_KEYUP, vk, lp|0xC0000000UL, 0, 0))
                queue_input(INPUT_KEY,key_mods,0);
        }
        break;
    }
    case GR_EVENT_TYPE_BUTTON_DOWN:
    case GR_EVENT_TYPE_BUTTON_UP: {
        int down = ev->type == GR_EVENT_TYPE_BUTTON_DOWN;
        w = win_by_nx(ev->button.wid, &isclient);
        if((ev->button.changebuttons & MWBUTTON_L) && (!w || !blocked(w)) &&
           scrollbar_input(w,down?1:2,ev->button.rootx,ev->button.rooty))break;
        if (capture_hwnd && (!w || !w->ctl)) {  /* SetCapture: button events go to that window */
            struct wnd *cw = win_get(capture_hwnd);
            if (cw && !blocked(cw)) {
                int ox, oy;
                client_origin(cw, &ox, &oy);
                post_button(cw, down, ev->button.changebuttons, ev->button.buttons,
                            ev->button.rootx - ox, ev->button.rooty - oy,
                            ev->button.rootx, ev->button.rooty, ev->button.time,ev->button.modifiers);
                break;
            }
        }
        if (!w || blocked(w))
            break;
        if(down && mdi_child(w)) {
            u16 hwnd=w->hwnd;set_focus(w);w=win_get(hwnd);if(!w)break;
        }
        if((w->style&WS_MINIMIZE)&&down&&(ev->button.changebuttons&MWBUTTON_L)){
            struct placement *p=placement_get(w,0);u32 now=ev->button.time;
            if(p){if(p->click&&now-p->click<500UL){p->click=0;post(w->hwnd,WM_SYSCOMMAND,0xf120,0,0,0);}else p->click=now;}
            break;
        }
        if(w->ctl&&w->procseg) {
            post_button(w,down,ev->button.changebuttons,ev->button.buttons,ev->button.x,ev->button.y,
                        ev->button.rootx,ev->button.rooty,ev->button.time,ev->button.modifiers);
            break;
        }
        if(w->ctl==CTL_LIST && down && w->list){
            int row=(ev->button.y-2)/12+w->list->top;
            focus_hwnd=w->hwnd;GrSetFocus(w->frame);
            if(row>=0&&row<w->list->count){
                struct wnd *d=win_get(w->parent);w->list->selected=row;paint_control(w);
                if(d)win_send(d,WM_COMMAND,w->id,((u32)1<<16)|w->hwnd);
            }
        }
        if (w->ctl==CTL_EDIT && down) {
            if(w->multiedit){focus_hwnd=w->hwnd;GrSetFocus(w->frame);editmulti_click(w,ev->button.x,ev->button.y);}
            else {u16 h=w->hwnd;u32 order=w->order;set_focus(w);w=win_get(h);if(!w||w->order!=order||focus_hwnd!=h)break;
                w->edit_cursor=(w->style&0x80UL)?single_edit_hit(w,ev->button.x):(u8)strlen(w->title);w->edit_anchor=w->edit_cursor;paint_control(w);}

        }
        if (w->ctl) {                   /* built-in push buttons notify their parent */
            if (w->ctl == CTL_BUTTON && BUTTON_TYPE(w) != BS_GROUPBOX && (ev->button.changebuttons & MWBUTTON_L)) {
                if (down) {
                    w->pressed = 1;
                    paint_control(w);
                } else if (w->pressed) {
                    w->pressed = 0;
                    toggle_button(w);
                    paint_control(w);
                    vlog("w16: button control %u clicked -> WM_COMMAND to %04x\n", w->id, w->parent);
                    post(w->parent, WM_COMMAND, w->id, ((u32)BN_CLICKED << 16) | w->hwnd, ev->button.rootx, ev->button.rooty);
                }
            }
        } else if (isclient) {
            post_button(w, down, ev->button.changebuttons, ev->button.buttons, ev->button.x, ev->button.y,
                        ev->button.rootx, ev->button.rooty, ev->button.time,ev->button.modifiers);
        } else if (down && w->hmenu && menu_bar_click(w, ev->button.x, ev->button.y)) {
            ;                               /* the menu bar opened or chose an item */
        } else if (down)
            frame_press(w, ev);
        break;
    }
    case GR_EVENT_TYPE_MOUSE_POSITION: {
        if (opt_debugport) wlog("MOVE nx=%u x=%d y=%d\n",ev->mouse.wid,ev->mouse.rootx,ev->mouse.rooty);
        struct wnd *t;
        int x = ev->mouse.x, y = ev->mouse.y;
        u16 mk,mouse_buttons=ev->mouse.buttons;
        w = win_by_nx(ev->mouse.wid, &isclient);
        if((!w || !blocked(w)) && scrollbar_input(w,0,ev->mouse.rootx,ev->mouse.rooty))break;
        if (capture_hwnd && (t = win_get(capture_hwnd)) != 0) {
            int ox, oy;
            if (blocked(t)) break;
            client_origin(t, &ox, &oy);
            x = ev->mouse.rootx - ox;
            y = ev->mouse.rooty - oy;
        } else if (!w || !isclient || w->ctl || blocked(w))
            break;
        else
            t = w;
        mk = (mouse_buttons & MWBUTTON_L ? 1 : 0) | (mouse_buttons & MWBUTTON_R ? 2 : 0) |
             (mouse_buttons & MWBUTTON_M ? 16 : 0) |
             (ev->mouse.modifiers & MWKMOD_SHIFT ? 4 : 0) | (ev->mouse.modifiers & MWKMOD_CTRL ? 8 : 0);
        /* like Windows, only the latest position is kept while the program has not read the previous one */
        if (qcount && queue[(qhead + qcount - 1) % QSIZE].msg == WM_MOUSEMOVE &&
            queue[(qhead + qcount - 1) % QSIZE].hwnd == t->hwnd) {
            struct qmsg *m = &queue[(qhead + qcount - 1) % QSIZE];
            m->wp = mk; m->lp = ((u32)(u16)y << 16) | (u16)x; m->x = ev->mouse.rootx; m->y = ev->mouse.rooty;
            m->time = now_ms()-w16_t0;
            queue_input(INPUT_MOUSE,ev->mouse.modifiers,mouse_buttons);
        } else if(post(t->hwnd, WM_MOUSEMOVE, mk, ((u32)(u16)y << 16) | (u16)x, ev->mouse.rootx, ev->mouse.rooty))
            queue_input(INPUT_MOUSE,ev->mouse.modifiers,mouse_buttons);
        break;
    }
    case GR_EVENT_TYPE_CLOSE_REQ:
        w = win_by_nx(ev->general.wid, &isclient);
        if (w)
            post(w->hwnd, WM_CLOSE, 0, 0, 0, 0);
        break;
    }
}

/* ---------------------------------------------------------------- USER entry points */
u32 u_InitApp(u16 ss, u16 ap) { (void)ss; (void)ap; return 1; }

u32 u_PostQuitMessage(u16 ss, u16 ap)
{
    quit_pending = 1;
    quit_code = AW(0);
    vlog("w16: PostQuitMessage(%u)\n", quit_code);
    return 0;
}

/* Normalize SB_CTL to the owning standalone control orientation, never a window axis. */
static struct wnd *scroll_window(u16 hwnd,u16 *axis)
{
    struct wnd *w=win_get(hwnd);u16 bar=*axis;
    if(!w)return 0;
    if(w->ctl==CTL_SCROLL){if(bar!=2)return 0;*axis=bar=w->style&1u;}
    else if(bar>1)return 0;
    if(!(w->scroll_init & (1u<<bar))) {
        w->scroll_min[bar]=0;w->scroll_max[bar]=100;w->scroll_pos[bar]=0;
        w->scroll_init|=1u<<bar;
    }
    return w;
}
static void scroll_redraw(struct wnd *w,u16 redraw)
{
    if(redraw && w->visible) scrollbar_draw(w);
}
u32 u_SetScrollRange(u16 ss,u16 ap)
{
    struct wnd *w;
    u16 bar;
    i16 min,max;
    if(ap>0xfff6) return 0;
    bar=AW(6);min=(i16)AW(4);max=(i16)AW(2);
    if(min>max || (long)max-(long)min>32767L) return 0;
    w=scroll_window(AW(8),&bar);if(!w)return 0;
    w->scroll_min[bar]=min;w->scroll_max[bar]=max;
    if(w->scroll_pos[bar]<min)w->scroll_pos[bar]=min;
    if(w->scroll_pos[bar]>max)w->scroll_pos[bar]=max;
    if(!w->ctl){
        u32 mask=bar?WS_VSCROLL:WS_HSCROLL,wanted=min==max?0:mask;
        if((w->style&mask)!=wanted){show_bars(w,mask,wanted);return 0;}
    }
    scroll_redraw(w,AW(0));return 0; /* Win16 void Pascal */
}
u32 u_SetScrollPos(u16 ss,u16 ap)
{
    struct wnd *w;u16 bar; i16 pos,old;
    if(ap>0xfff8)return 0;
    bar=AW(4);w=scroll_window(AW(6),&bar);if(!w)return 0;
    pos=(i16)AW(2);old=w->scroll_pos[bar];
    if(pos<w->scroll_min[bar])pos=w->scroll_min[bar];
    if(pos>w->scroll_max[bar])pos=w->scroll_max[bar];
    w->scroll_pos[bar]=pos;scroll_redraw(w,AW(0));return (u16)old;
}
u32 u_GetScrollPos(u16 ss,u16 ap)
{
    struct wnd *w;u16 bar;
    if(ap>0xfffc)return 0;
    bar=AW(0);w=scroll_window(AW(2),&bar);return w?(u16)w->scroll_pos[bar]:0;
}
static int scroll_word(u16 seg,u16 off)
{
    return (seg||off) && off<=0xfffe && (((u32)seg<<4)+off)<=0xffffeUL;
}
u32 u_GetScrollRange(u16 ss,u16 ap)
{
    struct wnd *w;u16 bar,lo,ls,hi,hs;
    if(ap>0xfff4)return 0;
    hi=AW(0);hs=AW(2);lo=AW(4);ls=AW(6);bar=AW(8);
    if(!scroll_word(ls,lo)||!scroll_word(hs,hi))return 0;
    w=scroll_window(AW(10),&bar);if(!w)return 0;
    wr16(ls,lo,(u16)w->scroll_min[bar]);wr16(hs,hi,(u16)w->scroll_max[bar]);
    return 0; /* Win16 void Pascal */
}

/* ScrollWindow: redraw the invalidated client from the application's backing
 * store instead of copying obscured screen pixels. This is a genuine Win16
 * invalidation path; no pixel content is synthesized. */
static int move_children(struct wnd *w,int dx,int dy)
{
 int i;u16 hwnd=w->hwnd;
 for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==hwnd){
  long x=(long)wins[i].x+dx,y=(long)wins[i].y+dy;
  if(x< -32768L||x>32767L||y< -32768L||y>32767L)return 0;
 }
 for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==hwnd){
  wins[i].x+=dx;wins[i].y+=dy;placement_moved(&wins[i]);GrMoveWindow(wins[i].frame,wins[i].x,wins[i].y);
 }
 win_invalidate_all(w,1);return 1;
}
u32 u_ScrollWindow(u16 ss,u16 ap)
{
    u16 hwnd=AW(12),ro=AW(4),rs=AW(6),co=AW(0),cs=AW(2);
    int dx=(i16)AW(10),dy=(i16)AW(8);
    struct wnd*w=win_get(hwnd);
    if(!w)return 0;
    if((ro||rs) && (!scroll_word(rs,ro)||ro>0xfff8||((u32)rs<<4)+ro>0xffff8UL))return 0;
    if((co||cs) && (!scroll_word(cs,co)||co>0xfff8||((u32)cs<<4)+co>0xffff8UL))return 0;
    if(!ro&&!rs&&!move_children(w,dx,dy))return 0;
    win_invalidate_all(w,1);
    return 0; /* Win16 void Pascal */
}

/* GetClientRect(hwnd, lpRect) */
u32 u_GetClientRect(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2);
    struct wnd *w = win_get(AW(4));
    wr16(seg, off, 0); wr16(seg, off + 2, 0);
    wr16(seg, off + 4, w ? w->cw : AW(4)==DESKTOP_HWND?scr_w:0); wr16(seg, off + 6, w ? w->ch : AW(4)==DESKTOP_HWND?scr_h:0);
    return 0;
}

/* Only a registered CS_OWNDC class has a persistent client DC.
 * Non-client, desktop and standard-control DCs retain the common path. */
static u16 window_dc(struct wnd *w,int paint)
{
    if(w&&!w->ctl&&w->cls>=0&&w->cls<MAXCLASS&&classes[w->cls].used&&
       (classes[w->cls].style&CS_OWNDC))
        return dc_create_owned(w,paint);
    return dc_create(w,paint);
}

/* BeginPaint(hwnd, lpPaint) */
u32 u_BeginPaint(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2), hdc, ferase = 0;
    struct wnd *w = win_get(AW(4));
    int l, t, r, b;
    if (!w)
        return 0;
    hdc = window_dc(w, 1);
    if (!hdc)
        return 0;
    caret_paint(w->hwnd,1);
    if (!w->invalid)
        win_invalidate_all(w, 0);
    l = w->ul; t = w->ut; r = w->ur; b = w->ub;
#if W16_RM_CLIP
    if(!dc_clip_paint(dc_get(hdc),l,t,r,b)){
        dc_finish_paint(hdc);
        caret_paint(w->hwnd,0);
        return 0;
    }
#endif
    if (w->erase) {
        int owned=dc_get(hdc)->owned;
        u16 hwnd=w->hwnd;u32 order=w->order;
        w->erase = 0;
        ferase = win_send(w, WM_ERASEBKGND, hdc, 0) ? 0 : 1;
        /* The erase callback may destroy the private window and its DC.
         * Do not hand the caller a recycled DC/window slot. */
        if(owned&&(win_get(hwnd)!=w||w->order!=order))return 0;
    }
    w->invalid = 0;
    fzero(seg, off, 32);
    wr16(seg, off + 0, hdc);
    wr16(seg, off + 2, ferase);
    wr16(seg, off + 4, l); wr16(seg, off + 6, t); wr16(seg, off + 8, r); wr16(seg, off + 10, b);
    return hdc;
}

/* EndPaint(hwnd, lpPaint) */
u32 u_EndPaint(u16 ss, u16 ap)
{
    u16 hdc = rd16(AW(2), AW(0));
    struct wnd *w = win_get(AW(4));
    struct dc *d=dc_get(hdc);
    if(d&&d->owned&&(!w||d->w!=w||!d->paint))return 0;
    dc_finish_paint(hdc);
    if (w) {
        caret_paint(w->hwnd,0);
        paint_done(w);
    }
    return 1;
}

static int find_class(u16 off, u16 seg)
{
    char name[24];
    int i, k;
    if (!seg) {
        if (off >= 0xC000 && off < 0xC000 + MAXCLASS && classes[off - 0xC000].used)
            return off - 0xC000;
        return -1;
    }
    fstrncpy_in(name, seg, off, sizeof(name));
    for(k=0;name[k];k++)if(name[k]>='a'&&name[k]<='z')name[k]-=32;
    if(!strcmp(name,"MDICLIENT"))return CLASS_MDICLIENT;
    for (i = 0; i < MAXCLASS; i++) {
        if (!classes[i].used)
            continue;
        for (k = 0; name[k] && classes[i].name[k]; k++) {
            char a = name[k], b = classes[i].name[k];
            if (a >= 'a' && a <= 'z') a -= 32;
            if (b >= 'a' && b <= 'z') b -= 32;
            if (a != b)
                break;
        }
        if (!name[k] && !classes[i].name[k])
            return i;
    }
    return -1;
}

/* SetClassWord(hWnd, GCW_HCURSOR, hCursor): all instances of this
 * registered class share the association. System controls have no entry. */
int cursor_class_uses(u16 h)
{
    int i;
    for(i=0;i<MAXCLASS;i++)if(classes[i].used && classes[i].hcursor==h)return 1;
    return 0;
}

/* Class data belong to an explicitly registered class, never to a built-in
 * control or an arbitrary HWND. All sibling windows refer to the same bytes. */
static int owned_class(struct wnd *w)
{
    return !w||w->ctl||w->cls<0||w->cls>=MAXCLASS||!classes[w->cls].used?-1:w->cls;
}
static u32 class_extra_word(struct wclass *c,i16 index,int set,u16 value)
{
    u16 old;
    if(index<0||!c->extra||c->cbclsextra<2||(u16)index>c->cbclsextra-2)return 0;
    old=c->extra[index]|((u16)c->extra[index+1]<<8);
    if(set){c->extra[index]=(u8)value;c->extra[index+1]=(u8)(value>>8);}
    return old;
}
u32 u_GetClassWord(u16 ss,u16 ap)
{
    struct wclass *c;int i;i16 index;
    if(ap>0xfffcu||(i=owned_class(win_get(AW(2))))<0)return 0;
    c=&classes[i];index=(i16)AW(0);
    switch(index){
    case -10:return c->hbrush;
    case -12:return c->hcursor;
    case -14:return c->hicon;
    case -16:return c->hinst; /* W16 module handles are owned DGROUP handles */
    case -18:return c->cbwndextra;
    case -20:return c->cbclsextra;
    case -26:return c->style;
    }
    return class_extra_word(c,index,0,0);
}
u32 u_SetClassWord(u16 ss,u16 ap)
{
    struct wnd *w;struct wclass *c;u16 old,h;int i;i16 index;
    if(ap>0xfffau)return 0;
    w=win_get(AW(4));h=AW(0);index=(i16)AW(2);
    if((i=owned_class(w))<0)return 0;
    c=&classes[i];
    if(index>=0)return class_extra_word(c,index,1,h);
    /* Keep existing cursor update behavior and unsupported negative writes. */
    if(index!=-12||w->isdialog)return 0;
    old=c->hcursor;c->hcursor=h;
    for(i=0;i<MAXWIN;i++) if(wins[i].used && !wins[i].ctl && !wins[i].isdialog && wins[i].cls==w->cls)
        cursor_class(wins[i].frame,wins[i].client,h);
    return old;
}


/* Case-insensitive exact guest string comparison, with no truncated match. */
static int window_name_matches(const char *name,u16 seg,u16 off)
{
    u16 i;
    if(!seg)return 0;
    for(i=0;;i++){
        unsigned a=(unsigned char)name[i],b;
        if((u32)off+i>0xfffful||((u32)seg<<4)+off+i>=0x100000ul)return 0;
        b=rd8(seg,off+i);
        if(a>='a'&&a<='z')a-='a'-'A';
        if(b>='a'&&b<='z')b-='a'-'A';
        if(a!=b)return 0;
        if(!a)return 1;
    }
}

/* GetClassName(hwnd, buffer, capacity): preserve registration spelling
 * and use the Windows 3.0 names for supported system classes. */
u32 u_GetClassName(u16 ss,u16 ap)
{
    const char *name=0;
    struct wnd *w;
    u16 hwnd,off,seg,sz,len;
    if(ap>0xfff8u || (i16)AW(0)<1)return 0;
    sz=AW(0);off=AW(2);seg=AW(4);hwnd=AW(6);
    if(hwnd==DESKTOP_HWND)name="#32769";
    else if((w=win_get(hwnd))!=0){
        if(w->isdialog
#if PRIVATE_MODELESS_CLASS
           &&w->cls<0
#endif
          )name="#32770";
        else if(w->ctl==CTL_BUTTON)name="Button";
        else if(w->ctl==CTL_EDIT)name="Edit";
        else if(w->ctl==CTL_STATIC)name="Static";
        else if(w->ctl==CTL_LIST)name="ListBox";
        else if(!w->ctl && w->cls==CLASS_MDICLIENT)name="MDIClient";
        else if(!w->ctl && w->cls>=0 && w->cls<MAXCLASS && classes[w->cls].used)
            name=classes[w->cls].name;
    }
    if(!name)return 0;
    len=(u16)strlen(name);
    if(len>=sz)len=sz-1;
    if(!valid_coords(seg,off,len+1))return 0;
    fcopy_out(seg,off,name,len);
    wr8(seg,off+len,0);
    return len;
}

/* FindWindow searches this task's top-level windows, never child controls.
 * W16 has no cross-process Windows window manager. */
u32 u_FindWindow(u16 ss,u16 ap)
{
    u16 co=AW(4),cs=AW(6),to=AW(0),ts=AW(2);int i,ci=-1;
    if(!cs&&co)ci=find_class(co,0);
    for(i=0;i<MAXWIN;i++){
        struct wnd*w=&wins[i];
        if(!w->used||w->parent||w->ctl)continue;
        if(cs||co){
            if(
#if !PRIVATE_MODELESS_CLASS
                w->isdialog||
#endif
                w->cls<0||w->cls>=MAXCLASS)continue;
            if(cs){if(!window_name_matches(classes[w->cls].name,cs,co))continue;}
            else if(ci<0||ci!=w->cls)continue;
        }
        if((ts||to)&&!window_name_matches(w->title,ts,to))continue;
        return w->hwnd;
    }
    return 0;
}

u32 u_BringWindowToTop(u16 ss,u16 ap)
{
    struct wnd*w=win_get(AW(0));
    if(!w)return 0;
    GrRaiseWindow(w->frame);
    if(w->visible&&!(w->style&WS_DISABLED)&&!blocked(w)){
        set_focus(w);
    }
    return 1;
}

/* RegisterClass(lpWndClass) */
u32 u_RegisterClass(u16 ss, u16 ap)
{
    u16 off,seg,noff,nseg,extra;
    struct wclass *c;
    u8 *data=0;
    int i;
    if(ap>0xfffcu)return 0;
    off=AW(0);seg=AW(2);
    if(!valid_coords(seg,off,26))return 0;
    noff=rd16(seg,off+22);nseg=rd16(seg,off+24);
    if (!nseg) {
        wlog("w16: RegisterClass: class atoms are not supported\n");
        return 0;
    }
    if (find_class(noff, nseg) != -1)
        return 0;
    for (i = 0; i < MAXCLASS && classes[i].used; i++)
        ;
    if (i == MAXCLASS) {
        wlog("w16: RegisterClass: class table full (%d)\n", MAXCLASS);
        return 0;
    }
    extra=rd16(seg,off+6);
    if((i16)extra<0||(i16)rd16(seg,off+8)<0)return 0;
    if(extra&&!(data=calloc(1,extra)))return 0;
    c = &classes[i];
    c->cbclsextra=extra;c->extra=data;
    c->used = 1;
    c->style = rd16(seg, off);
    c->procoff = rd16(seg, off + 2); c->procseg = rd16(seg, off + 4);
    c->cbwndextra = rd16(seg, off + 8);
    c->hinst = rd16(seg, off + 10);
    c->hicon = rd16(seg, off + 12);
    c->hcursor = rd16(seg, off + 14);
    c->hbrush = rd16(seg, off + 16);
    {
        char mn[34];
        u16 mid;
        res_name(rd16(seg, off + 18), rd16(seg, off + 20), mn, &mid);
        if (mn[0])
            strncpy(c->menu, mn, sizeof(c->menu) - 1);
        else if (mid)
            sprintf(c->menu, "#%u", mid);
        else
            c->menu[0] = 0;
    }
    fstrncpy_in(c->name, nseg, noff, sizeof(c->name));
    vlog("w16: RegisterClass \"%s\" wndproc %04x:%04x background %04x\n", c->name, c->procseg, c->procoff, c->hbrush);
    return 0xC000 + i;
}

/* CreateWindow(lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam) */
u32 u_CreateWindow(u16 ss, u16 ap)
{
    u16 hinst = AW(4), hmenu = AW(6), parent = AW(8);
    int h = (i16)AW(10), wd = (i16)AW(12), y = (i16)AW(14), x = (i16)AW(16);
    u32 style = AL(18);
    u16 toff = AW(22), tseg = AW(24), coff = AW(26), cseg = AW(28);
    int ci = find_class(coff, cseg), i, b, cap;
    struct wclass *c, builtin;
    struct wnd *w, *pw = 0;
    u32 r;
    int isnull;
    GR_COLOR bg;

    if (ci < 0 && ci!=CLASS_MDICLIENT) return owner_button_create(ss,ap);
    if(ci==CLASS_MDICLIENT) {
        if(!(style&WS_CHILD) || !valid_coords((u16)(AL(0)>>16),(u16)AL(0),4))return 0;
        memset(&builtin,0,sizeof(builtin));builtin.hbrush=13;
    }
    if (style & WS_CHILD) {
        pw = win_get(parent);
        /* Ordinary registered children stay plain/bordered; MDI groups may have frames. */
        if (!pw || pw->active || (style & WS_POPUP) ||
            (pw->cls!=CLASS_MDICLIENT && (style & (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU)) != (style & WS_BORDER)) ||
            wd < 0 || h < 0 || wd > 32760 || h > 32760) {
            wlog("w16: CreateWindow: unsupported child geometry, decoration or parent\n");
            return 0;
        }
    }
    i = win_free_slot();
    if (i == MAXWIN) {
        wlog("w16: CreateWindow: window table full (%d)\n", MAXWIN);
        return 0;
    }
    if(!pw && parent==DESKTOP_HWND)parent=0;
    if(!pw && parent && !win_get(parent))return 0;
    c = ci==CLASS_MDICLIENT ? &builtin : &classes[ci];
    w = win_init_slot(i,ci);
    if (!w) return 0;
    w->style = style;
    if(ci==CLASS_MDICLIENT) {
        u16 po=(u16)AL(0),ps=(u16)(AL(0)>>16);
        w->result=rd16(ps,po); /* borrowed window-menu handle, never owned/freed here */
        w->defid=rd16(ps,po+2);
    }
    if (pw) { w->parent = parent; w->id = hmenu; }
    else if(parent)w->owner=top_window(win_get(parent))->hwnd;
    w->hinst = c->hinst ? c->hinst : hinst;
    w->procoff = c->procoff; w->procseg = c->procseg;
    if (!pw) {
        if (x == (int)(i16)0x8000) { x = scr_w >= 640 ? 0 : 16; y = 12; }
        if (wd == (int)(i16)0x8000) {
            /* VGA card layouts need the available width, not a 32px inset. */
            wd = scr_w >= 640 ? scr_w - (x > 0 ? x : 0) : scr_w - 32;
            h = scr_h - 32;
        }
        /* Some pre-3.0 applications request a full-height main window
         * at the origin with width zero. Keep other minimum sizes intact. */
        if (!wd && !x && !y && h == scr_h && !parent && !(style & WS_POPUP) &&
            w16_mod && w16_mod->expver < 0x0300)
            wd = scr_w;
        if (wd < 40) wd = 40;
        if (h < 30) h = 30;
    }
    w->x = x; w->y = y; w->w = wd; w->h = h;
    b = border_of(style);
    cap = (style & WS_CAPTION) == WS_CAPTION ? CAPH + 1 : 0;
    w->cx = b; w->cy = b + cap; w->cw = wd - 2 * b; w->ch = h - 2 * b - cap;
    if (!pw && hmenu) {
        if(!menu_attach(w,hmenu)){w->used=0;return 0;}
        w->cy+=MENUH;w->ch-=MENUH;
    }
    if (!pw && c->menu[0] && !hmenu) {
        u16 mid = c->menu[0] == '#' ? (u16)atoi(c->menu + 1) : 0;
        /* A small initial frame may grow later; reserve the menu inset now. */
        if (menu_load(w, mid ? 0 : c->menu, mid)) {
            w->cy += MENUH;
            w->ch -= MENUH;
        }
    }
    if (tseg)
        fstrncpy_in(w->title, tseg, toff, 100);
    bg = rgb_to_gr(brush_color(c->hbrush, &isnull));
    if(style & WS_VSCROLL) w->cw-=SCROLLBAR_SIZE;
    if(style & WS_HSCROLL) w->ch-=SCROLLBAR_SIZE;
    if (w->cw < 0) w->cw = 0;
    if (w->ch < 0) w->ch = 0;
    if (c->cbwndextra) {
        w->extra = calloc(1, c->cbwndextra);
        if (!w->extra) { if(w->hmenu)menu_free(w->hmenu); w->used=0; return 0; }
    }
    w->frame = GrNewWindowEx(GR_WM_PROPS_NODECORATE | GR_WM_PROPS_NOMOVE, w->title, pw ? pw->client : GR_ROOT_WINDOW_ID,
                             x < 0 ? 0 : x, y < 0 ? 0 : y, wd ? wd : 1, h ? h : 1, GR_RGB(170, 170, 170));
    if (!w->frame) { free(w->extra); w->extra=0; w->used = 0; return 0; }
    /* Nano-X creation interprets any negative coordinate as auto-placement.
     * Move the still-unmapped frame to preserve Win16 signed positions. */
    if (x < 0 || y < 0) GrMoveWindow(w->frame, x, y);
    w->client = GrNewWindow(w->frame, w->cx, w->cy, w->cw ? w->cw : 1, w->ch ? w->ch : 1, 0, bg, 0);
    if (!w->client) { GrDestroyWindow(w->frame); free(w->extra); w->extra=0; w->used = 0; return 0; }
    GrSelectEvents(w->frame, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_CLOSE_REQ |
                   GR_EVENT_MASK_FOCUS_OUT | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP | GR_EVENT_MASK_BUTTON_UP | GR_EVENT_MASK_MOUSE_POSITION);
    GrSelectEvents(w->client, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_BUTTON_UP |
                   GR_EVENT_MASK_FOCUS_OUT | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP | GR_EVENT_MASK_MOUSE_POSITION);
    cursor_attach(w->frame, w->client);
    if(c->hcursor) cursor_class(w->frame,w->client,c->hcursor);
    vlog("w16: CreateWindow \"%s\" class \"%s\" style %08lx at %d,%d %dx%d -> hwnd %04x (client %dx%d)\n",
          w->title, c->name, (unsigned long)style, x, y, wd, h, w->hwnd, w->cw, w->ch);

    /* WM_CREATE with a CREATESTRUCT on the program stack, as USER does */
    {
        u16 cs_off = w16_app_sp - 40, save = w16_app_sp, aseg = w16_app_ss;
        fzero(aseg, cs_off, 32);
        wr32(aseg, cs_off + 0, AL(0));          /* lpCreateParams */
        wr16(aseg, cs_off + 4, hinst);
        wr16(aseg, cs_off + 6, hmenu);
        wr16(aseg, cs_off + 8, parent);
        wr16(aseg, cs_off + 10, h); wr16(aseg, cs_off + 12, wd);
        wr16(aseg, cs_off + 14, y); wr16(aseg, cs_off + 16, x);
        wr32(aseg, cs_off + 18, style);
        wr16(aseg, cs_off + 22, toff); wr16(aseg, cs_off + 24, tseg);
        wr16(aseg, cs_off + 26, coff); wr16(aseg, cs_off + 28, cseg);
        w16_app_sp = cs_off;
        r = win_send(w, WM_CREATE, 0, ((u32)aseg << 16) | cs_off);
        w16_app_sp = save;
    }
    if (r == 0xFFFFFFFFul) {
        vlog("w16: WM_CREATE returned -1; window destroyed\n");
        dc_destroy_owned(w);
        GrDestroyWindow(w->frame);
        free(w->extra); w->extra=0;
        w->used = 0;
        return 0;
    }
    if(pw)GrLowerWindow(w->frame); /* ordinary sibling insertion */
    if (style & WS_VISIBLE) {
        if (w->cw && w->ch) GrMapWindow(w->client);
        if (w->w && w->h) GrMapWindow(w->frame);
        w->visible = 1;
        win_invalidate_all(w, 1);
        if(pw && pw->cls==CLASS_MDICLIENT)mdi_activate(pw,w->hwnd);
    }
    return w->used?w->hwnd:0;
}

/* MoveWindow(hwnd, x, y, width, height, repaint). Empty Win16 clients
 * retain a one-pixel Nano-X backing window which must stay unmapped. */
static u32 move_window(u16 hwnd,int x,int y,int wd,int h,int repaint)
{
    struct wnd *w=win_get(hwnd);
    int moved, resized, cw, ch;GR_WINDOW_ID native;
    if(!w || wd<0 || h<0 || wd>32760 || h>32760) return 0;
    native=w->frame;
    moved=w->x!=x || w->y!=y;
    resized=w->w!=wd || w->h!=h;
    cw=wd-w->cx-(w->ctl?0:border_of(w->style));
    ch=h-w->cy-(w->ctl?0:border_of(w->style));
    if(w->style & WS_VSCROLL)cw-=SCROLLBAR_SIZE;
    if(w->style & WS_HSCROLL)ch-=SCROLLBAR_SIZE;
    if(cw<0) cw=0;
    if(ch<0) ch=0;
    if(w->style&WS_MINIMIZE)cw=ch=0;
    w->x=x;w->y=y;w->w=wd;w->h=h;w->cw=cw;w->ch=ch;
    placement_moved(w);
    GrMoveWindow(w->frame,x,y);
    if(!cw || !ch) GrUnmapWindow(w->client);
    if(!wd || !h) GrUnmapWindow(w->frame);
    GrResizeWindow(w->frame,wd?wd:1,h?h:1);
    if(w->client!=w->frame)
        GrResizeWindow(w->client,cw?cw:1,ch?ch:1);
    if(w->visible) {
        if(cw && ch) GrMapWindow(w->client);
        if(wd && h) GrMapWindow(w->frame);
    }
    if(!cw || !ch) w->invalid=0;
    if(moved) win_send(w,WM_MOVE,0,((u32)(u16)(y+w->cy)<<16)|(u16)(x+w->cx));
    if(win_get(hwnd)!=w||w->frame!=native) return 1;
    if(resized) win_send(w,WM_SIZE,(w->style&WS_MINIMIZE)?1:(w->style&WS_MAXIMIZE)?2:0,((u32)(u16)ch<<16)|(u16)cw);
    if(win_get(hwnd)!=w||w->frame!=native) return 1;
    if(repaint) {
        win_invalidate_all(w,1);
        if(w->visible && w->invalid) win_send(w,WM_PAINT,0,0);
    }
    return 1;
}

/* Apply both non-client bar changes in one layout pass. */
static int show_bars(struct wnd *w,u32 mask,u32 wanted)
{
 u16 hwnd=w->hwnd;GR_WINDOW_ID frame=w->frame;int cw=w->cw,ch=w->ch;
 u32 style=(w->style&~mask)|(wanted&mask);
 if(style==w->style)return 1;
 w->style=style;scrollbar_forget(hwnd);
 if(!move_window(hwnd,w->x,w->y,w->w,w->h,0))return 0;
 if(cw!=w->cw||ch!=w->ch)win_send(w,WM_SIZE,0,((u32)(u16)w->ch<<16)|(u16)w->cw);
 if(win_get(hwnd)!=w||w->frame!=frame)return 1;
 win_invalidate_all(w,1);
 if(w->visible)GrClearArea(w->frame,0,0,w->w,w->h,1);
 return 1;
}
/* ShowScrollBar(hwnd, bar, show). SB_CTL needs a real scrollbar control,
 * which the current control backend does not yet provide. */
u32 u_ShowScrollBar(u16 ss,u16 ap)
{
 struct wnd *w;u16 bar;u32 bits;
 if(ap>0xfffau)return 0;
 bar=AW(2);w=win_get(AW(4));
 if(!w||w->ctl||(bar!=0&&bar!=1&&bar!=3))return 0;
 bits=bar==0?WS_HSCROLL:bar==1?WS_VSCROLL:WS_HSCROLL|WS_VSCROLL;
 return show_bars(w,bits,AW(0)?bits:0);
}
/* Win3 child ranges are rebased to the current client origin (position 0).
 * Negative child coordinates remain reachable. The selected bars are solved
 * together because adding either one reduces the other client dimension. */
static void calc_child_scroll(struct wnd *w,u16 axis)
{
 long left=0,top=0,right=0,bottom=0,lo[2],hi[2];
 int i,pass,hbar,vbar,fullw,fullh,cw,ch;u32 mask,wanted=0;
 u16 hwnd;GR_WINDOW_ID frame;
 if(!w||w->ctl||(axis!=0&&axis!=1&&axis!=3)||(w->scroll_init&0x80)||w->style&0x20000000UL)return;
 hwnd=w->hwnd;frame=w->frame;
 for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==hwnd&&wins[i].visible){
  struct wnd *c=&wins[i];long r=(long)c->x+c->w,b=(long)c->y+c->h;
  if(c->style&0x01000000UL){left=top=right=bottom=0;break;}
  if(c->x<left)left=c->x;
  if(c->y<top)top=c->y;
  if(r>right)right=r;
  if(b>bottom)bottom=b;
 }
 mask=axis==0?WS_HSCROLL:axis==1?WS_VSCROLL:WS_HSCROLL|WS_VSCROLL;
 fullw=w->w-w->cx-border_of(w->style);
 fullh=w->h-w->cy-border_of(w->style);
 if(fullw<0)fullw=0;
 if(fullh<0)fullh=0;
 hbar=!(mask&WS_HSCROLL)&&!!(w->style&WS_HSCROLL);
 vbar=!(mask&WS_VSCROLL)&&!!(w->style&WS_VSCROLL);
 for(pass=0;pass<3;pass++){
  cw=fullw-(vbar?SCROLLBAR_SIZE:0);ch=fullh-(hbar?SCROLLBAR_SIZE:0);
  if(cw<0)cw=0;
  if(ch<0)ch=0;
  if(mask&WS_HSCROLL)hbar=left<0||right>cw;
  if(mask&WS_VSCROLL)vbar=top<0||bottom>ch;
 }
 cw=fullw-(vbar?SCROLLBAR_SIZE:0);ch=fullh-(hbar?SCROLLBAR_SIZE:0);
 if(cw<0)cw=0;
 if(ch<0)ch=0;
 lo[0]=left;lo[1]=top;hi[0]=right>cw?right-cw:0;hi[1]=bottom>ch?bottom-ch:0;
 for(i=0;i<2;i++)if((axis==3||axis==i)&&(lo[i]<-32768L||hi[i]>32767L||hi[i]-lo[i]>32767L))return;
 if(hbar)wanted|=WS_HSCROLL;
 if(vbar)wanted|=WS_VSCROLL;
 for(i=0;i<2;i++)if(axis==3||axis==i){
  w->scroll_min[i]=(i16)lo[i];w->scroll_max[i]=(i16)hi[i];w->scroll_pos[i]=0;w->scroll_init|=1u<<i;
 }
 w->scroll_init|=0x80;
 show_bars(w,mask,wanted);
 if(win_get(hwnd)!=w||w->frame!=frame)return;
 w->scroll_init&=~0x80;
 scroll_redraw(w,1);
}
u32 u_CalcChildScroll(u16 ss,u16 ap)
{if(ap<=0xfffcu)calc_child_scroll(win_get(AW(2)),AW(0));return 0;}
static void scroll_children(struct wnd *w,u16 msg,u16 code,i16 thumb)
{
 int bar,length,delta;long pos;u16 old;
 if(!w||w->ctl||(msg!=WM_HSCROLL&&msg!=WM_VSCROLL))return;
 bar=msg==WM_VSCROLL;
 if(code==8){calc_child_scroll(w,bar);return;}
 if(code==5)return; /* Win3 waits for SB_THUMBPOSITION, not SB_THUMBTRACK. */
 if(!(w->scroll_init&(1u<<bar)))return;
 pos=w->scroll_pos[bar];old=(u16)pos;length=(bar?w->ch:w->cw)/2;
 switch(code){
 case 0:pos-=SCROLLBAR_SIZE;break;case 1:pos+=SCROLLBAR_SIZE;break;
 case 2:pos-=length;break;case 3:pos+=length;break;
 case 4:pos=thumb;break;case 6:pos=w->scroll_min[bar];break;
 case 7:pos=w->scroll_max[bar];break;default:return;
 }
 if(pos<w->scroll_min[bar])pos=w->scroll_min[bar];
 if(pos>w->scroll_max[bar])pos=w->scroll_max[bar];
 delta=(i16)old-pos;
 if(!move_children(w,bar?0:delta,bar?delta:0))return;
 w->scroll_pos[bar]=(i16)pos;scroll_redraw(w,1);
}
u32 u_ScrollChildren(u16 ss,u16 ap)
{if(ap<=0xfff6u)scroll_children(win_get(AW(8)),AW(6),AW(4),(i16)AW(0));return 0;}

u32 u_MoveWindow(u16 ss,u16 ap)
{
    return move_window(AW(10),(i16)AW(8),(i16)AW(6),(i16)AW(4),(i16)AW(2),AW(0));
}
/* SetWindowPos(hwnd,insertAfter,x,y,cx,cy,flags). Screen top/bottom ordering
 * is real Nano-X stacking; arbitrary sibling and topmost policies fail. */
u32 u_SetWindowPos(u16 ss,u16 ap)
{
    u16 flags=AW(0),after=AW(10),hwnd=AW(12);
    int x=(i16)AW(8),y=(i16)AW(6),width=(i16)AW(4),height=(i16)AW(2);
    struct wnd*w=win_get(hwnd);
    vlog("w16: SetWindowPos hwnd=%04x after=%04x xy=%d,%d size=%d,%d flags=%04x\n",hwnd,after,x,y,width,height,flags);
    if(!w||(flags&~0x03df)||(!(flags&4)&&after!=0&&after!=1))return 0;
    if(flags&2){x=w->x;y=w->y;}if(flags&1){width=w->w;height=w->h;}
    if(!move_window(hwnd,x,y,width,height,!(flags&8)))return 0;
    w=win_get(hwnd);if(!w)return 1;
    if(!(flags&4)){if(after==0)GrRaiseWindow(w->frame);else GrLowerWindow(w->frame);}
    if(flags&0x80){GrUnmapWindow(w->frame);w->visible=0;w->style&=~WS_VISIBLE;}
    else if(flags&0x40){
        if(w->cw&&w->ch)GrMapWindow(w->client);
        if(w->w&&w->h)GrMapWindow(w->frame);
        w->visible=1;w->style|=WS_VISIBLE;
        if(!(flags&8))win_invalidate_all(w,1);
    }
    if(flags&0x80)mdi_release(w);
    w=win_get(hwnd);if(!(flags&0x10)&&w&&w->visible)set_focus(w);
    return 1;
}

/* Focus belongs to a Win16 window, not the last mapped native child.
 * Notify synchronously so a top-level WM_SETFOCUS handler can choose its
 * editing child. A reentrant SetFocus from WM_KILLFOCUS wins. */
static void focus_notice(struct wnd*w,u16 msg,u16 other)
{
    if(w->ctl==CTL_EDIT&&!w->procseg){
        struct wnd*p=win_get(w->parent);
        if(p)win_send(p,WM_COMMAND,w->id,((u32)(msg==WM_SETFOCUS?0x0100:0x0200)<<16)|w->hwnd);
    }else win_send(w,msg,other,0);
}
static u16 set_focus(struct wnd *w)
{
    u16 prev=focus_hwnd, target=w?w->hwnd:0,notified;
    u32 target_order;
    struct wnd *old=win_get(prev),*child=mdi_child(w);
    if(w&&blocked(w))return prev;
    if(child && !(child->style&WS_MINIMIZE)) {
        struct wnd *c=win_get(child->parent);
        if(c->mdi_active!=child->hwnd && !mdi_activate(c,child->hwnd))return prev;
        w=win_get(target);if(!w)return prev;
    }
    if(focus_hwnd==target)return prev;
    target_order=w?w->order:0;
    notified=focus_hwnd;old=win_get(notified);
    focus_hwnd=target;
    if(old)focus_notice(old,0x0008,target); /* WM_KILLFOCUS */
    if(focus_hwnd!=target)return prev;
    w=win_get(target);
    if(w&&w->order==target_order){GrSetFocus(w->ctl||(w->style&WS_MINIMIZE)?w->frame:w->client);focus_notice(w,WM_SETFOCUS,notified);}
    return prev;
}

/* One state word per client; Win16 WM_MDIACTIVATE uses a BOOL wParam and
 * MAKELONG(activating, deactivating), unlike the Win32 message convention. */
static struct wnd *mdi_child(struct wnd *w)
{
 int n;struct wnd *p;
 for(n=0;w&&n<MAXWIN;n++,w=p) {
  p=win_get(w->parent);if(!p)return 0;
  if(p->cls==CLASS_MDICLIENT)return w;
 }
 return 0;
}
static int mdi_eligible(struct wnd *c,struct wnd *w)
{ return w && w->parent==c->hwnd && !w->ctl && !w->active && w->visible && !(w->style&(WS_DISABLED|WS_MINIMIZE)); }
static u16 mdi_successor(struct wnd *c,u16 exclude,int reverse)
{
 u16 first=window_relative(c->hwnd,5),h;struct wnd *w=win_get(exclude);
 int wrapped=0;
 if(exclude&&(!w||w->parent!=c->hwnd))return 0;
 h=exclude?window_relative(exclude,reverse?3:2):(reverse&&first?window_relative(first,1):first);
 for(;;) {
  if(!h) {if(wrapped)return 0;wrapped=1;h=reverse&&first?window_relative(first,1):first;if(!h)return 0;}
  if(h==exclude)return 0;
  if(mdi_eligible(c,win_get(h)))return h;
  h=window_relative(h,reverse?3:2);
 }
}
static int mdi_activate(struct wnd *c,u16 hwnd)
{
 struct wnd *w,*old;u16 before,serial,client;u32 pair;int isclient,focused;
 if(!c || !c->used || c->cls!=CLASS_MDICLIENT || c->active)return 0;
 if(hwnd&&!mdi_eligible(c,win_get(hwnd)))return 0;
 before=c->mdi_active;if(before==hwnd)return 1;
 client=c->hwnd;serial=++mdi_serial;pair=((u32)before<<16)|hwnd;
 focused=top_window(win_by_nx(GrGetFocus(),&isclient))==top_window(c);
 c->mdi_active=hwnd;
 old=win_get(before);if(old)win_send(old,0x0086,0,0);
 if(serial!=mdi_serial || !win_get(client) || c->active)return 0;
 old=win_get(before);if(old)win_send(old,WM_MDIACTIVATE,0,pair);
 if(serial!=mdi_serial || !win_get(client) || c->active)return 0;
 w=win_get(hwnd);
 if(hwnd) {
  if(!mdi_eligible(c,w)) {c->mdi_active=0;return 0;}
  GrRaiseWindow(w->frame);win_send(w,0x0086,1,0);
  if(serial!=mdi_serial || !win_get(client) || c->active)return 0;
  w=win_get(hwnd);if(!mdi_eligible(c,w)){c->mdi_active=0;return 0;}
  win_send(w,WM_MDIACTIVATE,1,pair);
 }
 if(serial!=mdi_serial || !win_get(client) || c->active)return 0;
 if(focused) {w=hwnd?win_get(hwnd):c;if(w)set_focus(w);}
 return c->mdi_active==hwnd;
}
static void mdi_release(struct wnd *w)
{
 struct wnd *c=w?win_get(w->parent):0;
 if(!c || c->cls!=CLASS_MDICLIENT || c->mdi_active!=w->hwnd)return;
 if(c->active){c->mdi_active=0;return;}
 mdi_activate(c,mdi_successor(c,w->hwnd,0));
}

static struct placement *placement_get(struct wnd *w,int create)
{
 struct placement *p;
 for(p=placements;p;p=p->next)if(p->hwnd==w->hwnd&&p->frame==w->frame)return p;
 if(!create)return 0;
 p=calloc(1,sizeof(*p));if(!p)return 0;
 p->hwnd=w->hwnd;p->frame=w->frame;p->x=w->x;p->y=w->y;p->w=w->w;p->h=w->h;p->ix=p->iy=-1;
 p->next=placements;placements=p;return p;
}
static void placement_moved(struct wnd *w)
{
 struct placement *p=placement_get(w,0);if(!p||p->busy)return;
 if(w->style&WS_MINIMIZE){p->ix=w->x;p->iy=w->y;}
 else if(!(w->style&WS_MAXIMIZE)){p->x=w->x;p->y=w->y;p->w=w->w;p->h=w->h;}
}
static void placement_forget(struct wnd *w)
{
 struct placement **link=&placements,*p;
 while((p=*link)!=0){
  if(p->hwnd==w->hwnd&&p->frame==w->frame){*link=p->next;free(p);return;}
  link=&p->next;
 }
}
static void icon_position(struct wnd *w,struct placement *p)
{
 struct wnd *parent=win_get(w->parent);int width=parent?parent->cw:scr_w,height=parent?parent->ch:scr_h;
 int col,cols=width/ICON_WIDTH,row,i,n,found;
 if(p->ix!=-1)return;
 if(cols<1)cols=1;
 for(n=0;n<MAXWIN;n++){
  col=n%cols;row=n/cols;p->ix=col*ICON_WIDTH;p->iy=(height>ICON_HEIGHT?height-ICON_HEIGHT:0)-row*ICON_STEP_Y;
  found=0;
  for(i=0;i<MAXWIN;i++){
   struct wnd *other=&wins[i];
   if(other!=w&&other->used&&other->visible&&other->parent==w->parent&&(other->style&WS_MINIMIZE)&&
      other->x<p->ix+ICON_WIDTH&&other->x+other->w>p->ix&&other->y<p->iy+ICON_HEIGHT&&other->y+other->h>p->iy){found=1;break;}
  }
  if(!found)return;
 }
}
/* Geometry and the minimized flag change together before WM_SIZE. A busy
 * sparse record protects the saved normal rectangle during that resize. */
static int show_window(struct wnd *w,u16 cmd)
{
 struct placement *p;struct wnd *parent;u16 hwnd=w->hwnd,prev=w->visible;GR_WINDOW_ID frame=w->frame;
 u32 mode=w->style&(WS_MINIMIZE|WS_MAXIMIZE),target=mode;int x,y,wd,h,resized;
 p=placement_get(w,0);
 if(cmd>9||(p&&p->busy))return prev;
 if(!cmd){GrUnmapWindow(frame);w->visible=0;w->style&=~WS_VISIBLE;mdi_release(w);return prev;}
 if(cmd==2||cmd==6||cmd==7)target=WS_MINIMIZE;
 else if(cmd==3)target=WS_MAXIMIZE;
 else if(cmd==1||cmd==4||cmd==9)target=0;
 p=placement_get(w,0);
 if(cmd==9&&mode==WS_MINIMIZE&&p&&p->restoremax)target=WS_MAXIMIZE;
 if(mode!=target){
  p=placement_get(w,1);if(!p||p->busy)return prev;
  p->busy=1;
  if(mode==WS_MINIMIZE){
   int allowed=win_send(w,WM_QUERYOPEN,0,0)!=0;
   if(win_get(hwnd)!=w||w->frame!=frame)return prev;
   p=placement_get(w,0);if(!p)return prev;
   if(!allowed){p->busy=0;return prev;}
  }
  x=p->x;y=p->y;wd=p->w;h=p->h;
  if(target==WS_MINIMIZE){p->restoremax=mode==WS_MAXIMIZE;icon_position(w,p);x=p->ix;y=p->iy;wd=ICON_WIDTH;h=ICON_HEIGHT;}
  else if(target==WS_MAXIMIZE){parent=win_get(w->parent);x=y=0;wd=parent?parent->cw:scr_w;h=parent?parent->ch:scr_h;}
  if(wd<0||h<0||wd>32760||h>32760){p->busy=0;return prev;}
  p->busy=1;w->style=(w->style&~(WS_MINIMIZE|WS_MAXIMIZE))|target;
  resized=w->w!=wd||w->h!=h;
  move_window(hwnd,x,y,wd,h,0);
  if(win_get(hwnd)!=w||w->frame!=frame)return prev;
  p=placement_get(w,0);if(p)p->busy=0;
  if(!resized)win_send(w,WM_SIZE,target==WS_MINIMIZE?1:target==WS_MAXIMIZE?2:0,((u32)(u16)w->ch<<16)|(u16)w->cw);
  if(win_get(hwnd)!=w||w->frame!=frame)return prev;
  w->shown=1;
  if(target==WS_MINIMIZE){w->invalid=0;mdi_release(w);}
 }
 if(win_get(hwnd)!=w||w->frame!=frame)return prev;
 if(w->cw&&w->ch&&!(w->style&WS_MINIMIZE))GrMapWindow(w->client);
 if(w->w&&w->h)GrMapWindow(frame);
 w->visible=1;w->style|=WS_VISIBLE;
 if(!w->shown){w->shown=1;win_send(w,WM_SIZE,(w->style&WS_MINIMIZE)?1:(w->style&WS_MAXIMIZE)?2:0,((u32)(u16)w->ch<<16)|(u16)w->cw);}
 if(win_get(hwnd)!=w||w->frame!=frame)return prev;
 if(w->style&WS_MINIMIZE){w->invalid=0;GrClearArea(frame,0,0,w->w,w->h,1);}
 else win_invalidate_all(w,1);
 if(cmd!=4&&cmd!=6&&cmd!=7&&cmd!=8){
  struct wnd *child=mdi_child(w);
  if(child==w&&!(w->style&WS_MINIMIZE))mdi_activate(win_get(w->parent),hwnd);
  else if (!w->parent) {
    u16 h=w->hwnd;
    int changed = focus_hwnd != h;
    set_focus(w);
    w=win_get(h);
    if (changed && w && focus_hwnd == h) {
        win_send(w, 0x001c, 1, 0);
        w=win_get(h);
        if(w) win_send(w,0x0006,1,0);
    }
  }
 }
 return prev;
}
u32 u_ShowWindow(u16 ss,u16 ap)
{return ap<=0xfffcu&&win_get(AW(2))?show_window(win_get(AW(2)),AW(0)):0;}
u32 u_OpenIcon(u16 ss,u16 ap)
{
    struct wnd *w = ap <= 0xfffeu ? win_get(AW(0)) : 0;
    if (!w || !(w->style & WS_MINIMIZE)) return 0;
    show_window(w, 9); /* SW_RESTORE */
    return 1;
}
/* Win3 private placement ABI: hwnd, optional RECT far*, optional POINT far*. */
u32 u_GetInternalWindowPos(u16 ss,u16 ap)
{
 struct wnd *w;struct placement *p;u16 ro,rs,po,ps;
 if(ap>0xfff6u)return 0;
 po=AW(0);ps=AW(2);ro=AW(4);rs=AW(6);w=win_get(AW(8));
 if(!w||w->ctl||((ro||rs)&&!valid_coords(rs,ro,8))||((po||ps)&&!valid_coords(ps,po,4)))return 0;
 p=placement_get(w,1);if(!p)return 0;
 if(!(w->style&(WS_MINIMIZE|WS_MAXIMIZE)))placement_moved(w);
 if(ro||rs){wr16(rs,ro,p->x);wr16(rs,ro+2,p->y);wr16(rs,ro+4,(u16)((long)p->x+p->w));wr16(rs,ro+6,(u16)((long)p->y+p->h));}
 if(po||ps){wr16(ps,po,p->ix);wr16(ps,po+2,p->iy);}
 return w->style&WS_MINIMIZE?2:w->style&WS_MAXIMIZE?3:1;
}
/* Win3 returns AX=1 on success. Null/-1 icon x resets its saved position. */
u32 u_SetInternalWindowPos(u16 ss,u16 ap)
{
 struct wnd *w;struct placement *p;u16 po,ps,ro,rs,cmd,hwnd;GR_WINDOW_ID frame;int x,y,wd,h;
 if(ap>0xfff4u)return 0;
 po=AW(0);ps=AW(2);ro=AW(4);rs=AW(6);cmd=AW(8);hwnd=AW(10);w=win_get(hwnd);
 if(!w||w->ctl||cmd>9||((ro||rs)&&!valid_coords(rs,ro,8))||((po||ps)&&!valid_coords(ps,po,4)))return 0;
 x=w->x;y=w->y;wd=w->w;h=w->h;
 if(ro||rs){long a,b;x=(i16)rd16(rs,ro);y=(i16)rd16(rs,ro+2);a=(long)(i16)rd16(rs,ro+4)-x;b=(long)(i16)rd16(rs,ro+6)-y;if(a<0||a>32760||b<0||b>32760)return 0;wd=(int)a;h=(int)b;}
 p=placement_get(w,1);if(!p||p->busy)return 0;frame=w->frame;
 if(ro||rs){p->x=x;p->y=y;p->w=wd;p->h=h;}
 p->ix=p->iy=-1;
 if((po||ps)&&(i16)rd16(ps,po)!=-1){p->ix=(i16)rd16(ps,po);p->iy=(i16)rd16(ps,po+2);}
 p->busy=1;
 if(w->style&WS_MINIMIZE){if(p->ix!=-1)move_window(hwnd,p->ix,p->iy,w->w,w->h,0);}
 else if(!(w->style&WS_MAXIMIZE)&&(ro||rs))move_window(hwnd,x,y,wd,h,0);
 if(win_get(hwnd)!=w||w->frame!=frame)return 1;
 p=placement_get(w,0);if(p)p->busy=0;
 show_window(w,cmd);return 1;
}
u32 u_ArrangeIconicWindows(u16 ss,u16 ap)
{
 struct wnd *parent;int width,height,cols,n=0,i;u16 ph;
 if(ap>0xfffeu)return 0;
 ph=AW(0);parent=win_get(ph);if(ph!=0&&ph!=DESKTOP_HWND&&!parent)return 0;
 if(ph==DESKTOP_HWND)ph=0;
 width=parent?parent->cw:scr_w;height=parent?parent->ch:scr_h;cols=width/ICON_WIDTH;if(cols<1)cols=1;
 for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==ph&&wins[i].visible&&(wins[i].style&WS_MINIMIZE)){
  struct wnd *w=&wins[i];struct placement *p=placement_get(w,1);u16 hwnd=w->hwnd;GR_WINDOW_ID frame=w->frame;int x=(n%cols)*ICON_WIDTH,y=(height>ICON_HEIGHT?height-ICON_HEIGHT:0)-(n/cols)*ICON_STEP_Y;
  if(!p)return 0;
  p->ix=x;p->iy=y;n++;move_window(hwnd,x,y,ICON_WIDTH,ICON_HEIGHT,0);
  if(win_get(hwnd)==w&&w->frame==frame)GrClearArea(frame,0,0,w->w,w->h,1);
 }
 return n?ICON_STEP_Y:0;
}

/* forget the built-in controls of a destroyed dialog (their Nano-X windows go with the parent) */
static void free_controls(u16 parent)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && wins[i].ctl && wins[i].parent == parent) {
            purge(wins[i].hwnd);
            clipboard_window_gone(wins[i].hwnd);
            if(focus_hwnd==wins[i].hwnd)focus_hwnd=0;
            if(capture_hwnd==wins[i].hwnd)capture_hwnd=0;
            if(f10_default==wins[i].hwnd)f10_default=0;
            if (keyup_hwnd == wins[i].hwnd)
                keyup_pending = 0;
            if (wins[i].icon)
                free(wins[i].icon);
            wins[i].icon = 0;
            editmulti_free(&wins[i]);
            free(wins[i].extra); wins[i].extra = 0;
            if(wins[i].list){filelist_clear(wins[i].list);free(wins[i].list);wins[i].list=0;}
            wins[i].used = 0;
        }
}

static void destroy_window(struct wnd *w)
{
    u16 hwnd = w->hwnd;
    int i;
    if (w->active)                      /* already being destroyed (re-entered from WM_DESTROY) */
        return;
    w->active = 1;
    clipboard_owner_destroying(hwnd); /* owner is live until WM_RENDERALLFORMATS completes */
    mdi_release(w);
    vlog("w16: DestroyWindow %04x\n", hwnd);
    win_send(w, WM_DESTROY, 0, 0);
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && !wins[i].ctl && (wins[i].parent == hwnd || wins[i].owner == hwnd)) {
            /* Modal windows finish through run_dialog, which owns their teardown. */
            if(wins[i].isdialog==1)wins[i].ended=1;
            else destroy_window(&wins[i]);
        }
    win_send(w, WM_NCDESTROY, 0, 0);
    dc_destroy_owned(w);
    caret_destroy(hwnd);
    menu_close_for(hwnd);
    menu_release_system(w);
    GrDestroyWindow(w->frame);          /* also destroys the Nano-X windows of its controls */
    kill_timers(hwnd);
    if (capture_hwnd == hwnd)
        capture_hwnd = 0;
    if(sysmodal_hwnd==hwnd)sysmodal_hwnd=0;
    if (focus_hwnd == hwnd)
        focus_hwnd = 0;
    if (w->hmenu)
        menu_free(w->hmenu);
    w->hmenu = 0;
    purge(hwnd);
    clipboard_window_gone(hwnd);
    if(f10_default==hwnd)f10_default=0;
    if (keyup_hwnd == hwnd)
        keyup_pending = 0;
    free_controls(hwnd);
    editmulti_free(w);
    free(w->extra); w->extra=0;
    placement_forget(w);
    w->used = 0;
}

/* DestroyWindow(hwnd) */
u32 u_DestroyWindow(u16 ss, u16 ap)
{
    struct wnd *w = win_get(AW(0));
    if (!w)
        return 0;
    destroy_window(w);
    return 1;
}

/* Windows 3.0: ExitWindows(DWORD reserved, WORD DOS return code).
 * Query top-level windows before committing; the default procedure consents.
 * Keep identities on the stack so callbacks may destroy/reuse window slots.
 * Single-task session only: other participants cause a truthful refusal. */
u32 u_ExitWindows(u16 ss,u16 ap)
{
 u16 ids[MAXWIN],n=0,i,queried=0,code=AW(0);GR_WINDOW_ID frames[MAXWIN];
 int agree=1,dialog;struct wnd *w;
 if(AL(2)||!session_end_begin())return 0;
 for(i=0;i<MAXWIN;i++)if(wins[i].used&&!wins[i].ctl&&!(wins[i].style&WS_CHILD)) {
  ids[n]=wins[i].hwnd;frames[n++]=wins[i].frame;
 }
 for(i=0;i<n;i++) {
  queried=i+1;w=win_get(ids[i]);
  if(w&&w->frame==frames[i]) {
   /* FALSE from a dialog procedure leaves this to its default handler. */
   dialog=w->isdialog;
   if(!win_send(w,WM_QUERYENDSESSION,0,0)&&!dialog){agree=0;break;}
  }
 }
 for(i=0;i<queried;i++) {
  w=win_get(ids[i]);if(w&&w->frame==frames[i])win_send(w,WM_ENDSESSION,agree,0);
 }
 if(!agree){session_end_cancel();return 0;}
 w16_exit16(code);return 0;
}

/* Minimal MDI lifecycle. Layout, activation and menu merging remain separate. */
static u32 mdi_message(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
    u16 ss=w16_app_ss,save=w16_app_sp,ap,off=(u16)lp,seg=(u16)(lp>>16),id;
    u32 style,r; int x,y,wd,h,i,tries;
    struct wnd *child;
    if(msg==0x0086){child=win_get(w->mdi_active);if(mdi_eligible(w,child))win_send(child,msg,wp,lp);}
    if(msg==WM_HSCROLL||msg==WM_VSCROLL){scroll_children(w,msg,wp,(i16)lp);return 0;}
    if(msg==WM_MDIGETACTIVE){child=win_get(w->mdi_active);return w->mdi_active|((child&&(child->style&WS_MAXIMIZE))?0x10000UL:0);}
    if(msg==WM_MDIACTIVATE){mdi_activate(w,wp);return 0;}
    if(msg==WM_MDINEXT) {
        u16 current=wp?wp:w->mdi_active;
        id=mdi_successor(w,current,lp!=0);
        if(id) {
            child=win_get(current);
            /* Forward cycling rotates the old child to the bottom; simply
             * raising the successor would toggle the first two forever. */
            if(!lp && child)GrLowerWindow(child->frame);
            mdi_activate(w,id);
        }
        return 0;
    }
    if(msg==WM_SETFOCUS && w->mdi_active) {
        child=win_get(w->mdi_active);if(mdi_eligible(w,child))set_focus(child);return 0;
    }
    if(msg==WM_MDIDESTROY) {
        child=win_get(wp);
        if(child && !child->ctl && child->parent==w->hwnd)destroy_window(child);
        return 0;
    }
    if(msg==WM_MDICREATE) {
        if(w->active || !valid_coords(seg,off,26) || save<112)return 0;
        style=rd32(seg,off+18);
        /* Minimized/maximized creation needs the activation/layout machinery. */
        if(style&0x21000000UL)return 0;
        style=(w->style&1)?(style|WS_CHILD):(WS_CHILD|WS_VISIBLE|0x04cf0000UL);
        x=(i16)rd16(seg,off+10);y=(i16)rd16(seg,off+12);
        wd=(i16)rd16(seg,off+14);h=(i16)rd16(seg,off+16);
        if(x==(i16)0x8000)x=0;
        if(y==(i16)0x8000)y=0;
        if(wd==(i16)0x8000)wd=w->cw;
        if(h==(i16)0x8000)h=w->ch;
        id=w->defid;
        for(tries=0;tries<MAXWIN;tries++,id++) {
            for(i=0;i<MAXWIN;i++)if(wins[i].used&&wins[i].parent==w->hwnd&&wins[i].id==id)break;
            if(i==MAXWIN)break;
        }
        if(tries==MAXWIN)return 0;
        ap=save-32;fzero(ss,ap,30);
        wr32(ss,ap,lp);wr16(ss,ap+4,rd16(seg,off+8));
        wr16(ss,ap+6,id);wr16(ss,ap+8,w->hwnd);
        wr16(ss,ap+10,h);wr16(ss,ap+12,wd);wr16(ss,ap+14,y);wr16(ss,ap+16,x);
        wr32(ss,ap+18,style);wr32(ss,ap+22,rd32(seg,off+4));wr32(ss,ap+26,rd32(seg,off));
        w16_app_sp=ap;r=u_CreateWindow(ss,ap);w16_app_sp=save;
        child=win_get((u16)r);if(mdi_eligible(w,child))mdi_activate(w,(u16)r);
        return r;
    }
    if(save<16)return 0;
    ap=save-12;wr32(ss,ap,lp);wr16(ss,ap+4,wp);wr16(ss,ap+6,msg);wr16(ss,ap+8,w->hwnd);
    w16_app_sp=ap;r=u_DefWindowProc(ss,ap);w16_app_sp=save;return r;
}

/* Win3.0 consumes Ctrl+F4 and Ctrl+Tab/F6 only. Dispatch a system command
 * through the application's child procedure, so it can handle or veto it. */
u32 u_TranslateMDISysAccel(u16 ss,u16 ap)
{
 struct wnd *c,*child;u16 off,seg,msg,key,command;
 if(ap>0xfffau)return 0;
 off=AW(0);seg=AW(2);c=win_get(AW(4));
 if(!c || c->cls!=CLASS_MDICLIENT || c->active || !valid_coords(seg,off,18))return 0;
 child=win_get(c->mdi_active);
 if(!mdi_eligible(c,child) || blocked(child) || !(key_mods&MWKMOD_CTRL) || (key_mods&MWKMOD_ALT))return 0;
 msg=rd16(seg,off+2);if(msg!=WM_KEYDOWN&&msg!=WM_SYSKEYDOWN)return 0;
 key=rd16(seg,off+4);
 if(key==0x73)command=SC_CLOSE;
 else if(key==9 || key==0x75)command=0xf040; /* SC_NEXTWINDOW; Shift interpreted by child default proc */
 else return 0;
 win_send(child,WM_SYSCOMMAND,command,0x00010000UL|key); /* Win3 accelerator-origin flag */
 return 1;
}

/* Win3 DefFrameProc(frame, client, msg, wParam, lParam), 12 Pascal bytes.
 * A frame owns the client extent; the client owns active-child selection.
 * Maximized-child menu merging is not implemented. */
u32 u_DefFrameProc(u16 ss,u16 ap)
{
 struct wnd *frame,*client,*child;u16 msg,wp,hwnd,save,dp,i;u32 lp,result;GR_WINDOW_ID native;
 if(ap>0xfff4u)return 0;
 hwnd=AW(10);frame=win_get(hwnd);client=win_get(AW(8));msg=AW(6);wp=AW(4);lp=AL(0);
 if(!frame)return 0;
 native=frame->frame;
 if(AW(8)&&(!client||client->cls!=CLASS_MDICLIENT||client->parent!=hwnd))return 0;
 if(client){
  if(msg==WM_SIZE&&wp!=1){
   move_window(client->hwnd,0,0,(u16)lp,(u16)(lp>>16),1);
   frame=win_get(hwnd);if(!frame||frame->frame!=native)return 0;
  }
  else if(msg==WM_SETFOCUS){set_focus(client);return 0;}
  else if(msg==0x0086)win_send(client,msg,wp,lp);
  else if(msg==WM_COMMAND){
   for(i=0;i<MAXWIN;i++){
    child=&wins[i];
    if(child->used&&child->parent==client->hwnd&&child->id==wp&&!child->ctl&&child->visible&&!(child->style&WS_DISABLED)){
     u16 id=child->hwnd,cid=client->hwnd;GR_WINDOW_ID cf=client->frame;
     if(child->style&WS_MINIMIZE)show_window(child,9);
     client=win_get(cid);child=win_get(id);
     if(!client||client->frame!=cf||!mdi_eligible(client,child))return 0;
     mdi_activate(client,child->hwnd);return 0;
    }
   }
  }
 }
 frame=win_get(hwnd);if(!frame||frame->frame!=native)return 0;
 /* Do not rewrite the caller's frame/client arguments to reuse DefWindowProc. */
 save=w16_app_sp;if(save<16)return 0;dp=save-12;
 wr32(w16_app_ss,dp,lp);wr16(w16_app_ss,dp+4,wp);wr16(w16_app_ss,dp+6,msg);wr16(w16_app_ss,dp+8,hwnd);
 w16_app_sp=dp;result=u_DefWindowProc(w16_app_ss,dp);w16_app_sp=save;
 return msg==0x000c?0:result;
}

/* The default child procedure closes through its MDI client, preserving siblings. */
u32 u_DefMDIChildProc(u16 ss,u16 ap)
{
    struct wnd *w,*parent;
    if(ap>0xfff6u)return 0;
    w=win_get(AW(8));parent=w?win_get(w->parent):0;
    if(!parent || parent->cls!=CLASS_MDICLIENT)return 0;
    if(AW(6)==WM_CLOSE)return mdi_message(parent,WM_MDIDESTROY,w->hwnd,0);
    if(AW(6)==WM_SYSCOMMAND) {
        u16 command=AW(4)&0xfff0u;
        if(command==0xf040 || command==0xf050)
            return mdi_message(parent,WM_MDINEXT,w->hwnd,command==0xf050 || (key_mods&MWKMOD_SHIFT));
    }
    return u_DefWindowProc(ss,ap);
}

/* System keys remain observable by the application. Its default procedure
 * forwards through child parents, so a focused MDI child can reach the frame
 * menu without bypassing either the child's or frame's window procedure. */
static u32 default_system_key(struct wnd *w,u16 msg,u16 key,u32 lp)
{
 struct wnd *parent;
 if(w->style&WS_CHILD){parent=win_get(w->parent);if(parent)return win_send(parent,msg,key,lp);}
 if(msg==WM_SYSCHAR && (lp&0x20000000UL)) {
  if(key==' ')return menu_sys_open(w,1,0);
  return w->hmenu?menu_key(w,key,MWKMOD_ALT):0;
 }
 if(msg==WM_SYSKEYDOWN && key==0x73 && (lp&0x20000000UL))
   return menu_sys_allows_close(w)?win_send(w,WM_SYSCOMMAND,SC_CLOSE,0):0;
 if(msg==WM_SYSKEYDOWN && key==0x79){f10_default=w->hwnd;return 0;}
 if(msg==WM_SYSKEYUP && key==0x79) {
  int open=f10_default==w->hwnd;f10_default=0;if(!open)return 0;
  if(w->hmenu)return menu_key(w,MWKEY_F10,0);
  return menu_sys_open(w,1,0);
 }
 return 0;
}

/* DefWindowProc(hwnd, msg, wParam, lParam) */
u32 u_DefWindowProc(u16 ss, u16 ap)
{
    u16 wp = AW(4), msg = AW(6), hwnd = AW(8);
    struct wnd *w = win_get(hwnd);
    int isnull;
    u32 c;
    if (!w)
        return 0;
    switch (msg) {
    case WM_SYSKEYDOWN:case WM_SYSKEYUP:case WM_SYSCHAR:
        return default_system_key(w,msg,wp,AL(0));
    case 0x000c: { /* WM_SETTEXT, including a null pointer for an empty title */
        char text[100];u16 n=0,off=(u16)AL(0),seg=(u16)(AL(0)>>16);
        if(!off&&!seg)text[0]=0;
        else {
            while(n+1u<sizeof(text)){
                if(!valid_coords(seg,off,1))return 0;
                text[n]=(char)rd8(seg,off);if(!text[n])break;
                n++;if(off==0xffffu)return 0;off++;
            }
            text[n]=0;
        }
        strcpy(w->title,text);
        if(w->visible)GrClearArea(w->frame,0,0,w->w,w->h,1);
        return 1;
    }
    case 0x0086: /* WM_NCACTIVATE: allow activation and repaint the caption */
        if(w->visible)GrClearArea(w->frame,0,0,w->w,w->h,1);
        return 1;
    case 0x000d: case 0x000e: /* WM_GETTEXT / WM_GETTEXTLENGTH */
        return control_message(w,msg,wp,AL(0));
    case WM_QUERYOPEN:
    case WM_QUERYENDSESSION:
        return 1;
    case WM_CLOSE:
        destroy_window(w);
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_CLOSE)return win_send(w, WM_CLOSE, 0, 0);
        if((wp&0xfff0u)==0xf020u){show_window(w,2);return 0;}
        if((wp&0xfff0u)==0xf030u){show_window(w,3);return 0;}
        if((wp&0xfff0u)==0xf120u){show_window(w,9);return 0;}
        return 0;
    case WM_ERASEBKGND: {
        struct dc *dc = dc_get(wp);
        int l = 0, t = 0, r = w->cw, b = w->ch;
        if (w->cls < 0)                /* dialogs and controls: white background */
            c = 0xffffffUL;
        else {
            c = brush_color(classes[w->cls].hbrush, &isnull);
            if (isnull)
                return 0;
        }
        /* BeginPaint revalidates only the dirty bounds. Erasing the rest of
         * the client would discard pixels the application will not repaint. */
        if (dc && dc->paint && dc->w == w && w->invalid) {
            l = w->ul; t = w->ut; r = w->ur; b = w->ub;
        }
        gdi_fill(w->client, rgb_to_gr(c), l, t, r - l, b - t);
        return 1;
    }
    case WM_PAINT:
        w->invalid = 0;
        w->erase = 0;
        return 0;
    }
    return 0;
}

/* The next message for this task, in Windows order: posted and input messages, WM_QUIT,
 * then WM_PAINT for invalid windows; blocks in the Nano-X client library when idle. */
static int next_msg(struct qmsg *m, int block)
{
    GR_EVENT ev;
    u16 i;
    static u8 quit_sent;

    for (;;) {
        launch_poll();
        if (opt_quit_s>0 && !quit_sent && now_ms() - w16_t0 >= (u32)opt_quit_s * 1000ul) {
            quit_sent = 1;                  /* -q: close the main window as the system menu would */
            for (i = 0; i < MAXWIN; i++)
                if (wins[i].used && !wins[i].ctl && !wins[i].isdialog) {
                    vlog("w16: -q: closing window %04x after %d s\n", wins[i].hwnd, opt_quit_s);
                    post(wins[i].hwnd, WM_SYSCOMMAND, SC_CLOSE, 0, 0, 0);
                    break;
                }
        }
        while (qcount<QSIZE-2) {       /* leave room for paired input messages */
            GrCheckNextEvent(&ev);
            if (ev.type == GR_EVENT_TYPE_NONE || ev.type == GR_EVENT_TYPE_TIMEOUT)
                break;
            translate_event(&ev);
        }
        if (qcount) {
            dequeue(m);
            return 1;
        }
        if (quit_pending) {
            synthetic_msg(m,WM_QUIT,last_msg_time,last_msg_pos);
            m->wp=quit_code;
            quit_pending = 0;
            return 1;
        }
        if (keyup_pending) {
            post_tty_keyup();
            continue;
        }
        for (i = 0; i < MAXWIN; i++)
            if (wins[i].used && wins[i].ctl && wins[i].invalid) {   /* controls paint themselves */
                wins[i].invalid = 0;
                if (wins[i].visible)
                    paint_control(&wins[i]);
            }
        for (i = 0; i < MAXWIN; i++)
            if (wins[i].used && wins[i].visible && wins[i].invalid) {
                synthetic_msg(m,WM_PAINT,now_ms()-w16_t0,pointer_message_position());
                m->hwnd=wins[i].hwnd;
                return 1;
            }
        {                               /* timers: one WM_TIMER per elapsed timer, after paints, like Windows */
            static int rr;
            u32 now = now_ms(), wait = caret_wait(now);
            int k;
            for (k = 0; k < MAXTIMER; k++) {
                int t = (rr + k) % MAXTIMER;
                long left;
                if (!timers[t].used)
                    continue;
                left = (long)(timers[t].due - now);
                if (left <= 0) {
                    timers[t].due = now + timers[t].period;
                    rr = t + 1;
                    synthetic_msg(m,WM_TIMER,now-w16_t0,pointer_message_position());
                    m->hwnd=timers[t].hwnd; m->wp=timers[t].id;
                    m->lp=((u32)timers[t].procseg<<16)|timers[t].procoff;
                    return 1;
                }
                if ((u32)left < wait)
                    wait = (u32)left;
            }
            wait=launch_wait(wait);
            if(opt_quit_s>0 && !quit_sent){
                u32 timeout=(u32)opt_quit_s*1000ul,age=now-w16_t0;
                u32 left=age>=timeout?1:timeout-age;
                if(left<wait)wait=left;
            }
            if (!block)                         /* PeekMessage: nothing to report */
                return 0;
            if (wait != 0xFFFFFFFFul) {
                /* Nano-X's timed read can leave a server event request
                 * outstanding after select() times out. Drawing must only
                 * follow a completed event reply. Wait locally, then check
                 * synchronously; short slices keep keyboard and mouse live. */
                if(wait>20)wait=20;
                usleep(wait*1000ul);
                continue;
            }
        }
        GrGetNextEvent(&ev);            /* nothing to do: block in the Nano-X client library */
        translate_event(&ev);
    }
}

int user_drag_capture(u16 h)
{
 struct wnd *w=win_get(h);if(!w||blocked(w))return 0;
 capture_hwnd=h;return 1;
}
int user_drag_alive(u16 h,GR_WINDOW_ID frame)
{struct wnd *w=win_get(h);return w&&w->frame==frame&&capture_hwnd==h&&!blocked(w);}
void user_drag_release(u16 h){if(capture_hwnd==h)capture_hwnd=0;}
static u32 dispatch(u16,u16,u16,u32);
static u32 window_message(u16,u16,u16,u32);
/* Keep timers/paints and ordinary messages live during the modal drag. Quit
 * is put back for the application's outer loop; it is never swallowed. */
int user_drag_next(u16 h,GR_WINDOW_ID frame,struct drag_event *out)
{
 struct qmsg m;
 while(user_drag_alive(h,frame)){
  next_msg(&m,1);
  if(m.msg==WM_QUIT){quit_pending=1;quit_code=m.wp;return 0;}
  if(m.msg==0x001f||(m.msg==WM_KEYDOWN&&m.wp==27))return 0;
  if((m.msg>=0x0200&&m.msg<=0x0209)||(m.msg>=0x00a0&&m.msg<=0x00a9)){
   out->x=m.x;out->y=m.y;out->released=m.msg==0x0202||m.msg==0x00a2;return 1;
  }
  remember_message(&m);
  dispatch(m.hwnd,m.msg,m.wp,m.lp);
 }
 return 0;
}

/* deliver one message to its window procedure; WM_TIMER with a callback calls the callback */
static u32 dispatch(u16 hwnd, u16 msg, u16 wp, u32 lp)
{
    struct wnd *w = win_get(hwnd);
    u32 r, t = 0;
    if (msg == WM_TIMER && lp) {
        u16 words[5];
        u32 tm = now_ms();
        words[0] = hwnd; words[1] = msg; words[2] = wp; words[3] = (u16)(tm >> 16); words[4] = (u16)tm;
        if (opt_metrics)
            t = now_ms();
        r = w16_call16((u16)lp, (u16)(lp >> 16), w16_mod->dgroup, 5, words);
        if (opt_metrics)
            tick_done(t);
        return r;
    }
    if (!w)
        return 0;
    if (msg == WM_TIMER && opt_metrics)
        t = now_ms();
    r = window_message(hwnd, msg, wp, lp);
    if (msg == WM_TIMER && opt_metrics)
        tick_done(t);
    if (msg == WM_COMMAND && !lp)           /* a menu command has run */
        w16_census("menu command");
    return r;
}

/* GetMessage(lpMsg, hwnd, wMsgFilterMin, wMsgFilterMax) */
/* This single-task runtime has no cross-task sends. */
u32 u_InSendMessage(u16 ss,u16 ap){(void)ss;(void)ap;return 0;}
u32 u_GetMessage(u16 ss, u16 ap)
{
    u16 off = AW(6), seg = AW(8);
    struct qmsg m;
    next_msg(&m, 1);
    if (opt_debugport) wlog("GOT hwnd=%04x msg=%04x wp=%04x\n",m.hwnd,m.msg,m.wp);
    write_msg(seg, off, &m);
    return m.msg != WM_QUIT;
}

/* A filtered PeekMessage must never take an unrelated queued message.
 * Child messages match their own parent window; owned popups do not.
 * WM_QUIT is task-wide and independent of the filter. */
static int peek_match(u16 hwnd,u16 lo,u16 hi,u16 target,u16 msg)
{
    if(msg==WM_QUIT)return 1;
    if((lo||hi) && (msg<lo||msg>hi))return 0;
    return !hwnd || hwnd==target || window_child_of(win_get(target),hwnd);
}
static int peek_filtered(struct qmsg *m,u16 hwnd,u16 lo,u16 hi,int remove)
{
    GR_EVENT ev;
    int i,j;
    u32 now;
    static int rr;
    if(hwnd && !win_get(hwnd))return 0;
    launch_poll();
    while(qcount<QSIZE-2){
        GrCheckNextEvent(&ev);
        if(ev.type==GR_EVENT_TYPE_NONE||ev.type==GR_EVENT_TYPE_TIMEOUT)break;
        translate_event(&ev);
    }
    for(i=0;i<qcount;i++){
        struct qmsg *p=&queue[(qhead+i)%QSIZE];
        if(!peek_match(hwnd,lo,hi,p->hwnd,p->msg))continue;
        if(remove){
            if(!i)dequeue(m);
            else{
                *m=*p;
                for(j=i;j+1<qcount;j++)queue[(qhead+j)%QSIZE]=queue[(qhead+j+1)%QSIZE];
                qcount--;
                queue_key_state(m);
                remember_key(m);
            }
        }else{*m=*p;remember_key(m);}
        return 1;
    }
    if(quit_pending){
        synthetic_msg(m,WM_QUIT,last_msg_time,last_msg_pos);
        m->wp=quit_code;
        if(remove)quit_pending=0;
        return 1;
    }
    if(keyup_pending && qcount<QSIZE)post_tty_keyup();
    for(i=0;i<MAXWIN;i++)
        if(wins[i].used && wins[i].visible && wins[i].invalid &&
           peek_match(hwnd,lo,hi,wins[i].hwnd,WM_PAINT)){
            if(wins[i].ctl){wins[i].invalid=0;paint_control(&wins[i]);continue;}
            synthetic_msg(m,WM_PAINT,now_ms()-w16_t0,pointer_message_position());
            m->hwnd=wins[i].hwnd;
            return 1;
        }
    now=now_ms();
    for(i=0;i<MAXTIMER;i++){
        int t=(rr+i)%MAXTIMER;
        if(!timers[t].used || (long)(timers[t].due-now)>0 ||
           !peek_match(hwnd,lo,hi,timers[t].hwnd,WM_TIMER))continue;
        /* A non-removing look must keep the same synthetic timer available
         * for the next retrieval. Do not overwrite a full queue. */
        if(!remove && qcount==QSIZE)return 0;
        timers[t].due=now+timers[t].period;
        rr=t+1;
        synthetic_msg(m,WM_TIMER,now-w16_t0,pointer_message_position());
        m->hwnd=timers[t].hwnd;m->wp=timers[t].id;
        m->lp=((u32)timers[t].procseg<<16)|timers[t].procoff;
        if(!remove)queue[(qhead+qcount++)%QSIZE]=*m;
        return 1;
    }
    return 0;
}

/* PeekMessage is non-blocking. Filtered retrieval preserves unmatched
 * messages and a generated timer observed with PM_NOREMOVE. The unfiltered
 * path retains its existing behavior; bit 1 alone controls removal, not
 * PM_NOYIELD (this runtime has no cross-task message scheduler). */
u32 u_PeekMessage(u16 ss, u16 ap)
{
    u16 off = AW(8), seg = AW(10), flags = AW(0);
    struct qmsg m;
    GR_EVENT ev;
    static u16 left=40;
    if (opt_debugport && left) {--left;wlog("PEEK hwnd=%04x range=%04x-%04x remove=%u\n",AW(6),AW(4),AW(2),flags);}
    if(AW(6)||AW(4)||AW(2)){
        if(!peek_filtered(&m,AW(6),AW(4),AW(2),flags&1))return 0;
        write_msg(seg,off,&m);
        return 1;
    }
    if (!(flags & 1)) {                 /* PM_NOREMOVE */
        while (qcount<QSIZE-2) {
            GrCheckNextEvent(&ev);
            if (ev.type == GR_EVENT_TYPE_NONE || ev.type == GR_EVENT_TYPE_TIMEOUT)
                break;
            translate_event(&ev);
        }
        if (qcount) {
            remember_key(&queue[qhead]);
            write_msg(seg, off, &queue[qhead]);
            return 1;
        }
        if (!quit_pending)
            return 0;
        /* A PeekMessage(PM_NOREMOVE) loop must see WM_QUIT without consuming it. */
        synthetic_msg(&m,WM_QUIT,last_msg_time,last_msg_pos);
        m.wp=quit_code;
        write_msg(seg, off, &m);
        return 1;
    }
    if (!next_msg(&m, 0))
        return 0;
    write_msg(seg, off, &m);
    return 1;
}

u32 u_GetMessagePos(u16 ss,u16 ap)
{
    (void)ss; (void)ap; return last_msg_pos;
}

u32 u_GetMessageTime(u16 ss,u16 ap)
{
    (void)ss; (void)ap; return last_msg_time;
}

/* Shared synchronous dispatch preserves custom window procedures. Dialog
 * procedures returning FALSE leave text messages to their default handler. */
static u32 window_message(u16 hwnd,u16 msg,u16 wp,u32 lp)
{
    struct wnd *w=win_get(hwnd);u32 r;
    if(!w)return 0;
    if(w->multiedit && (msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP||msg==WM_SYSCHAR))
        return default_system_key(w,msg,wp,lp);
    r=w->ctl&&!w->procseg?control_message(w,msg,wp,lp):win_send(w,msg,wp,lp);
    if(!r && w->isdialog && (msg==0x000d || msg==0x000e))
        r=control_message(w,msg,wp,lp);
    return r;
}

u32 user_control_default(struct wnd*w,u16 msg,u16 wp,u32 lp)
{
    return control_message(w,msg,wp,lp);
}

u32 u_GetWindowText(u16 ss,u16 ap)
{
    if(ap>0xfff8u || (i16)AW(0)<=0)return 0;
    return (u16)window_message(AW(6),0x000d,AW(0),AL(2));
}
u32 u_GetWindowTextLength(u16 ss,u16 ap)
{
    if(ap>0xfffeu)return 0;
    return (u16)window_message(AW(0),0x000e,0,0);
}

/* SendMessage is synchronous. Unlike DispatchMessage it must not interpret
 * a WM_TIMER lParam as a callback address: the window procedure receives it. */
u32 u_SendMessage(u16 ss,u16 ap)
{
    u16 hwnd,msg,wp,i; u32 lp;
    if(ap>0xfff6u) return 0;
    hwnd=AW(8); msg=AW(6); wp=AW(4); lp=AL(0);
    if(hwnd==0xffffu) {
        /* This runtime owns only one task. Broadcast to its top-level windows. */
        for(i=0;i<MAXWIN;i++) if(wins[i].used && !wins[i].parent)
            (void)win_send(&wins[i],msg,wp,lp);
        return 0;
    }
    return window_message(hwnd,msg,wp,lp);
}

/* PostMessage(hWnd, wMsg, wParam, lParam) */
u32 u_PostMessage(u16 ss, u16 ap)
{
    u16 hwnd = AW(8);
    if (hwnd == 0xFFFF) {
        wlog("w16: PostMessage to every window is not supported\n");
        return 0;
    }
    if (hwnd && !win_get(hwnd))
        return 0;
    return post(hwnd, AW(6), AW(4), AL(0), 0, 0);
}

/* SetCapture(hWnd) / ReleaseCapture(): mouse events go to the capture window wherever the pointer is */
u32 u_SetCapture(u16 ss, u16 ap)
{
    u16 prev = capture_hwnd;
    {struct wnd *w=win_get(AW(0));if(w&&!blocked(w))capture_hwnd=AW(0);else if(!AW(0))capture_hwnd=0;}
    return prev;
}

u32 u_ReleaseCapture(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    capture_hwnd = 0;
    return 0;
}

u32 u_GetCapture(u16 ss,u16 ap)
{
    (void)ss;(void)ap;
    return win_get(capture_hwnd)?capture_hwnd:0;
}

/* The active window is the top-level owner of the actual Nano-X focus,
 * not necessarily the child HWND that last received keyboard input. */
u32 u_GetActiveWindow(u16 ss,u16 ap)
{
    int client;
    struct wnd *w=top_window(win_by_nx(GrGetFocus(),&client));
    (void)ss; (void)ap;
    return w?w->hwnd:0;
}

/* This task can activate its own top-level windows. Foreign Nano-X focus
 * has no Win16 HWND and must never be fabricated as a previous active window. */
u32 u_SetActiveWindow(u16 ss,u16 ap)
{
 struct wnd *w,*old;u16 hwnd,prev,serial;
 if(ap>0xfffeu)return 0;
 hwnd=AW(0);w=win_get(hwnd);
 if(hwnd && (!w || w->parent || w->active || !w->visible || (w->style&WS_DISABLED) || blocked(w)))return 0;
 prev=(u16)u_GetActiveWindow(0,0);if(prev==hwnd)return prev;
 serial=++activation_serial;old=win_get(prev);
 if(old)win_send(old,0x0086,0,0); /* WM_NCACTIVATE */
 if(serial!=activation_serial)return prev;
 old=win_get(prev);if(old)win_send(old,0x0006,0,hwnd); /* WM_ACTIVATE, WA_INACTIVE */
 if(serial!=activation_serial)return prev;
 w=win_get(hwnd);if(hwnd&&(!w || w->active || !w->visible || (w->style&WS_DISABLED) || blocked(w)))return prev;
 if(w)GrRaiseWindow(w->frame);
 set_focus(w);
 if(!w)GrSetFocus(GR_ROOT_WINDOW_ID);
 if(serial!=activation_serial)return prev;
 w=win_get(hwnd);if(!w || (u16)u_GetActiveWindow(0,0)!=hwnd)return prev;
 win_send(w,0x0086,1,0);
 if(serial!=activation_serial)return prev;
 w=win_get(hwnd);if(w)win_send(w,0x0006,1,prev); /* WA_ACTIVE, previous HWND */
 return prev;
}

/* Return a child HWND, not its top-level ancestor. A foreign Nano-X
 * client can take focus without changing our remembered Win16 HWND. */
u32 u_GetFocus(u16 ss,u16 ap)
{
    int client;
    struct wnd *w;
    (void)ss;(void)ap;
    if(!win_get(focus_hwnd))return 0;
    w=win_by_nx(GrGetFocus(),&client);
    return w&&w->hwnd==focus_hwnd?focus_hwnd:0;
}

/* The Nano-X popup owns temporary native focus, not Win16 focus.
 * Return the native focus to the still-live child without sending a
 * second WM_SETFOCUS. Programs can query it inside WM_COMMAND. */
void user_menu_restore_focus(struct wnd *owner)
{
    struct wnd *child=win_get(focus_hwnd),*w=owner;
    if(child && child->visible && !(child->style&WS_DISABLED) &&
       !blocked(child) && top_window(child)==top_window(owner))
        w=child;
    GrSetFocus(w->ctl||(w->style&WS_MINIMIZE)?w->frame:w->client);
}

/* SetFocus(hWnd): returns the window that had the focus */
u32 u_SetFocus(u16 ss, u16 ap)
{
    struct wnd *w=win_get(AW(0));
    if(AW(0)&&(!w || blocked(w)))return 0;
    return set_focus(w);
}

u32 u_IsIconic(u16 ss,u16 ap) {struct wnd *w=ap<=0xfffeu?win_get(AW(0)):0;return w&&(w->style&WS_MINIMIZE)!=0;}
u32 u_IsZoomed(u16 ss,u16 ap)
{
    struct wnd *w=ap<=0xfffeu?win_get(AW(0)):0;
    return w&&(w->style&WS_MAXIMIZE)!=0;
}


/* SetWindowText(hWnd, lpString) */
u32 u_SetWindowText(u16 ss, u16 ap)
{
    struct wnd *w;
    if(ap>0xfffau)return 0;
    w = win_get(AW(4));
    if (!w)
        return 0;
    if(w->multiedit)return editmulti_message(w,0x000c,0,AL(0));
    /* Registered non-dialog windows receive their synchronous WM_SETTEXT,
     * even during WM_CREATE. The application may parse the original data
     * instead of using DefWindowProc's caption storage. Win16 SetWindowText
     * has a void public result. Keep built-in/dialog text paths unchanged. */
    if(!w->ctl&&!w->isdialog&&(w->procseg||w->procoff)){
        win_send(w,0x000c,0,AL(0));
        return 0;
    }
    fstrncpy_in(w->title, AW(2), AW(0), 100);
    if(w->ctl==CTL_EDIT){w->edit_cursor=w->edit_anchor=(u8)strlen(w->title);w->edit_left=0;}
    vlog("w16: SetWindowText(%04x) \"%s\"\n", AW(4), w->title);
    if (w->visible && w->ctl)
        paint_control(w);
    else if (w->visible)
        draw_nc(w);
    return 0;
}

/* POINT/RECT outputs may not wrap the segment or the real-mode address space. */
static int valid_coords(u16 seg, u16 off, u16 bytes)
{
    return (seg || off) && (u32)off + bytes <= 0x10000UL &&
           ((u32)seg << 4) + off + bytes <= 0x100000UL;
}

/* Win16 void AdjustWindowRect(RECT FAR *, DWORD style, BOOL menu).
 * Use the same frame and one-row menu insets as CreateWindow. Like Win3,
 * scroll styles do not add space here; callers account for those separately.
 * Inverted and signed WORD coordinates retain Win3 modular arithmetic. */
u32 u_AdjustWindowRect(u16 ss,u16 ap)
{
    u16 off,seg,b,top;
    u32 style;
    if(ap>0xfff6u)return 0;
    off=AW(6);seg=AW(8);
    if(!valid_coords(seg,off,8))return 0;
    style=AL(2);b=border_of(style);
    top=b+((style&WS_CAPTION)==WS_CAPTION?CAPH+1:0)+(AW(0)?MENUH:0);
    wr16(seg,off,(u16)(rd16(seg,off)-b));
    wr16(seg,off+2,(u16)(rd16(seg,off+2)-top));
    wr16(seg,off+4,(u16)(rd16(seg,off+4)+b));
    wr16(seg,off+6,(u16)(rd16(seg,off+6)+b));
    return 0; /* void Pascal */
}

/* Convert POINT in place using the entire parent-client origin chain. */
static u32 convert_point(u16 ss, u16 ap, int to_screen)
{
    u16 seg, off, dx, dy;
    int x, y;
    struct wnd *w;
    if(ap > 0xfffa) return 0;
    off = AW(0); seg = AW(2); w = win_get(AW(4));
    if (!w || !valid_coords(seg,off,4)) return 0;
    client_origin(w,&x,&y);
    dx = (u16)x; dy = (u16)y;
    if (!to_screen) { dx = (u16)(0u-dx); dy = (u16)(0u-dy); }
    wr16(seg,off,(u16)(rd16(seg,off)+dx));
    wr16(seg,off+2,(u16)(rd16(seg,off+2)+dy));
    return 0;
}

u32 u_ClientToScreen(u16 ss,u16 ap) { return convert_point(ss,ap,1); }
u32 u_ScreenToClient(u16 ss,u16 ap) { return convert_point(ss,ap,0); }

u32 u_GetWindowRect(u16 ss, u16 ap)
{
    u16 seg,off,left,top;
    int x,y;
    struct wnd *w;
    if(ap > 0xfffa) return 0;
    off=AW(0); seg=AW(2); w=win_get(AW(4));
    if(!valid_coords(seg,off,8)) return 0;
    if(AW(4)==DESKTOP_HWND){
        wr16(seg,off,0);wr16(seg,off+2,0);
        wr16(seg,off+4,scr_w);wr16(seg,off+6,scr_h);return 0;
    }
    if(!w)return 0;
    client_origin(w,&x,&y);
    left=(u16)x-(u16)w->cx; top=(u16)y-(u16)w->cy;
    wr16(seg,off,left); wr16(seg,off+2,top);
    wr16(seg,off+4,left+(u16)w->w); wr16(seg,off+6,top+(u16)w->h);
    return 0;
}

/* Both Win16 queries read the same state; neither removes or polls input. */
u32 u_GetKeyState(u16 ss, u16 ap)
{
    u16 vk;u8 value;
    if(ap>0xfffeu || (vk=AW(0))>255)return 0;
    value=queue_keys[vk];
    return (value&0x80?0x8000u:0)|(value&1);
}

u32 u_GetKeyboardState(u16 ss,u16 ap)
{
    u16 seg,off,i;
    if(ap>0xfffcu)return 0;
    off=AW(0);seg=AW(2);
    if(!valid_coords(seg,off,256))return 0;
    for(i=0;i<256;i++)wr8(seg,off+i,queue_keys[i]);
    return 0;                            /* Win16: VOID */
}

u32 u_GetAsyncKeyState(u16 ss,u16 ap)
{
    GR_EVENT ev;
    u16 vk,result;
    static u8 polling;
    u8 mask;
    int n,client;
    if(ap>0xfffeu || (vk=AW(0))>255 || !vk) return 0;
    /* Poll pending native input without removing any Win16 messages. */
    if(!polling){
        polling=1;
        for(n=0;n<QSIZE && qcount<QSIZE-2;n++){
            GrCheckNextEvent(&ev);
            if(ev.type==GR_EVENT_TYPE_NONE || ev.type==GR_EVENT_TYPE_TIMEOUT) break;
            translate_event(&ev);
        }
        polling=0;
    }
    if(!win_by_nx(GrGetFocus(),&client)){
        memset(async_down,0,sizeof(async_down));
        memset(async_pressed,0,sizeof(async_pressed));
        return 0;
    }
    mask=(u8)(1u<<(vk&7));vk>>=3;
    result=(async_down[vk]&mask?0x8000u:0)|(async_pressed[vk]&mask?1:0);
    async_pressed[vk]&=(u8)~mask;
    return result;
}

u16 user_key_mods(void) { return key_mods; }

/* Posted messages are delivered before hardware input. Preserve FIFO within
 * both classes, including messages posted before this translated character.
 * The ring is small; shift only when a posted message follows waiting input. */
static void char_before_input(void)
{
    int i, first_input = 0;
    for (i = 0; i < qcount; ++i) {
        int j = i;
        struct qmsg *p = &queue[(qhead + j) % QSIZE], m;
        if (p->input) continue;
        if (j > first_input) {
            m = *p;
            for (; j > first_input; --j)
                queue[(qhead + j) % QSIZE] = queue[(qhead + j - 1) % QSIZE];
            queue[(qhead + first_input) % QSIZE] = m;
        }
        ++first_input;
    }
}

/* TranslateMessage preserves ordinary/system character class and key context. */
u32 u_TranslateMessage(u16 ss, u16 ap)
{
    u16 off=AW(0), seg=AW(2);
    struct qmsg m;
    u8 ch;
    if (!valid_coords(seg,off,18)) return 0;
    read_msg(seg,off,&m);
    if (m.msg!=WM_KEYDOWN && m.msg!=WM_SYSKEYDOWN) return 0;
    ch=key_message_char(&m);
    if (!ch || !post(m.hwnd,m.msg==WM_SYSKEYDOWN?WM_SYSCHAR:WM_CHAR,ch,m.lp,m.x,m.y)) return 0;
    char_before_input();
    return 1;
}

/* DispatchMessage(lpMsg) */
u32 u_DispatchMessage(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2);
    return dispatch(rd16(seg, off), rd16(seg, off + 2), rd16(seg, off + 4), rd32(seg, off + 6));
}

/* UpdateWindow(hwnd) */
u32 u_UpdateWindow(u16 ss, u16 ap)
{
    struct wnd *w = win_get(AW(0));
    if (w && w->visible && w->invalid)
        win_send(w, WM_PAINT, 0, 0);
    return 0;
}

/* InvalidateRect(hwnd, lpRect, bErase) */
u32 u_InvalidateRect(u16 ss, u16 ap)
{
    u16 erase = AW(0), off = AW(2), seg = AW(4), hwnd = AW(6), i;
    for (i = 0; i < MAXWIN; i++) {
        struct wnd *w = &wins[i];
        if (!w->used || (hwnd && w->hwnd != hwnd))
            continue;
        if (!seg && !off)
            win_invalidate_all(w, erase);
        else {
            union_update(w, (i16)rd16(seg, off), (i16)rd16(seg, off + 2), (i16)rd16(seg, off + 4), (i16)rd16(seg, off + 6));
            if (erase)
                w->erase = 1;
        }
    }
    return 0;
}

/* The update region is currently a single bounding box. A complete
 * validation clears it; an edge-covering validation can trim it. Leave the
 * box intact for holes or corner cuts rather than losing dirty pixels. */
static void validate_update(struct wnd *w,int l,int t,int r,int b)
{
    if (!w->invalid || l>=r || t>=b ||
        l>=w->ur || r<=w->ul || t>=w->ub || b<=w->ut) return;
    if (l<=w->ul && r>=w->ur) {
        if (t<=w->ut) w->ut=b;
        else if (b>=w->ub) w->ub=t;
    } else if (t<=w->ut && b>=w->ub) {
        if (l<=w->ul) w->ul=r;
        else if (r>=w->ur) w->ur=l;
    }
    if (w->ul>=w->ur || w->ut>=w->ub) w->invalid=w->erase=0;
}

/* Query without validating the update. If requested, erase only a
 * pending background and keep it pending when the handler declines. */
u32 u_GetUpdateRect(u16 ss,u16 ap)
{
    struct wnd *w;
    u16 off,seg,h,dc;
    int dirty;
    if(ap>0xfff8u || !(w=win_get(h=AW(6))))return 0;
    off=AW(2);seg=AW(4);
    if((seg||off)&&!valid_coords(seg,off,8))return 0;
    dirty=w->invalid;
    if(seg||off) {
        wr16(seg,off,dirty?w->ul:0);wr16(seg,off+2,dirty?w->ut:0);
        wr16(seg,off+4,dirty?w->ur:0);wr16(seg,off+6,dirty?w->ub:0);
    }
    if(dirty&&AW(0)&&w->erase&&(dc=window_dc(w,1))) {
        u32 order=w->order;int owned=dc_get(dc)->owned;
#if W16_RM_CLIP
        if(!dc_clip_paint(dc_get(dc),w->ul,w->ut,w->ur,w->ub)){
            dc_finish_paint(dc);
            return dirty;
        }
#endif
        w->erase=0;
        if(!win_send(w,WM_ERASEBKGND,dc,0)&&win_get(h)==w&&
           w->order==order&&w->invalid)w->erase=1;
        if(!owned||(win_get(h)==w&&w->order==order))dc_finish_paint(dc);
    }
    return dirty;
}

/* ValidateRect(hwnd, lpRect): a null RECT validates the whole client. */
u32 u_ValidateRect(u16 ss, u16 ap)
{
    struct wnd *w;
    u16 off,seg;
    if (ap>0xfffau || !(w=win_get(AW(4)))) return 0;
    off=AW(0);seg=AW(2);
    if (!off && !seg) w->invalid=w->erase=0;
    else {
        if (!valid_coords(seg,off,8)) return 0;
        validate_update(w,(i16)rd16(seg,off),(i16)rd16(seg,off+2),
                        (i16)rd16(seg,off+4),(i16)rd16(seg,off+6));
    }
    return 1;
}

/* Resource images share genuine lockable native global storage until task
 * shutdown. Cache only resource identity and handle; DrawIcon takes a fresh
 * snapshot so application edits through LockResource remain visible. */
#define MAXICON 8
static struct {u16 handle,resource;} icons[MAXICON];
static u8 *load_icon(const char *,u16,u16 *,u16 *);
static void icon_shutdown(void)
{int i;for(i=0;i<MAXICON;i++)if(icons[i].handle){global_shared_image(icons[i].handle,0);icons[i].handle=0;}}
u32 u_LoadIcon(u16 ss,u16 ap)
{
 char name[34];u16 id,len,resource,h;u8 *data;int i;
 if(ap>0xfffau)return 0;
 if(!AW(4))return 0; /* no predefined backing images yet; never return a placeholder */
 if(!w16_mod || AW(4)!=w16_mod->dgroup)return 0;
 res_name(AW(0),AW(2),name,&id);data=load_icon(name[0]?name:0,id,&len,&resource);
 if(!data)return 0;
 for(i=0;i<MAXICON;i++)if(icons[i].handle&&icons[i].resource==resource){free(data);return icons[i].handle;}
 for(i=0;i<MAXICON&&icons[i].handle;i++);
 if(i==MAXICON){free(data);return 0;}
 h=image_from_dib(0,data,len);free(data);
 if(!h)return 0;
 if(!global_shared_image(h,1)){image_destroy(h);return 0;}
 icons[i].handle=h;icons[i].resource=resource;return h;
}
/* GetIconId(HGLOBAL group, DWORD type). Progman's type 3 requests a
 * Win3 group-icon image suited to our 32x32, 16-colour display. No private
 * native icon header is involved: the input is a locked resource directory. */
u32 u_GetIconId(u16 ss,u16 ap)
{
 u16 seg,len,n,k,best=0;int bestscore=-1;u8 e[14];
 if(ap>0xfffau || AW(0)!=3 || AW(2) || !resource_view(AW(4),&seg,&len))return 0;
 if(len<6)goto done;
 fcopy_in(e,seg,0,6);n=(u16)(e[4]|(e[5]<<8));
 if(e[0]||e[1]||e[2]!=1||e[3]||!n||n>(len-6)/14)goto done;
 for(k=0;k<n;k++){
  int w,h,bits,score;
  fcopy_in(e,seg,6+14*k,14);
  w=e[0]?e[0]:256;h=e[1]?e[1]:256;bits=e[6]|(e[7]<<8);
  score=(w==32&&h==32?100:w<=32&&h<=32?50:0)+(bits==4?20:bits==1?10:-100);
  if(score>bestscore){bestscore=score;best=(u16)(e[12]|(e[13]<<8));}
 }
 if(bestscore<0)best=0;
done:
 global_unlock(AW(4));return best;
}

/* Win3 LoadIconHandler(HGLOBAL, BOOL): convert caller-owned global DIB
 * storage in place. Locked native rows remain available to DumpIcon later.
 * Old Windows 2 device resources and shared LoadResource segments are not
 * interchangeable with a caller-owned global block. */
u32 u_LoadIconHandler(u16 ss,u16 ap)
{
 u16 h,seg,len,result;u8 *data;
 if(ap>0xfffcu||!AW(0))return 0;
 h=AW(2);if(!global_size(h)||!resource_view(h,&seg,&len))return 0;
 data=len&&len<=4096?malloc(len):0;
 if(data)fcopy_in(data,seg,0,len);
 global_unlock(h);
 if(!data)return 0;
 result=image_from_dib(h,data,len);free(data);return result;
}
u32 u_CopyIcon(u16 ss,u16 ap)
{
 if(ap>0xfffcu || (AW(2)&&(!w16_mod||AW(2)!=w16_mod->dgroup)))return 0;
 return image_copy(AW(0));
}
u32 u_DestroyIcon(u16 ss,u16 ap)
{return ap<=0xfffeu?image_destroy(AW(0)):0;}

/* GetDC(hWnd): the client area, or the screen for hWnd 0 */
u32 u_GetDC(u16 ss, u16 ap)
{
    u16 hwnd = AW(0);
    struct wnd *w = win_get(hwnd);
    if (hwnd && hwnd!=DESKTOP_HWND && !w)
        return 0;
    return window_dc(w, 0);
}

/* ReleaseDC(hWnd, hDC) */
u32 u_ReleaseDC(u16 ss, u16 ap)
{
    struct dc *d;
    if(ap>0xfffcu)return 0;
    d=dc_get(AW(0));
    if(!d)return 0;
    if(d->owned)return d->w&&d->w->hwnd==AW(2);
    if(d->paint)return 0;
    d->screen_measure=!AW(2)&&!d->w;
    dc_release(d->hdc);
    return 1;
}

/* GetSysColor(nIndex) */
u32 u_GetSysColor(u16 ss, u16 ap) { return gdi_sys_color(AW(0)); }

/* LoadString(hInstance, wID, lpBuffer, nBufferMax) */
u32 u_LoadString(u16 ss, u16 ap)
{
    char s[256];
    u16 max = AW(0), off = AW(2), seg = AW(4), id = AW(6);
    int n;
    if (!max)
        return 0;
    n = ne_load_string(w16_mod, id, s, sizeof(s));
    if (n < 0) {
        /* an empty or absent entry: like Windows 3.x, 0 and an empty string */
        vlog("w16: LoadString %u: empty or absent in the program's string table -> \"\"\n", id);
        wr8(seg, off, 0);
        return 0;
    }
    if (n > max - 1)
        n = max - 1;
    fcopy_out(seg, off, s, (u16)n);
    wr8(seg, (u16)(off + n), 0);
    return (u16)n;
}

/* ---------------------------------------------------------------- resources, icons, dialog boxes */
static long dbx_num, dbx_den, dby_num, dby_den;
#define DX(v) ((int)((long)(v) * dbx_num / dbx_den))
#define DY(v) ((int)((long)(v) * dby_num / dby_den))

/* The same measured base used by the dialog builder; high-resolution
 * system dialogs use the Windows 3.0 VGA sizing profile. */
static u16 dialog_alphabet_width(void)
{
    GR_SIZE w,h,b;
    gdi_text_size("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz",52,&w,&h,&b);
    return w>0?(u16)w:52;
}

u32 u_GetDialogBaseUnits(u16 ss,u16 ap)
{
    u16 x,y;
    (void)ss;(void)ap;
    if(scr_w>=640 && scr_h>=480){x=8;y=16;}
    else {x=(dialog_alphabet_width()+26u)/52u;y=font_h;}
    return x|((u32)y<<16);
}

/* Win16 declares MapDialogRect as void. Convert four signed coordinates
 * using the scale of this dialog (including any fit-to-screen shrink).
 * Windows 3.0 adds half the denominator even for negative coordinates. */
u32 u_MapDialogRect(u16 ss,u16 ap)
{
    struct wnd *d;
    u16 seg,off,i;
    i16 converted[4];
    if(ap>0xfffau)return 0;
    off=AW(0);seg=AW(2);d=win_get(AW(4));
    if(!d || !d->isdialog || !d->dlg_xden || !d->dlg_yden || !valid_coords(seg,off,8))return 0;
    for(i=0;i<4;i++){
        u16 num=(i&1)?d->dlg_ynum:d->dlg_xnum;
        u16 den=(i&1)?d->dlg_yden:d->dlg_xden;
        long val=((long)(i16)rd16(seg,off+2*i)*num+den/2)/den;
        if(val<-32768L||val>32767L)return 0;
        converted[i]=(i16)val;
    }
    for(i=0;i<4;i++)wr16(seg,off+2*i,(u16)converted[i]);
    return 0;
}

/* GROUP_ICON -> the image best suited to a 16-colour screen: 32x32 at 4 bits, then 1 bit */
static u8 *load_icon(const char *name,u16 id,u16 *len,u16 *image_id)
{
    u16 glen, n, k, best = 0;
    int bestscore = -1;
    u8 *g = res_load(RT_GROUP_ICON, name, id, &glen), *img;
    if (!g)
        return 0;
    n = glen >= 6 ? (u16)(g[4] | (g[5] << 8)) : 0;
    if(glen<6 || g[0] || g[1] || g[2]!=1 || g[3] || !n || n>(glen-6)/14){free(g);return 0;}
    for (k = 0; k < n && 6 + 14u * k + 14 <= glen; k++) {
        const u8 *e = g + 6 + 14 * k;
        int w = e[0] ? e[0] : 256, h = e[1] ? e[1] : 256, bits = e[6] | (e[7] << 8);
        int score = (w == 32 && h == 32 ? 100 : w <= 32 && h <= 32 ? 50 : 0) + (bits == 4 ? 20 : bits == 1 ? 10 : -100);
        if (score > bestscore) {
            bestscore = score;
            best = (u16)(e[12] | (e[13] << 8));
        }
    }
    free(g);
    if (!best || bestscore < 0)
        return 0;
    if(image_id)*image_id=best;
    img = res_load(RT_ICON, 0, best, len);
    return img;
}

struct wnd *win_alloc(void)
{
    int i;
    i = win_free_slot();
    if (i == MAXWIN) {
        wlog("w16: window table full (%d)\n", MAXWIN);
        return 0;
    }
    return win_init_slot(i,-1);
}

static struct wnd *find_ctl(u16 hdlg, u16 id)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && wins[i].ctl && wins[i].parent == hdlg && wins[i].id == id)
            return &wins[i];
    return 0;
}

/* MB_ICONHAND, MB_ICONQUESTION, MB_ICONEXCLAMATION, MB_ICONASTERISK in the style of Windows 3.0:
 * a red sign with a white bar, and white, yellow and white discs carrying ?, ! and i */
static void draw_std_icon(GR_WINDOW_ID f, int n, int W, int H)
{
    static const u8 disc[4] = { 4, 15, 14, 15 };            /* CGA colours: red, white, yellow, white */
    static const char glyph[4] = { 0, '?', '!', 'i' };
    static const u8 cga[16][3] = { {0,0,0}, {0,0,170}, {0,170,0}, {0,170,170}, {170,0,0}, {170,0,170},
        {170,85,0}, {170,170,170}, {85,85,85}, {85,85,255}, {85,255,85}, {85,255,255}, {255,85,85},
        {255,85,255}, {255,255,85}, {255,255,255} };
    int cx = W / 2, cy = H / 2, rx = W / 2 - 1, ry = H / 2 - 1;
    const u8 *c = cga[disc[n - 1]];
    gdi_fg(GR_RGB(c[0], c[1], c[2]));
    GrFillEllipse(f, gdi_gc, cx, cy, rx, ry);
    gdi_fg(GR_RGB(0, 0, 0));
    GrEllipse(f, gdi_gc, cx, cy, rx, ry);
    if (n == 1)
        gdi_fill(f, GR_RGB(255, 255, 255), cx - rx + 5, cy - 2, 2 * rx - 9, 5);
    else {
        GR_SIZE tw, th, tb;
        char g = glyph[n - 1];
        gdi_text_size(&g, 1, &tw, &th, &tb);
        gdi_fg(n == 3 ? GR_RGB(0, 0, 0) : GR_RGB(0, 0, 170));
        gdi_usebg(0);
        GrText(f, gdi_gc, cx - tw / 2, cy - th / 2, &g, 1, GR_TFASCII | GR_TFTOP);
        GrText(f, gdi_gc, cx - tw / 2 + 1, cy - th / 2, &g, 1, GR_TFASCII | GR_TFTOP);    /* bold */
    }
}

/* Native single-line horizontal viewport, measured in actual System glyphs. */
static int single_edit_view(struct wnd*w,int focused,GR_SIZE*cx)
{
    int len=strlen(w->title),l=w->edit_left,c=w->edit_cursor,room=w->w>4?w->w-4:0;
    GR_SIZE h,b,tail;
    *cx=0;if(c>len)c=len;
    if(!(w->style&0x80UL)||l>len)l=0;
    if(focused){
        if(l>c)l=c;
        if(c>l)gdi_text_size(w->title+l,c-l,cx,&h,&b);
        if(w->style&0x80UL){
            while(*cx>room&&l<c)*cx-=gdi_char_width((u8)w->title[l++]);
            tail=0;if(len>l)gdi_text_size(w->title+l,len-l,&tail,&h,&b);
            while(l>0){u16 cw=gdi_char_width((u8)w->title[l-1]);if(tail+cw>room)break;--l;tail+=cw;*cx+=cw;}
        }
    }
    w->edit_left=(u8)l;return l;
}
static u8 single_edit_hit(struct wnd*w,int x)
{
    int n=strlen(w->title),i=w->edit_left,px=2;
    if(i>n)i=0;
    while(i<n){int cw=gdi_char_width((u8)w->title[i]);if(x<px+(cw+1)/2)break;px+=cw;++i;}
    return (u8)i;
}
/* The ordinary edit, list, pushbutton and fallback control backgrounds
 * all paint the same filled, outlined rectangle. Keep the shared scratch
 * GC operation order identical. */
static void control_box(struct wnd *w,GR_COLOR fill,GR_COLOR edge)
{
    GR_WINDOW_ID f=w->frame;
    gdi_fill(f,fill,0,0,w->w,w->h);
    gdi_fg(edge);
    GrRect(f,gdi_gc,0,0,w->w,w->h);
}
static void single_edit_paint(struct wnd*w,GR_COLOR black,GR_COLOR white,int focused)
{
    GR_SIZE caret;GR_WINDOW_ID f=w->frame;int l=single_edit_view(w,focused,&caret);
    control_box(w,white,black);
    if(w->title[l])GrText(f,gdi_gc,2,1,w->title+l,strlen(w->title+l),GR_TFASCII|GR_TFTOP);
    if(focused&&caret+2<w->w-1&&w->h>4)GrLine(f,gdi_gc,caret+2,2,caret+2,w->h-3);
}
static void paint_control(struct wnd *w)
{
    GR_GC_ID gc = gdi_gc;
    GR_WINDOW_ID f = w->frame;
    GR_COLOR black = GR_RGB(0, 0, 0), white = GR_RGB(255, 255, 255), gray = GR_RGB(170, 170, 170), dark = GR_RGB(85, 85, 85);
    GR_SIZE tw = 0, th = 0, tb;
    char txt[100];
    int n = 0, x, y, k, kind = (int)(w->style & 0xF);
    const char *s, *drawtxt = txt;

    if(w->ctl==CTL_SCROLL){scrollbar_draw(w);return;}
    if (w->ctl==CTL_BUTTON && kind==BS_OWNERDRAW) {
        owner_button_paint(w,focus_hwnd);
        return;
    }
    for (s = w->title; *s && n < 99; s++) {      /* "&" marks a mnemonic; "&&" is a literal ampersand */
        if (*s == '&' && s[1] != '&')
            continue;
        if (*s == '&')
            s++;
        txt[n++] = *s;
    }
    txt[n] = 0;
    if (w->ctl == CTL_STATIC && w->id == 0xFFFF && w->extra) {
        drawtxt = (const char *)w->extra;
        n = strlen(drawtxt);
    }
    if (n && w->ctl!=CTL_STATIC && w->ctl!=CTL_EDIT)
        gdi_text_size(drawtxt, n, &tw, &th, &tb);
    if (w->style & WS_DISABLED)
        black = dark;
    gdi_usebg(0);
    switch (w->ctl) {
    case CTL_LIST:
        control_box(w,white,black);
        if(w->list)for(k=w->list->top,y=2;k<w->list->count&&y+12<w->h;k++,y+=12){
            if(k==w->list->selected)gdi_fill(f,black,1,y,w->w-2,12);
            gdi_fg(k==w->list->selected?white:black);
            gdi_list_text(w,w->list->text[k],y);
        }
        break;
    case CTL_EDIT:
        if(w->multiedit){editmulti_paint(w,focus_hwnd==w->hwnd);break;}
        single_edit_paint(w,black,white,focus_hwnd==w->hwnd);
        break;
    case CTL_STATIC:
        gdi_fill(f, white, 0, 0, w->w, w->h);
        if (kind == 3) {                        /* SS_ICON: drawn at the control's top-left */
            if (w->icon)
                gdi_draw_icon(f, 0, 0, w->icon, w->iconlen);
            else if (w->stdicon)
                draw_std_icon(f, w->stdicon, w->w, w->h);
            break;
        }
        gdi_fg(black);
        if (n)gdi_static_text(w,drawtxt,n,kind);
        break;
    case CTL_BUTTON:
        if (kind == BS_GROUPBOX) {
            gdi_fill(f, white, 0, 0, w->w, w->h);
            gdi_fg(dark);
            GrRect(f, gc, 0, font_h / 2, w->w, w->h - font_h / 2);
            if (n)
                gdi_fill(f, white, 5, 0, tw + 4, font_h);
            gdi_fg(black);
            if (n)
                GrText(f, gc, 7, 0, txt, n, GR_TFASCII | GR_TFTOP);
            break;
        }
        if (kind == BS_CHECKBOX || kind == BS_AUTOCHECKBOX || kind == BS_RADIOBUTTON) {
            y = (w->h - 9) / 2;
            gdi_fill(f, white, 0, 0, w->w, w->h);
            gdi_fg(black);
            if (kind == BS_RADIOBUTTON) {
                GrEllipse(f, gc, 5, y + 4, 4, 4);
                if (w->checked)
                    GrFillEllipse(f, gc, 5, y + 4, 2, 2);
            } else {
                GrRect(f, gc, 1, y, 9, 9);
                if (w->checked) {
                    GrLine(f, gc, 3, y + 4, 5, y + 6);
                    GrLine(f, gc, 5, y + 6, 8, y + 2);
                }
            }
            if (n)
                GrText(f, gc, 13, (w->h - th) / 2, txt, n, GR_TFASCII | GR_TFTOP);
            break;
        }
        control_box(w,gray,black);
        k = 1;
        if (kind == 1) {                        /* BS_DEFPUSHBUTTON: heavier border */
            GrRect(f, gc, 1, 1, w->w - 2, w->h - 2);
            k = 2;
        }
        gdi_fg(w->pressed ? dark : white);
        GrLine(f, gc, k, k, w->w - k - 2, k);
        GrLine(f, gc, k, k, k, w->h - k - 2);
        if (!w->pressed) {
            gdi_fg(dark);
            GrLine(f, gc, k, w->h - k - 1, w->w - k - 1, w->h - k - 1);
            GrLine(f, gc, w->w - k - 1, k, w->w - k - 1, w->h - k - 1);
        }
        x = (w->w - tw) / 2 + w->pressed;
        y = (w->h - th) / 2 + w->pressed;
        gdi_fg(black);
        if (n)
            GrText(f, gc, x < 0 ? 0 : x, y < 0 ? 0 : y, txt, n, GR_TFASCII | GR_TFTOP);
        break;
    default:                                    /* control class not provided */
        control_box(w,white,dark);
        break;
    }
}

/* WEPUTIL supplies decorative boxes beside (and sometimes exactly under)
 * functional controls. A fallback frame must not intercept their input. */
static int wep_dialog_frame(u16 instance, const struct dlg_item *it)
{
    struct ne_module *m;
    if (it->cls || (it->style & WS_TABSTOP))
        return 0;
    if (strcmp(it->clsname, "IndentBox") && strcmp(it->clsname, "DentedBox") &&
        strcmp(it->clsname, "OutdentBox"))
        return 0;
    m = task_instance_module(instance);
    return m && !strcmp(m->name, "WEPUTIL");
}

static struct wnd *ctl_create(struct wnd *d, const struct dlg_item *it, const char *text)
{
    static const char *const names[6] = { "BUTTON", "EDIT", "STATIC", "LISTBOX", "SCROLLBAR", "COMBOBOX" };
    int decorative = wep_dialog_frame(d->hinst, it);
    struct wnd *w = win_alloc();
    if (!w)
        return 0;
    w->parent = d->hwnd;
    w->hinst = d->hinst;
    w->id = it->id;
    w->style = it->style;
    w->ctl = it->cls == 0x80 ? CTL_BUTTON : it->cls == 0x82 ? CTL_STATIC : it->cls == 0x81 ? CTL_EDIT : it->cls == 0x83 ? CTL_LIST : it->cls==0x84 ? CTL_SCROLL : CTL_OTHER;
    if (w->ctl == CTL_OTHER && !decorative)
        wlog("w16: dialog control %u of class %s is not provided; drawn as an empty box\n", it->id,
             it->cls >= 0x80 && it->cls <= 0x85 ? names[it->cls - 0x80] : it->clsname);
    if (w->ctl == CTL_BUTTON && BUTTON_TYPE(w) > BS_RADIOBUTTON && BUTTON_TYPE(w) != BS_GROUPBOX && BUTTON_TYPE(w) != BS_OWNERDRAW)
        wlog("w16: button control %u style %lx drawn as a push button\n", it->id, (unsigned long)(it->style & 0xF));
    /* Only the MessageBox body supplies text here. Keep long text separate
       rather than increasing the storage for every ordinary window. */
    if (text && w->ctl == CTL_STATIC && it->id == 0xFFFF && strlen(text) >= 100) {
        w->extra = (u8 *) strdup(text);
        if (!w->extra) { w->used = 0; return 0; }
    }
    strncpy(w->title, text ? text : it->text, 100 - 1);
    if(w->ctl==CTL_SCROLL){w->scroll_init=1u<<(w->style&1);w->scroll_max[w->style&1]=100;}
    if(w->ctl==CTL_LIST){w->list=calloc(1,sizeof(*w->list));if(!w->list){w->used=0;return 0;}w->list->selected=-1;}
    w->edit_limit=100-1;
    w->edit_cursor=w->edit_anchor=(u8)strlen(w->title);
    w->x = DX(it->x); w->y = DY(it->y); w->w = DX(it->cx); w->h = DY(it->cy);
    if (w->w < 1) w->w = 1;
    if (w->h < 1) w->h = 1;
    w->cw = w->w; w->ch = w->h;
    if (w->ctl == CTL_STATIC && (it->style & 0xF) == 3 && !it->text[0] && it->id >= 0xFFF1 && it->id <= 0xFFF4)
        w->stdicon = (u8)(it->id - 0xFFF0);
    else if (w->ctl == CTL_STATIC && (it->style & 0xF) == 3) {
        u16 id = 0;
        const char *nm = it->text;
        if (nm[0] == '#') {
            id = (u16)atoi(nm + 1);
            nm = "";
        }
        w->icon = load_icon(nm, id, &w->iconlen,0);
        if (!w->icon)
            wlog("w16: dialog icon \"%s\" not found in the program's resources\n", it->text);
        else {
            /* like Windows, an SS_ICON control takes the size of its icon */
            int iw = w->iconlen >= 12 ? w->icon[4] : 32, ih = w->iconlen >= 12 ? w->icon[8] / 2 : 32;
            if (iw > 0 && iw <= 64 && ih > 0 && ih <= 64) {
                w->w = w->cw = iw;
                w->h = w->ch = ih;
            }
            vlog("w16: dialog icon \"%s\" loaded (%u bytes, %dx%d)\n", it->text, w->iconlen, w->w, w->h);
        }
    }
    w->frame = w->client = GrNewWindow(d->client, w->x, w->y, w->w, w->h, 0, GR_RGB(255, 255, 255), 0);
    GrSelectEvents(w->frame, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_BUTTON_UP |
                   GR_EVENT_MASK_FOCUS_OUT | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP);
    if (it->style & WS_VISIBLE) {
        if (decorative) GrLowerWindow(w->frame);
        GrMapWindow(w->frame);
        w->visible = 1;
    }
    return w;
}

/* the push button of dialog d whose mnemonic ("&N") is key vk, or 0 */
static struct wnd *mnemonic_button(struct wnd *d, u16 vk)
{
    int i;
    for (i = 0; i < MAXWIN; i++) {
        const char *a;
        if (!wins[i].used || wins[i].ctl != CTL_BUTTON || BUTTON_TYPE(&wins[i]) == BS_GROUPBOX || wins[i].parent != d->hwnd || !wins[i].visible || (wins[i].style & WS_DISABLED))
            continue;
        for (a = wins[i].title; (a = strchr(a, '&')) != 0 && a[1] == '&'; a += 2)
            ;
        if (a && a[1] && (u16)(a[1] >= 'a' && a[1] <= 'z' ? a[1] - 32 : a[1]) == vk)
            return &wins[i];
    }
    return 0;
}

static void dlg_command(struct wnd *d, u16 id)
{
    struct wnd *c = find_ctl(d->hwnd, id);
    if (c && (c->style & WS_DISABLED))
        return;
    vlog("w16: dialog command %u\n", id);
    if (!d->procoff && !d->procseg) {           /* message box: its buttons end it */
        if (id == IDCANCEL && !c) {             /* Esc without a Cancel button works only with one button */
            int i, n = 0;
            for (i = 0; i < MAXWIN; i++)
                if (wins[i].used && wins[i].ctl == CTL_BUTTON && wins[i].parent == d->hwnd) {
                    n++;
                    id = wins[i].id;
                }
            if (n != 1)
                return;
        }
        d->ended = 1;
        d->result = id;
        return;
    }
    win_send(d, WM_COMMAND, id, ((u32)BN_CLICKED << 16) | (c ? c->hwnd : 0));
}

/* Single-line EDIT semantics for filename entry. Offsets remain inside the
 * fixed control-owned string and all far destination writes are bounded. */
static u32 control_message(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
    u16 len=(u16)strlen(w->title),a,b,n,off=(u16)lp,seg=(u16)(lp>>16);
    if(w->multiedit)return editmulti_message(w,msg,wp,lp);
    if(w->ctl==CTL_LIST)return list_message(w,msg,wp,lp);
    if(msg==0x000e) return len; /* WM_GETTEXTLENGTH */
    if(msg==0x000d){ /* WM_GETTEXT */
        if(!wp || (!off&&!seg) || (u32)off+wp>65536UL || ((u32)seg<<4)+off+wp>0x100000UL)return 0;
        n=len;if(n>=wp)n=wp-1;fcopy_out(seg,off,w->title,n);wr8(seg,off+n,0);return n;
    }
    if(msg==0x000c){ /* WM_SETTEXT */
        if(!seg || (u32)off+100>65536UL || ((u32)seg<<4)+off+100>0x100000UL)return 0;
        fstrncpy_in(w->title,seg,off,100);w->edit_cursor=w->edit_anchor=(u8)strlen(w->title);w->edit_left=0;
        if(w->visible&&w->w>0&&w->h>0)paint_control(w);
        return 1;
    }
    if(w->ctl!=CTL_EDIT)return 0;
    /* A standard single-line EDIT must not consume parent system keys.
     * Custom control procedures still decide whether to call this default. */
    if((u16)(msg-WM_SYSKEYDOWN)<=WM_SYSCHAR-WM_SYSKEYDOWN)return default_system_key(w,msg,wp,lp);
    if(msg==0x0400){ /* EM_GETSEL returns selection bounds, not anchor/caret direction. */
        a=w->edit_anchor;b=w->edit_cursor;if(a>b){n=a;a=b;b=n;}
        return a|((u32)b<<16);
    }
    if(msg==0x0401){a=(u16)lp;b=(u16)(lp>>16); /* EM_SETSEL */
        if(a==0xffff)a=b=w->edit_cursor;
        w->edit_anchor=a>len?len:a;w->edit_cursor=b>len?len:b;if((w->style&0x80UL)&&w->visible&&w->w>0&&w->h>0)paint_control(w);return 0;}
    if(msg==0x0415){w->edit_limit=wp&&wp<100?wp:100-1;return 0;}
    if(msg==WM_KEYDOWN){
        if(wp==0x24)w->edit_cursor=0;
        else if(wp==0x23)w->edit_cursor=len;
        else if(wp==0x25&&w->edit_cursor)w->edit_cursor--;
        else if(wp==0x27&&w->edit_cursor<len)w->edit_cursor++;
        else if(wp==0x2e){if(w->edit_anchor==w->edit_cursor){if(w->edit_cursor==len)return 0;w->edit_cursor++;}msg=WM_CHAR;wp=8;}
        else return 0;
        if(msg==WM_KEYDOWN){if(!(key_mods&MWKMOD_SHIFT))w->edit_anchor=w->edit_cursor;if(w->visible&&w->w>0&&w->h>0)paint_control(w);return 1;}
    }
    if(msg!=WM_CHAR || (wp!=8 && (wp<32||wp>255)))return 0;
    a=w->edit_anchor;b=w->edit_cursor;if(a>b){n=a;a=b;b=n;}
    if(wp==8&&a==b&&a)a--;
    if(a==b&&wp!=8&&len>=w->edit_limit)return 0;
    memmove(w->title+a,w->title+b,len-b+1);len-=b-a;
    if(wp!=8){memmove(w->title+a+1,w->title+a,len-a+1);w->title[a++]=(char)wp;}
    w->edit_anchor=w->edit_cursor=a;if(w->visible&&w->w>0&&w->h>0)paint_control(w);
    {struct wnd *d=win_get(w->parent);if(d)win_send(d,WM_COMMAND,w->id,((u32)0x0300<<16)|w->hwnd);}
    return 1;
}

struct dlg_stream { u8 *data; u16 len, pos; };

/* Win3.0 private CLASS with DLGWINDOWEXTRA. Support a registered own
 * modeless class that supplies its own WndProc and no separate dialog proc.
 * Other private/modal/combined callbacks remain explicitly unsupported. */
#if PRIVATE_MODELESS_CLASS
static int private_dialog_class(const struct dlg_tmpl *t,u16 procoff,u16 procseg,u16 hinst,int modeless)
{
    int i,k;
    if(!modeless||procseg||procoff||!hinst||(t->style&WS_CHILD)||t->menu[0]||
       !t->clsname[0]||t->clsname[0]=='#')return -1;
    for(i=0;i<MAXCLASS;i++) {
        struct wclass *c=&classes[i];
        if(!c->used||c->hinst!=hinst||c->cbwndextra!=30||c->menu[0])continue;
        for(k=0;t->clsname[k]&&c->name[k];k++) {
            char a=t->clsname[k],b=c->name[k];
            if(a>='a'&&a<='z')a-=32;
            if(b>='a'&&b<='z')b-=32;
            if(a!=b)break;
        }
        if(!t->clsname[k]&&!c->name[k]&&task_callback_instance(c->procseg,c->procoff)==hinst)return i;
    }
    return -1;
}
#endif

static u16 run_dialog(struct dlg_tmpl *tmpl, struct dlg_stream *stream, const char *name, u16 procoff, u16 procseg, u16 hinst, int pixels, const char *text0, u16 owner, int modeless, u32 init_param, int param_modal
#if PRIVATE_MODELESS_CLASS
    , int cls
#endif
    );

/* Both resource and movable templates pass one checked stream to the dialog manager. */
static u16 __attribute__((noinline,noclone))
dialog_bytes(u8 *res, u16 len, const char *name, u16 procoff, u16 procseg,
             u16 hinst, u16 owner, int modeless, int allow_menu, u32 init_param, int param_modal)
{
    u16 k, pos;
    struct dlg_tmpl *tmpl;
    struct dlg_stream stream;
    struct dlg_item item;
#if PRIVATE_MODELESS_CLASS
    int cls=-1;
#endif

    tmpl = dlg_alloc(0);
    if (!tmpl || dlg_header(res, len, tmpl, &stream.pos))
        goto bad;
    stream.data = res; stream.len = len;
    pos = stream.pos;
    for (k = 0; k < tmpl->nitems; k++)
        if (dlg_next(res, len, &pos, &item))
            goto bad;
    if (tmpl->clsname[0]
#if PRIVATE_MODELESS_CLASS
        && (cls=private_dialog_class(tmpl,procoff,procseg,hinst,modeless))<0
#endif
       ) {
        wlog("w16: DialogBox: private dialog class %s is not supported\n", tmpl->clsname);
        free(res); free(tmpl);
        return 0xFFFF;
    }
    if (tmpl->menu[0] && !allow_menu) goto bad;
    if (tmpl->menu[0])
        wlog("w16: DialogBox: dialog menu %s ignored (dialog menus are not supported)\n", tmpl->menu);
    return run_dialog(tmpl, &stream, name[0] ? name : "#", procoff, procseg, hinst, 0, 0, owner, modeless, init_param, param_modal
#if PRIVATE_MODELESS_CLASS
        , cls
#endif
        );
bad:
    wlog("w16: cannot parse or allocate dialog template %s (limit %d controls)\n", name, DLG_MAXITEMS);
    free(res); free(tmpl);
    return 0xffff;
}
/* DialogBox(hInstance, lpTemplateName, hWndParent, lpDialogFunc): modal dialog from a DIALOG resource */
static u16 resource_dialog(u16 ss, u16 ap, int modeless,u32 init_param,int param_modal)
{
    u16 procoff = AW(0), procseg = AW(2), noff = AW(6), nseg = AW(8), hinst = AW(10);
    char name[34];
    u16 id, len;
    u8 *res;

    if(param_modal && AW(4) && !win_get(AW(4)))return 0xffff;
    res_name(noff, nseg, name, &id);
    res = res_load_module(hinst ? task_instance_module(hinst) : w16_mod,
                          RT_DIALOG, name, id, &len);
    if (!res) {
        wlog("w16: DialogBox: dialog resource %s%s not found\n", name[0] ? name : "#", name[0] ? "" : "(ordinal)");
        return 0xFFFF;
    }
    return dialog_bytes(res, len, name, procoff, procseg, hinst, AW(4), modeless, 1, init_param, param_modal);
}

/* Windows 3.0 modal indirect takes a global handle, not LPSTR.
 * Snapshot the owned bytes; no global lock or pointer survives into a callback.
 * This is the ownerless modal path only, not the Win16 owner-disable protocol. */
u32 u_DialogBoxIndirect(u16 ss, u16 ap)
{
    u16 h;
    u32 n, ptr;
    u8 *res;
    if (ap > 0xfff6u || AW(4)) return 0xffffu;
    h = AW(6);
    n = global_size(h);
    if (n < 16 || n > 0xfff0UL || !(res = malloc((u16)n))) return 0xffffu;
    if (!global_pointer(h, &ptr) || !ptr) {
        free(res);
        return 0xffffu;
    }
    fcopy_in(res, (u16)(ptr >> 16), (u16)ptr, (u16)n);
    global_unlock(h);
    return dialog_bytes(res, (u16)n, "memory", AW(0), AW(2), AW(8), 0, 0, 0, 0, 0);
}

u32 u_DialogBox(u16 ss, u16 ap)
{
    return ap > 0xfff4u ? 0xffffu : resource_dialog(ss, ap, 0, 0, 0);
}

/* The extra DWORD is the exact WM_INITDIALOG lParam, before the older
 * four Pascal arguments on the guest stack. */
u32 u_DialogBoxParam(u16 ss,u16 ap)
{
    return ap > 0xfff0u ? 0xffffu : resource_dialog(ss, (u16)(ap+4), 0, AL(0), 1);
}

u32 u_CreateDialog(u16 ss, u16 ap)
{
    u16 h;
    if (ap > 0xfff4u || (AW(4) && !win_get(AW(4)))) return 0;
    h = resource_dialog(ss, ap, 1, 0, 0);
    return h == 0xffffu ? 0 : h;
}


/* MessageBox(hWndParent, lpText, lpCaption, wType): a dialog built here, run like DialogBox */
u16 message_box(const char *text, const char *caption, u16 type)
{
    static const u8 nbtn[6] = { 1, 2, 3, 3, 2, 2 };
    static const u16 btn[6][3] = { { 1 }, { 1, 2 }, { 3, 4, 5 }, { 6, 7, 2 }, { 6, 7 }, { 4, 2 } };
    static const char *const bname[8] = { "", "OK", "Cancel", "&Abort", "&Retry", "&Ignore", "&Yes", "&No" };
    u16 kind = type & 0xF, icon = (type & 0xF0) >> 4, k, r;
    GR_SIZE tw, th, tb;
    int textw, lines, nb, bw = 44, bh = font_h + 8, gap = 8, W, H, bx, iw, ih = 28, tx, th2;
    int maxw;
    u16 default_index = (type >> 8) & 3;
    struct dlg_tmpl *tmpl;
    if (kind > 5)
        kind = 0;
    if (icon > 4) {
        vlog("w16: MessageBox icon style %02x is not one of Windows 3.0's four; none drawn\n", type & 0xF0);
        icon = 0;
    }
    iw = icon ? 32 : 0;                     /* 32 wide, 28 high: round on the 320x200 screen */
    tx = gap + (icon ? iw + gap : 0);
    maxw = scr_w - 32 - (tx - gap);
    nb = nbtn[kind];
    if (default_index >= nb) default_index = 0;
    tmpl = dlg_alloc(1 + nb + !!icon);
    if (!tmpl) return 0;
    strncpy(tmpl->caption, caption, sizeof(tmpl->caption) - 1);
    gdi_text_size((void *)text, strlen(text), &tw, &th, &tb);
    textw = tw <= maxw ? tw : maxw;
    lines = tw <= maxw ? 1 : (tw + maxw - 1) / maxw + 1;      /* room for word wrap */
    W = tx + textw + gap;
    if (W < nb * (bw + gap) + gap)
        W = nb * (bw + gap) + gap;
    th2 = lines * font_h;
    H = gap + (icon && ih > th2 ? ih : th2) + gap + bh + gap;
    /* a system menu (Close) only where closing works: a Cancel button, or a lone OK */
    tmpl->style = WS_POPUP | WS_CAPTION | DS_MODALFRAME | WS_VISIBLE | (kind == 2 || kind == 4 ? 0 : WS_SYSMENU);
    tmpl->cx = W; tmpl->cy = H;
    tmpl->x = (scr_w - W - 6) / 2; tmpl->y = (scr_h - H - 6 - CAPH) / 2;
    tmpl->nitems = 1 + nb;
    tmpl->item[0].cls = 0x82;
    /* centred alone, left-aligned beside an icon or when wrapped (SS_CENTER or SS_LEFT) */
    tmpl->item[0].style = WS_CHILD | WS_VISIBLE | (lines == 1 && !icon ? 1 : 0);
    tmpl->item[0].x = tx; tmpl->item[0].cx = W - tx - gap; tmpl->item[0].cy = th2;
    tmpl->item[0].y = gap + (icon && ih > th2 ? (ih - th2) / 2 : 0);
    tmpl->item[0].id = 0xFFFF;
    bx = (W - nb * bw - (nb - 1) * gap) / 2;
    for (k = 0; k < nb; k++) {
        struct dlg_item *it = &tmpl->item[1 + k];
        it->cls = 0x80;
        it->style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | (k == default_index); /* BS_DEFPUSHBUTTON */
        it->x = bx + k * (bw + gap); it->y = H - gap - bh; it->cx = bw; it->cy = bh;
        it->id = btn[kind][k];
        strcpy(it->text, bname[it->id]);
    }
    if (icon) {                             /* drawn by its static control: see draw_std_icon */
        struct dlg_item *it = &tmpl->item[tmpl->nitems++];
        it->cls = 0x82;
        it->style = WS_CHILD | WS_VISIBLE | 3;      /* SS_ICON */
        it->x = gap; it->y = gap; it->cx = iw; it->cy = ih;
        it->id = 0xFFF0 + icon;
        vlog("w16: MessageBox icon %u\n", icon);
    }
    r = run_dialog(tmpl, 0, "MessageBox", 0, 0, w16_mod->dgroup, 1, text, focus_hwnd, 0, 0, 0
#if PRIVATE_MODELESS_CLASS
        , -1
#endif
        );
    vlog("w16: MessageBox \"%s\" -> %u\n", text, r);
    return r;
}

/* MessageBox(hWndParent, lpText, lpCaption, wType) */
u32 u_MessageBox(u16 ss, u16 ap)
{
    char text[256], caption[48];
    if (AW(4))
        fstrncpy_in(caption, AW(4), AW(2), sizeof(caption));
    else
        strcpy(caption, "Error");
    fstrncpy_in(text, AW(8), AW(6), sizeof(text));
    vlog("w16: MessageBox caption=\"%s\" text=\"%s\" type=%04x\n",caption,text,AW(0));
    return message_box(text, caption, AW(0));
}

static int dialog_slots_available(u16 controls)
{
    int i,free_slots=0;
    for(i=0;i<MAXWIN;i++)if(!wins[i].used)free_slots++;
    return controls<MAXWIN && free_slots>(int)controls;
}

static struct wnd *dialog_tab_item(u16 parent,struct wnd *ctl,u16 prev);

/* DialogBox and modeless MSG loops share navigation and painting. */
static void dialog_message(struct wnd *d, struct wnd *w, struct qmsg m, int pixels)
{
    u16 k;
    if(w->ctl&&w->procseg&&m.msg>=0x0201&&m.msg<=0x0209){
        window_message(w->hwnd,m.msg,m.wp,m.lp);return;
    }
    switch (m.msg) {
    case WM_SYSKEYDOWN:
        if(m.wp==0x79){default_system_key(d,m.msg,m.wp,m.lp);break;}
        /* Embedded forms have no system menu. Keep their own mnemonics,
         * but let the containing application's menu use unclaimed Alt keys. */
        if(d->parent && (m.lp&0x20000000UL)){
            if(m.wp==0x73){default_system_key(d,m.msg,m.wp,m.lp);break;}
            if(m.ch && !mnemonic_button(d,m.wp)){
                default_system_key(d,WM_SYSCHAR,m.ch,m.lp);break;
            }
        }
        if(m.wp==0x73&&(m.lp&0x20000000UL)){
#if PRIVATE_MODELESS_CLASS
            if(d->cls>=0)default_system_key(d,m.msg,m.wp,m.lp);
            else
#endif
                dlg_command(d,IDCANCEL);
            break;
        }
        if(m.wp==0x20&&(m.lp&0x20000000UL)){menu_sys_open(d,1,0);break;}
        /* Alt mnemonics use the existing dialog button path. */
        /* fall through */
    case WM_KEYDOWN:                    /* the dialog manager's keyboard interface */
        if(m.wp==9){
            struct wnd *old=win_get(focus_hwnd),*c=0;
            if(!pixels&&old&&old->parent==d->hwnd)
                c=dialog_tab_item(d->hwnd,old,key_mods&MWKMOD_SHIFT);
            else {
                u16 start=focus_hwnd?((focus_hwnd-HWND_BASE)/4):0,j;
                for(j=1;j<=MAXWIN;j++){
                    struct wnd *p=&wins[(start+((key_mods&MWKMOD_SHIFT)?MAXWIN-j:j))%MAXWIN];
                    if(p->used&&p->parent==d->hwnd&&p->visible&&(p->style&WS_TABSTOP)&&!(p->style&WS_DISABLED)){c=p;break;}
                }
            }
            if(c){
                focus_hwnd=c->hwnd;GrSetFocus(c->frame);
                if(pixels&&old&&old!=c&&old->parent==d->hwnd)paint_control(old);
                paint_control(c);
            }
            break;
        }
        {struct wnd *e=win_get(focus_hwnd);
         if(e&&e->parent==d->hwnd&&e->ctl==CTL_LIST&&m.wp!=13&&m.wp!=27&&!(key_mods&MWKMOD_ALT)){window_message(e->hwnd,WM_KEYDOWN,m.wp,0);break;}
         if(e&&e->parent==d->hwnd&&e->ctl==CTL_EDIT&&m.wp!=13&&m.wp!=27&&!(key_mods&MWKMOD_ALT)){
            if(m.ch)window_message(e->hwnd,WM_CHAR,m.ch,0);else window_message(e->hwnd,WM_KEYDOWN,m.wp,0);break;}}

        if (m.wp == 0x0D) {
            struct wnd *button = win_get(focus_hwnd);
            /* A resource dialog activates the focused ordinary pushbutton,
             * not its default, on Return. Other controls keep default routing.
             * The existing synthetic MessageBox path is unchanged. */
            dlg_command(d, button && button->parent == d->hwnd &&
                        button->ctl == CTL_BUTTON && button->visible &&
                        !(button->style & WS_DISABLED) &&
                        (pixels || (m.msg==WM_KEYDOWN && !button->procseg &&
                         !button->procoff && BUTTON_TYPE(button)<=1))
                        ? button->id : d->defid);
        } else if (m.wp == 0x1B)
            dlg_command(d, IDCANCEL);
        else if ((w = mnemonic_button(d, m.wp)) != 0) {  /* a button's underlined letter */
            toggle_button(w);
            paint_control(w);
            dlg_command(d, w->id);
        }
        break;
    case WM_CHAR:
        {struct wnd *e=win_get(focus_hwnd);if(e&&e->parent==d->hwnd)window_message(e->hwnd,WM_CHAR,m.wp,0);}
        break;
    case WM_SYSKEYUP:
        default_system_key(d,m.msg,m.wp,m.lp);
        break;
    case WM_KEYUP:
        break;
    case WM_COMMAND:                    /* retain the modeless control notification and HWND */
        if (d->isdialog==2) win_send(d,m.msg,m.wp,m.lp);
        else dlg_command(d, m.wp);
        break;
    case WM_SYSCOMMAND:
#if PRIVATE_MODELESS_CLASS
        if(d->cls>=0)win_send(d,m.msg,m.wp,m.lp);
        else
#endif
        if ((m.wp & 0xFFF0) == SC_CLOSE)
            dlg_command(d, IDCANCEL);
        else if (d->isdialog==2)
            win_send(d,m.msg,m.wp,m.lp);
        break;
    case WM_PAINT:
        if (w == d) {
            GR_WINDOW_ID frame = d->frame;
            /* no erase here: the server already cleared exposed parts of the client to white,
             * and filling it would paint over the controls (Nano-X does not clip by children) */
            win_send(d, WM_PAINT, 0, 0);
            if (!d->used || d->frame != frame) return;
            d->invalid = 0;
            d->erase = 0;
            for (k = 0; k < MAXWIN; k++)    /* controls may not have had their exposure yet */
                if (wins[k].used && wins[k].ctl && wins[k].parent == d->hwnd && wins[k].visible)
                    paint_control(&wins[k]);
            paint_done(d);
        }
        break;
    default:
        if (w == d)
            win_send(d, m.msg, m.wp, m.lp);
        else if (d->isdialog==2)
            window_message(w->hwnd,m.msg,m.wp,m.lp);
        break;
    }
}

u32 u_IsDialogMessage(u16 ss, u16 ap)
{
    struct qmsg m;
    struct wnd *d, *w, *p;
    u16 off, seg, n;
    if (ap > 0xfffau) return 0;
    off=AW(0); seg=AW(2); d=win_get(AW(4));
    if (!d || !d->isdialog || !d->visible || !valid_coords(seg,off,18)) return 0;
    read_msg(seg,off,&m);
    if (m.msg==WM_QUIT || !(w=win_get(m.hwnd))) return 0;
    for(p=w,n=0;p && p!=d && n<MAXWIN;n++) p=win_get(p->parent);
    if (p!=d) return 0;
    m.ch=0;
    if (m.msg==WM_KEYDOWN || m.msg==WM_SYSKEYDOWN)
        m.ch=key_message_char(&m);
    dialog_message(d,w,m,0);
    return 1;
}

/* Plain multiline edits commit their text on EN_KILLFOCUS. A modal owner
 * may contain the edit through intermediary child windows. Do not send
 * notifications to stale/replaced controls after an application callback. */
static void modal_edit_handoff(struct wnd *d,u16 old,u32 old_order,u16 target)
{
    struct wnd *w=win_get(old),*c=win_get(target);
    u16 ph=d->hwnd;u32 po=d->order,order;
    if(!w||w->order!=old_order||!c||c->parent!=ph||!c->visible||focus_hwnd!=target||blocked(c))return;
    order=c->order;
    focus_notice(w,0x0008,target);
    c=win_get(target);
    if(win_get(ph)!=d||d->order!=po||d->ended||!c||c->order!=order||
       c->parent!=ph||!c->visible||focus_hwnd!=target||blocked(c))return;
    if(c->ctl==CTL_EDIT&&!c->procseg&&!c->procoff)
        focus_notice(c,WM_SETFOCUS,old);
}

/* Consume the template. Return a modeless HWND immediately, or run the
 * modal loop and return EndDialog's result. For a message box text0 replaces
 * the first control's text. */
static u16 run_dialog(struct dlg_tmpl *tmpl, struct dlg_stream *stream, const char *name, u16 procoff, u16 procseg, u16 hinst, int pixels, const char *text0, u16 owner, int modeless, u32 init_param, int param_modal
#if PRIVATE_MODELESS_CLASS
    , int cls
#endif
    )
{
    u16 hfocus = 0, htab = 0, k, prev_modal=0, prev_owner=0, hwnd, leaving=0, own=0;
    GR_WINDOW_ID frame;
    struct wnd *d, *w, *parent = 0;
    struct dlg_item item;
    struct qmsg m;
    int b, cap, W, H, x, y;
    u32 r, dialog_order, leaving_order=0, own_order=0;

    if(modeless && (tmpl->style&WS_CHILD)){
        parent=win_get(owner);
        if(!parent)goto fail_template;
    }
    if(!dialog_slots_available(tmpl->nitems)){
        wlog("w16: not enough window slots for complete dialog (%u controls)\n",tmpl->nitems);
        goto fail_template;
    }
    /* Use Windows 3.0 VGA system-font base units for standard resource
       dialogs. The substitute Nano-X font still draws the text, but its
       narrower metrics would clip classic controls sized in pixels. */
    dbx_num = dialog_alphabet_width(); dbx_den = 52 * 4; dby_num = font_h; dby_den = 8;
    if (pixels)
        dbx_num = dbx_den = dby_num = dby_den = 1;
    else if (scr_w >= 640 && scr_h >= 480 && !(tmpl->style & 0x40))
        dbx_num = 52 * 8, dby_num = 16;
    b = (tmpl->style & (DS_MODALFRAME | WS_THICKFRAME)) ? 3 : (tmpl->style & (WS_BORDER | WS_CAPTION)) ? 1 : 0;
    cap = (tmpl->style & WS_CAPTION) == WS_CAPTION ? CAPH + 1 : 0;
    if (tmpl->cx > 0 && DX(tmpl->cx) + 2 * b > scr_w) { dbx_num = scr_w - 2 * b; dbx_den = tmpl->cx; }
    if (tmpl->cy > 0 && DY(tmpl->cy) + 2 * b + cap > scr_h) { dby_num = scr_h - 2 * b - cap; dby_den = tmpl->cy; }
    W = DX(tmpl->cx) + 2 * b;
    H = DY(tmpl->cy) + 2 * b + cap;
    x = DX(tmpl->x); y = DY(tmpl->y);
    if (x + W > scr_w) x = scr_w - W;
    if (y + H > scr_h) y = scr_h - H;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    d = win_alloc();
    if (!d) goto fail_template;
#if PRIVATE_MODELESS_CLASS
    if(cls>=0) {
        struct wclass *c=&classes[cls];
        d->extra=calloc(1,c->cbwndextra);
        if(!d->extra){d->used=0;goto fail_template;}
        d->cls=cls;
        procoff=c->procoff;procseg=c->procseg;
    }
#endif
    if(parent)d->parent=parent->hwnd;
    else d->owner = owner && win_get(owner) ? top_window(win_get(owner))->hwnd : 0;
    d->isdialog = modeless ? 2 : 1;
    d->dlg_xnum=(u16)dbx_num;
    d->dlg_xden=(u16)dbx_den;
    d->dlg_ynum=(u16)dby_num;
    d->dlg_yden=(u16)dby_den;
    d->style = tmpl->style | ((tmpl->style & DS_MODALFRAME) ? WS_THICKFRAME : 0);
    d->hinst = hinst ? hinst : w16_mod->dgroup;
    d->procoff = procoff; d->procseg = procseg;
    d->defid = IDOK;
    strncpy(d->title, tmpl->caption, 100 - 1);
    d->x = x; d->y = y; d->w = W; d->h = H;
    d->cx = b; d->cy = b + cap; d->cw = W - 2 * b; d->ch = H - 2 * b - cap;
    d->frame = GrNewWindowEx(GR_WM_PROPS_NODECORATE | GR_WM_PROPS_NOMOVE, d->title, parent ? parent->client : GR_ROOT_WINDOW_ID, x, y, W, H,
                             GR_RGB(170, 170, 170));
#if PRIVATE_MODELESS_CLASS
    if(!d->frame){free(d->extra);d->extra=0;d->used=0;goto fail_template;}
    if(cls>=0) {
        int nullbrush;
        d->client=GrNewWindow(d->frame,d->cx,d->cy,d->cw,d->ch,0,
                rgb_to_gr(brush_color(classes[cls].hbrush,&nullbrush)),0);
    } else d->client = GrNewWindow(d->frame, d->cx, d->cy, d->cw, d->ch, 0, GR_RGB(255, 255, 255), 0);
    if(!d->client){GrDestroyWindow(d->frame);free(d->extra);d->extra=0;d->used=0;goto fail_template;}
    if(cls>=0) {
        cursor_attach(d->frame,d->client);
        if(classes[cls].hcursor)cursor_class(d->frame,d->client,classes[cls].hcursor);
    }
#else
    d->client = GrNewWindow(d->frame, d->cx, d->cy, d->cw, d->ch, 0, GR_RGB(255, 255, 255), 0);
#endif
    GrSelectEvents(d->frame, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_CLOSE_REQ |
                   GR_EVENT_MASK_FOCUS_OUT | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP);
    GrSelectEvents(d->client, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_BUTTON_UP |
                   GR_EVENT_MASK_FOCUS_OUT | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP);
    for (k = 0; k < tmpl->nitems; k++) {
        const struct dlg_item *it;
        if (stream) {
            if (dlg_next(stream->data, stream->len, &stream->pos, &item)) break;
            it = &item;
        } else it = &tmpl->item[k];
        w = ctl_create(d, it, k == 0 ? text0 : 0);
        if (!w)
            break;
        if (it->style & WS_TABSTOP) {
            if (!hfocus) hfocus = w->hwnd;
            if (!htab && (it->style & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE)
                htab = w->hwnd;
        }
        if (w->ctl == CTL_BUTTON && (it->style & 0xF) == 1) {
            d->defid = it->id;
            if (pixels) hfocus = w->hwnd;
        }
    }
    if(k!=tmpl->nitems){
        GrDestroyWindow(d->frame);free_controls(d->hwnd);
#if PRIVATE_MODELESS_CLASS
        free(d->extra);d->extra=0;
#endif
        d->used=0;
        wlog("w16: failed to create every dialog control\n");
        goto fail_template;
    }
    vlog("w16: DialogBox \"%s\": %u controls, %dx%d at %d,%d, default button %u\n", name, tmpl->nitems,
         W, H, x, y, d->defid);
    if (stream) free(stream->data);
    free(tmpl);  /* no template is live when WM_INITDIALOG can open a nested dialog */

    /* Prefer the first eligible resource tab stop. Preserve the historical
       fallback when no eligible control exists and MessageBox's default. */
    if (!pixels && htab) hfocus = htab;
    hwnd = d->hwnd; frame = d->frame; dialog_order=d->order;
    /* DialogBoxParam has the documented synchronous modal-owner lifecycle:
     * disabled before WM_INITDIALOG, re-enabled before WM_DESTROY. Keep the
     * nested prior modal, and never use a handle after a reentrant callback
     * destroyed or replaced its window. The older entrypoints retain their
     * existing focus/message behavior. */
    if(param_modal){
        own=d->owner;
        prev_owner=modal_owner;prev_modal=modal_hwnd;
        modal_owner=own;modal_hwnd=hwnd;
        w=win_get(own);
        if(w){own_order=w->order;window_enable(w,0);}
        if(win_get(hwnd)!=d||d->frame!=frame||d->order!=dialog_order){r=0xffff;goto end_param_missing;}
    }
    r = win_send(d, WM_INITDIALOG, hfocus, init_param);
    if (win_get(hwnd)!=d || d->frame!=frame || d->order!=dialog_order) {
        if(param_modal){r=0xffff;goto end_param_missing;}
        return 0xffff;
    }
    if (modeless) {
        if (!d->visible && (d->style & WS_VISIBLE)) {
            GrMapWindow(d->client);
            GrMapWindow(d->frame);
            d->visible = 1;
            d->invalid = 1;
            if(r) {
                w=win_get(hfocus);
                if(!w || w->parent!=hwnd) w=d;
                focus_hwnd=w->hwnd;
                GrSetFocus(w==d?d->client:w->frame);
            }
#if PRIVATE_MODELESS_CLASS
            else if(cls>=0) {
                /* A private WndProc may explicitly focus a child before the
                 * modeless frame is mapped. Preserve that actual selection. */
                w=win_get(focus_hwnd);
                if(w&&w->parent==hwnd&&w->visible&&!blocked(w))GrSetFocus(w->frame);
            }
#endif
        }
        return hwnd;
    }
    if(param_modal&&d->ended)goto end_modal;
    w=win_get(focus_hwnd);
    if(!pixels&&r&&hfocus&&w&&w->visible&&w->multiedit&&window_child_of(w,owner)&&
       w->ctl==CTL_EDIT&&!w->procseg&&!w->procoff){
        leaving=w->hwnd;leaving_order=w->order;
    }
    if((pixels || r) && hfocus) focus_hwnd=hfocus;
    if(!param_modal){
        prev_owner = modal_owner; modal_owner = owner;
        prev_modal = modal_hwnd;
        modal_hwnd = d->hwnd;
    }
    GrMapWindow(d->client);
    GrMapWindow(d->frame);
    w=win_get(focus_hwnd);
    GrSetFocus(w&&w->parent==d->hwnd?w->frame:d->client);
    d->visible = 1;
    if(leaving)modal_edit_handoff(d,leaving,leaving_order,hfocus);

    while (win_get(hwnd)==d && d->order==dialog_order && !d->ended) {
        next_msg(&m, 1);
        if (m.msg == WM_QUIT) {                 /* leave the loop and repost the quit */
            quit_pending = 1;
            quit_code = m.wp;
            if(win_get(hwnd)==d&&d->order==dialog_order)d->result=0xFFFF;
            break;
        }
        if(win_get(hwnd)!=d||d->order!=dialog_order||d->ended)break;
        remember_message(&m);
        w = win_get(m.hwnd);
        if (!w) {
            if (m.msg == WM_TIMER)
                dispatch(m.hwnd, m.msg, m.wp, m.lp);    /* windowless timer callbacks */
            continue;
        }
        if (w == d || (w->ctl && w->parent == d->hwnd)) {
            dialog_message(d,w,m,pixels);
        } else
            dispatch(m.hwnd, m.msg, m.wp, m.lp);    /* other windows of the program keep running */
    }
end_modal:
    modal_hwnd = prev_modal; modal_owner = prev_owner;
    if(win_get(hwnd)!=d||d->order!=dialog_order){r=0xffff;goto end_param_owner;}
    r=d->result;
end_param_owner:
    if(param_modal){
        w=win_get(own);
        if(w&&w->order==own_order)window_enable(w,1);
    }
    if(win_get(hwnd)!=d||d->order!=dialog_order)goto restore_focus;
    vlog("w16: dialog ended with result %u\n", (u16)r);
    win_send(d, WM_DESTROY, 0, 0);
    if(win_get(hwnd)!=d||d->order!=dialog_order)goto restore_focus;
    menu_release_system(d);
    dc_destroy_owned(d);
    GrDestroyWindow(d->frame);
    purge(d->hwnd);
    free_controls(d->hwnd);
    d->used = 0;
    goto restore_focus;
end_param_missing:
    modal_hwnd=prev_modal;modal_owner=prev_owner;
    w=win_get(own);if(w&&w->order==own_order)window_enable(w,1);
restore_focus:
    {                                   /* the keyboard goes back to the program's window */
        struct wnd *o = win_get(focus_hwnd);
        if(param_modal){
            w=win_get(own);
            if(w&&w->order==own_order&&w->visible&&!blocked(w))o=w;
            else if((w=win_get(prev_modal))&&w->visible&&!blocked(w))o=w;
        }
        if (!o || (o->isdialog&&!param_modal) || o->ctl)
            for (k = 0, o = 0; k < MAXWIN; k++)
                if (wins[k].used && !wins[k].ctl && !wins[k].isdialog && wins[k].visible) {
                    o = &wins[k];
                    break;
                }
        if (o&&(!param_modal||(o->visible&&!blocked(o))))
            GrSetFocus(o->client);
    }
    ready_write();                      /* the dialog's buttons are gone; menus are clickable again */
    w16_census("dialog end");
    return (u16)r;
fail_template:
    if (stream) free(stream->data);
    free(tmpl);
    return 0xffff;
}

/* EndDialog(hDlg, nResult) */
u32 u_EndDialog(u16 ss, u16 ap)
{
    struct wnd *d = win_get(AW(2));
    if (!d || !d->isdialog)
        return 0;
    /* Win3's modeless EndDialog hides the window, but does not destroy
     * the borrowed HWND or its children. The caller still owns destruction.
     * Unlike DialogBox there is no nested result loop to finish. */
    if(d->isdialog==2){
        struct wnd *w=win_get(focus_hwnd);
        u16 focus=focus_hwnd,owner=d->owner;
        int restore=w&&(w==d||window_child_of(w,d->hwnd));
        show_window(d,0);
        if(restore&&focus_hwnd==focus){
            w=win_get(owner);
            if(w&&w->visible&&!blocked(w))set_focus(w);
            else {set_focus(0);if(!focus_hwnd)GrSetFocus(GR_ROOT_WINDOW_ID);}
        }
        ready_write();
        return 1;
    }
    d->ended = 1;
    d->result = AW(0);
    vlog("w16: EndDialog(%04x, %u)\n", d->hwnd, d->result);
    return 1;
}

/* EnableWindow's existing behavior is shared by the real modal protocol. */
static int window_enable(struct wnd *w,int enable)
{
    int was_disabled;
    if (!w)
        return 0;
    was_disabled = (w->style & WS_DISABLED) != 0;
    if (was_disabled == !enable)
        return was_disabled;
    if (enable)
        w->style &= ~WS_DISABLED;
    else {
        w->style |= WS_DISABLED;
        mdi_release(w);if(!w->used)return was_disabled;
        w->pressed = 0;
        if (capture_hwnd == w->hwnd)
            capture_hwnd = 0;
    }
    if (w->ctl) {
        if (w->visible)
            paint_control(w);
    } else {
        win_send(w, WM_ENABLE, enable, 0);
    }
    return was_disabled;
}

u32 u_EnableWindow(u16 ss,u16 ap)
{
    return window_enable(win_get(AW(2)), AW(0)!=0);
}

/* CheckDlgButton(hDlg, id, check) and IsDlgButtonChecked(hDlg, id). */
static void set_button_check(struct wnd *c, u8 check)
{
    if (c->checked != check) {
        c->checked = check;
        if (c->visible)
            paint_control(c);
    }
}

u32 u_CheckDlgButton(u16 ss, u16 ap)
{
    struct wnd *c = find_ctl(AW(4), AW(2));
    if (!c || c->ctl != CTL_BUTTON || AW(0) > 1)
        return 0;
    set_button_check(c, (u8)AW(0));
    return 1;
}

u32 u_IsDlgButtonChecked(u16 ss, u16 ap)
{
    struct wnd *c = find_ctl(AW(2), AW(0));
    return c && c->ctl == CTL_BUTTON ? c->checked : 0;
}

/* CheckRadioButton(hDlg, first, last, selected): other groups are untouched. */
u32 u_CheckRadioButton(u16 ss, u16 ap)
{
    u16 dlg = AW(6), first = AW(4), last = AW(2), selected = AW(0);
    struct wnd *c = find_ctl(dlg, selected);
    int i;
    if (first > last || selected < first || selected > last ||
        !c || c->ctl != CTL_BUTTON || BUTTON_TYPE(c) != BS_RADIOBUTTON)
        return 0;
    for (i = 0; i < MAXWIN; i++) {
        struct wnd *w = &wins[i];
        if (w->used && w->parent == dlg && w->ctl == CTL_BUTTON &&
            BUTTON_TYPE(w) == BS_RADIOBUTTON && w->id >= first && w->id <= last)
            set_button_check(w, w == c);
    }
    return 1;
}

/* SetDlgItemText(hDlg, nIDDlgItem, lpString) */
u32 u_SetDlgItemText(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2), id = AW(4), hdlg = AW(6);
    struct wnd *c = find_ctl(hdlg, id);
    if (!c) {
        wlog("w16: SetDlgItemText: no control %u in dialog %04x\n", id, hdlg);
        return 0;
    }
    fstrncpy_in(c->title, seg, off, 100);
    c->edit_cursor=c->edit_anchor=(u8)strlen(c->title);c->edit_left=0;
    vlog("w16: SetDlgItemText(%u, \"%s\")\n", id, c->title);
    if (c->visible)
        paint_control(c);
    return 0;
}


/* SetDlgItemInt(hDlg,id,value,signed): render the Win16-width value. */
u32 u_SetDlgItemInt(u16 ss, u16 ap)
{
    struct wnd *c = find_ctl(AW(6), AW(4));
    if (!c) return 0;
    if (AW(0))
        sprintf(c->title, "%d", (int)(i16)AW(2));
    else
        sprintf(c->title, "%u", (unsigned)AW(2));
    c->edit_cursor = c->edit_anchor = (u8)strlen(c->title);c->edit_left=0;
    if (c->visible) paint_control(c);
    return 1;
}

/* GetDlgItemInt(hDlg,id,translated,signed): a BOOL far output is optional.
 * A 16-bit Windows INT is -32768..32767, UINT is 0..65535. */
u32 u_GetDlgItemInt(u16 ss, u16 ap)
{
    struct wnd *c = find_ctl(AW(8), AW(6));
    u16 off = AW(2), seg = AW(4), sign = AW(0), ok = 0, neg = 0;
    u32 value = 0, limit;
    const char *p;
    if ((seg || off) && (!seg || off > 0xfffeu)) return 0;
    if (c) {
        p = c->title;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '-') { neg = 1; p++; }
        else if (*p == '+') p++;
        limit = sign ? (neg ? 32768ul : 32767ul) : 65535ul;
        if ((!neg || sign) && *p >= '0' && *p <= '9') {
            ok = 1;
            while (*p >= '0' && *p <= '9') {
                u16 digit = (u16)(*p++ - '0');
                if (value > (limit - digit) / 10ul) { ok = 0; break; }
                value = value * 10ul + digit;
            }
        }
    }
    if (seg) wr16(seg, off, ok);
    return ok ? (u16)(neg ? 0u - (u16)value : (u16)value) : 0;
}

/* Use sibling creation order, not the recycled HWND table slot, for
 * resource-dialog keyboard traversal and the public query. */
static struct wnd *dialog_tab_item(u16 parent,struct wnd *ctl,u16 prev)
{
    struct wnd *next=0,*wrap=0,*w;
    u16 i;
    for(i=0;i<MAXWIN;i++){
        w=&wins[i];
        if(!w->used||w->parent!=parent||!w->visible||
           (w->style&(WS_TABSTOP|WS_DISABLED))!=WS_TABSTOP)continue;
        if(!wrap||(prev?w->order>wrap->order:w->order<wrap->order))wrap=w;
        if((!ctl||(prev?w->order<ctl->order:w->order>ctl->order))&&
           (!next||(prev?w->order>next->order:w->order<next->order)))next=w;
    }
    return next?next:wrap;
}
u32 u_GetNextDlgTabItem(u16 ss,u16 ap)
{
    struct wnd *ctl,*next;
    u16 parent,curr,prev;
    if(ap>0xfffau)return 0;
    parent=AW(4);curr=AW(2);prev=AW(0);ctl=win_get(curr);
    if(!win_get(parent)||(curr&&(!ctl||ctl->parent!=parent)))return 0;
    next=dialog_tab_item(parent,ctl,prev);
    return next?next->hwnd:curr;
}
/* WS_GROUP starts a new sibling-order group even if that item is
 * hidden or disabled. Group navigation does not require WS_TABSTOP. */
u32 u_GetNextDlgGroupItem(u16 ss,u16 ap)
{
 struct wnd *ctl,*next=0,*wrap=0,*w;
 u32 low=0,high=0xffffffffUL;
 u16 parent,curr,prev,i;
 if(ap>0xfffau)return 0;
 parent=AW(4);curr=AW(2);prev=AW(0);ctl=win_get(curr);
 if(!win_get(parent)||(curr&&(!ctl||ctl->parent!=parent)))return 0;
 if(ctl)for(i=0;i<MAXWIN;i++){
    w=&wins[i];if(!w->used||w->parent!=parent||!(w->style&WS_GROUP))continue;
    if(w->order<=ctl->order&&w->order>low)low=w->order;
    if(w->order>ctl->order&&w->order<high)high=w->order;
 }
 for(i=0;i<MAXWIN;i++){
    w=&wins[i];
    if(!w->used||w->parent!=parent||!w->visible||(w->style&WS_DISABLED)||
       w->order<low||w->order>=high)continue;
    if(!wrap||(prev?w->order>wrap->order:w->order<wrap->order))wrap=w;
    if((!ctl||(prev?w->order<ctl->order:w->order>ctl->order))&&
       (!next||(prev?w->order>next->order:w->order<next->order)))next=w;
 }
 return next?next->hwnd:wrap?wrap->hwnd:curr;
}
u32 u_GetDlgCtrlID(u16 ss,u16 ap)
{
    struct wnd *w=ap<=0xfffeu?win_get(AW(0)):0;
    return w&&w->parent?w->id:0;
}

/* GetDlgItem(hDlg, nIDDlgItem) */
u32 u_GetDlgItem(u16 ss, u16 ap)
{
    struct wnd *c = find_ctl(AW(2), AW(0));
    return c ? c->hwnd : 0;
}

/* GetSystemMetrics(nIndex) for the 320x200 Tandy screen and the frames drawn here */
u32 u_GetSystemMetrics(u16 ss, u16 ap)
{
    switch (AW(0)) {
    case 0:  return scr_w;          /* SM_CXSCREEN */
    case 1:  return scr_h;          /* SM_CYSCREEN */
    case 2: case 3: case 20: case 21: return SCROLLBAR_SIZE; /* scrollbar widths/heights */
    case 4:  return CAPH;           /* SM_CYCAPTION */
    case 5: case 6: return 1;       /* SM_CXBORDER, SM_CYBORDER */
    case 7: case 8: return 3;       /* SM_CXDLGFRAME, SM_CYDLGFRAME */
    case 11: case 12: return 32;    /* SM_CXICON, SM_CYICON */
    case 13: case 14: return 16;    /* SM_CXCURSOR, SM_CYCURSOR */
    case 15: return MENUH;          /* SM_CYMENU: same space reserved by CreateWindow */
    case 16: return scr_w;          /* SM_CXFULLSCREEN */
    case 17: return scr_h - CAPH;   /* SM_CYFULLSCREEN */
    case 19: return 1;              /* SM_MOUSEPRESENT */
    case 22: return 0;              /* SM_DEBUG: retail */
    case 36: case 37: return DBLCLICK_SIZE; /* SM_CXDOUBLECLK, SM_CYDOUBLECLK */
    case 38: return ICON_WIDTH;     /* SM_CXICONSPACING */
    case 39: return ICON_STEP_Y;    /* SM_CYICONSPACING */
    case 32: case 33: return 3;     /* SM_CXFRAME, SM_CYFRAME */
    }
    return 0;
}

/* ---------------------------------------------------------------- paint completion hooks */
void paint_done(struct wnd *w)
{
    GR_SCREEN_INFO si;
    char line[48];
    u32 t;
    npaints++;
    GrFlush();
    /* round trip so the server has drawn everything: only for measurements, frame dumps and the ready
     * file (tests); a program in normal use never waits for its paint to reach the screen */
    if (opt_metrics || opt_dump[0] || (opt_ready && !w->readied))
        GrGetScreenInfo(&si);
    t = now_ms();                       /* measurements first: the log and frame dump below take time */
    lat_shown("paint", 1);
    if (npaints == 1 && opt_metrics) {
        sprintf(line, "@@STARTUP %lu\n", (unsigned long)(t - w16_t0));
        if (opt_debugport)
            e9puts(line);
        wlog("w16: first paint complete %lu ms after w16 started\n", (unsigned long)(t - w16_t0));
    }
    sprintf(line, "@@PAINT %d hwnd %04x\n", npaints, w->hwnd);
    if (opt_debugport)
        e9puts(line);
    vlog("w16: paint %d of hwnd %04x complete\n", npaints, w->hwnd);
    if (npaints == 1)
        w16_census("first paint");
    if (opt_dump[0]) {
        char tag[12];
        sprintf(tag, "%d", npaints);
        w16_dump_frame(tag);
    }
    if (opt_ready && !w->readied) {
        w->readied = 1;
        ready_write();
    }
}

/* test hook (-r): "painted", then the screen centre of each click target: the push buttons of dialogs,
 * menu bar items as "button 1000+n", and the items of an open menu by command id */
void ready_write(void)
{
    char *buf = (char *)w16_scratch;    /* 600 bytes of the shared scratch */
    int n = 8, i, fd;
    if (!opt_ready)
        return;
    memcpy(buf, "painted\n", 8);
    for (i = 0; i < MAXWIN; i++) {
        struct wnd *c = &wins[i], *d = c->used && c->ctl == CTL_BUTTON ? win_get(c->parent) : 0;
        if (d && d->isdialog && n < 600 - 40)
            n += sprintf(buf + n, "button %u %d %d\n", c->id, d->x + d->cx + c->x + c->w / 2,
                         d->y + d->cy + c->y + c->h / 2);
    }
    for (i = 0; i < MAXWIN; i++) {          /* system menu boxes: "button 999" */
        struct wnd *c = &wins[i];
        int b = border_of(c->style);
        if (c->used && c->visible && !c->ctl && (!modal_hwnd || c->hwnd == modal_hwnd) && (c->style & WS_SYSMENU) &&
            (c->style & WS_CAPTION) == WS_CAPTION && n < 600 - 40)
            n += sprintf(buf + n, "button 999 %d %d\n", c->x + b + CAPH / 2, c->y + b + CAPH / 2);
    }
    n += menu_ready_lines(buf + n, 600 - n);
    fd = open(readyfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, buf, n);              /* one write: the driver never sees half a file */
        close(fd);
    }
}

/* counts of everything a program can leak, and how far w16's own heap has grown */
void w16_census(const char *when)
{
#ifdef W16_COMPACT_LOG
    (void)when;
#else
    extern void lheap_census(u16 *used, u16 *blocks, u16 *size);
    extern void rsrc_census(u16 *n, u32 *bytes);
    u16 nw = 0, nc = 0, nt = 0, ndc, nobj, lu, lb, ls, nr, nm, i;
    u32 rb;
    if (!opt_verbose && !opt_metrics)
        return;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used) {
            if (wins[i].ctl)
                nc++;
            else
                nw++;
        }
    for (i = 0; i < MAXTIMER; i++)
        if (timers[i].used)
            nt++;
    gdi_census(&ndc, &nobj);
    lheap_census(&lu, &lb, &ls);
    rsrc_census(&nr, &rb);
    menu_census(&nm);
    wlog("w16: census at %s: windows %u, controls %u, DCs %u, GDI objects %u, timers %u, menus %u, "
         "local heap %u bytes in %u blocks of %u, resources %u (%lu bytes), w16 break %04x\n",
         when, nw, nc, ndc, nobj, nt, nm, lu, lb, ls, nr, (unsigned long)rb, (unsigned)sbrk(0));
    if (opt_metrics && tk_n)
        wlog("w16: timer messages %lu, %lu ms in all, longest %lu ms; under 10/50/100/200/500 ms and over: "
             "%lu %lu %lu %lu %lu %lu\n", (unsigned long)tk_n, (unsigned long)tk_sum, (unsigned long)tk_max,
             (unsigned long)tk_hist[0], (unsigned long)tk_hist[1], (unsigned long)tk_hist[2],
             (unsigned long)tk_hist[3], (unsigned long)tk_hist[4], (unsigned long)tk_hist[5]);
#endif
}

int user_init(void)
{
    GR_SCREEN_INFO si;
    GR_SIZE w, h, b;
    sysmodal_hwnd=0;
    registered_reset();
    if (GrOpen() < 0) {
        wlog("w16: cannot connect to the Nano-X server (start nano-color first)\n");
        return -1;
    }
    GrGetScreenInfo(&si);
    pointer_note_position(si.xpos,si.ypos);
    vlog("w16: Nano-X screen %dx%d, %ld colours\n", si.cols, si.rows, (long)si.ncolors);
    if (si.cols > 0 && si.rows > 0) {
        scr_w = si.cols;
        scr_h = si.rows;
    }
#ifdef W16_LAZY_UI
    window_text_shutdown();
#endif
    memset(wins, 0, sizeof(wins));
    memset(classes, 0, sizeof(classes));
    if (gdi_init())
        return -1;
    gdi_text_size("Ag", 2, &w, &h, &b);
    if (h > 6 && h < 20)
        font_h = h;
    return 0;
}

static void class_words_free(void)
{
    int i;
    for(i=0;i<MAXCLASS;i++)free(classes[i].extra);
    memset(classes,0,sizeof(classes));
}

void user_shutdown(void)
{
    int i, n = 0;
    registered_reset();
    icon_shutdown();
    w16_census("exit");
    for (i = 0; i < MAXTIMER; i++)
        timers[i].used = 0;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && wins[i].hmenu) {
            menu_close_for(wins[i].hwnd);
            menu_free(wins[i].hmenu);
            wins[i].hmenu = 0;
        }
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && !wins[i].ctl) {
            menu_release_system(&wins[i]);
            if (!wins[i].parent) GrDestroyWindow(wins[i].frame);
            free_controls(wins[i].hwnd);
            wins[i].used = 0;
            n++;
        }
    if (n)
        vlog("w16: destroyed %d window(s) the program left open\n", n);
    while(placements){struct placement *p=placements;placements=p->next;free(p);}
    class_words_free();
    gdi_shutdown();
#ifdef W16_LAZY_UI
    window_text_shutdown();
#endif
    GrClose();
}

/* GetDlgItemText(hDlg,id,out,max) and SendDlgItemMessage(hDlg,id,msg,wp,lp). */
u32 u_GetDlgItemText(u16 ss,u16 ap)
{
    struct wnd *c=find_ctl(AW(8),AW(6));
    return c?control_message(c,0x000d,AW(0),((u32)AW(4)<<16)|AW(2)):0;
}
u32 u_SendDlgItemMessage(u16 ss,u16 ap)
{
    struct wnd *c=find_ctl(AW(10),AW(8));
    return c?control_message(c,AW(6),AW(4),AL(0)):0;
}

/* File-dialog list support uses the same confined DOS cwd as OpenFile. */
static int list_directory(struct wnd *w,char *spec,u16 flags,int change)
{
    char dir[124],pattern[124],path[124];char *p,*last=0;
    int wildcard=0,n;
    for(p=spec;*p;p++){
        if(*p=='/'||*p=='\\'||*p==':')last=p;
        if(*p=='*'||*p=='?')wildcard=1;
    }
    if(change&&!wildcard){
        /* DlgDirList, unlike LB_DIR, accepts a bare directory but not an
         * ordinary filename. Resolve first, leaving the caller's path and
         * old list untouched on failure. Win3 rewrites directory-only paths
         * to *.*; a nonroot trailing separator leaves an empty file mask. */
        if(!*spec||files_directory(spec,path,1))return -1;
        p=spec;
        if(p[0]&&p[1]==':')p+=2;
        if(last&&last>p&&!last[1]&&(*last=='/'||*last=='\\'))pattern[0]=0;
        else strcpy(pattern,"*.*");
    }else{
        if(last){strcpy(pattern,last+1);n=last+1-spec;memcpy(dir,spec,n);dir[n]=0;}
        else {strcpy(pattern,spec);dir[0]=0;}
        if(!pattern[0])strcpy(pattern,"*.*");
        if(files_directory(dir,path,change))return -1;
    }
    strcpy(spec,pattern);
    if(!w)return 0; /* DlgDirList: zero list ID changes path only. */
    if(change)filelist_clear(w->list);
    if((flags&0x10)&&strcmp(path,".")&&filelist_add(w->list,"[..]",1)<0)return -2;
    if((flags&0x4000)&&filelist_add(w->list,"[-c-]",1)<0)return -2;
    /* An empty mask after a directory separator lists no regular files;
       explicitly requested directory/drive entries still participate. */
    n=filelist_scan(w->list,path,pattern,flags);
    return change&&n<0?-2:n;
}
static u32 list_message(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
    struct filelist *l=w->list;u16 seg=lp>>16,off=lp,n;char text[124];int i;
    if(!l)return 0xffff;
    switch(msg){
    case 0x403: /* LB_DELETESTRING */
        i=filelist_delete(l,wp);if(i>=0)paint_control(w);return (u16)i;
    case 0x405:filelist_clear(l);paint_control(w);return 0;
    case 0x40c:return l->count;
    case 0x409:return (u16)l->selected;
    case 0x407:
        l->selected=wp<l->count?(i16)wp:-1;
        if(l->selected>=0)l->top=wp;
        paint_control(w);return (u16)l->selected;
    case 0x40b:return wp<l->count?strlen(l->text[wp]):0xffff;
    case 0x40a:
        if(wp>=l->count)return 0xffff;
        n=strlen(l->text[wp]);
        if((!seg&&!off)||(u32)off+n+1>65536UL||((u32)seg<<4)+off+n+1>0x100000UL)return 0xffff;
        fcopy_out(seg,off,l->text[wp],n+1);return n;
    case 0x401:case 0x402:case 0x40e:
        if(!seg||(u32)off+sizeof(text)>65536UL||((u32)seg<<4)+off+sizeof(text)>0x100000UL)return 0xffff;
        if(msg==0x402&&(w->style&0x30)&&!(w->style&0x40))return 0xffff;
        fstrncpy_in(text,seg,off,sizeof(text));
        if(msg==0x402)i=filelist_insert(l,wp,text);
        else i=msg==0x401?filelist_add(l,text,(w->style&2)!=0):list_directory(w,text,wp,0);
        paint_control(w);return (u16)i;
    case WM_KEYDOWN:
        i=l->selected;
        if(wp==0x26&&i>0)i--;else if(wp==0x28&&i+1<l->count)i++;
        else if(wp==0x24&&l->count)i=0;else if(wp==0x23&&l->count)i=l->count-1;else return 0;
        l->selected=i;
        if(i<l->top)l->top=i;
        if(i>=l->top+(w->h-4)/12)l->top=i-(w->h-4)/12+1;
        paint_control(w);
        {struct wnd *d=win_get(w->parent);if(d)win_send(d,WM_COMMAND,w->id,((u32)1<<16)|w->hwnd);}
        return 1;
    }
    return 0;
}
u32 u_DlgDirList(u16 ss,u16 ap)
{
    u16 flags=AW(0),label=AW(2),id=AW(4),off=AW(6),seg=AW(8),dlg=AW(10);
    struct wnd *w=id?find_ctl(dlg,id):0,*t=label?find_ctl(dlg,label):0;char spec[124],path[128];
    if((id?(!w||!w->list):!win_get(dlg))||!seg||(u32)off+sizeof(spec)>65536UL||((u32)seg<<4)+off+sizeof(spec)>0x100000UL)return 0;
    fstrncpy_in(spec,seg,off,sizeof(spec));
    if(!spec[0])return 0;
    {int result=list_directory(w,spec,flags,1);
     if(result<0){if(w&&result==-2){filelist_clear(w->list);paint_control(w);}return 0;}}
    fcopy_out(seg,off,spec,strlen(spec)+1);if(w)paint_control(w);
    if(t){files_directory_label(path);strncpy(t->title,path,100-1);t->title[100-1]=0;paint_control(t);}
    return 1;
}
u32 u_DlgDirSelect(u16 ss,u16 ap)
{
    u16 id=AW(0),off=AW(2),seg=AW(4),dlg=AW(6),n,dir=0;char text[128];
    struct wnd *w=find_ctl(dlg,id);const char *s;
    if(!w||!w->list||w->list->selected<0)return 0;
    s=w->list->text[w->list->selected];n=strlen(s);
    if(!strcmp(s,"[-c-]")){strcpy(text,"C:\\");n=3;dir=1;}
    else if(n>1&&s[0]=='['&&s[n-1]==']'){memcpy(text,s+1,n-2);text[n-2]='\\';text[n-1]=0;n--;dir=1;}
    else memcpy(text,s,n+1);
    if((!seg&&!off)||(u32)off+n+1>65536UL||((u32)seg<<4)+off+n+1>0x100000UL)return 0;
    fcopy_out(seg,off,text,n+1);return dir;
}
