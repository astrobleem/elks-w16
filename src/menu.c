/*
 * menu.c - USER menus. A window's class menu (a MENU resource) becomes a menu bar drawn in
 * the window frame under the caption; its popups drop down as Nano-X windows of their own.
 * Mouse: click a bar item, then an item. Keyboard: F10 or Alt+mnemonic opens a popup,
 * Up/Down move, Left/Right change popup, Enter or the item's mnemonic chooses, Esc closes.
 * The chosen item reaches the program as WM_COMMAND(id, 0), after WM_INITMENU and
 * WM_INITMENUPOPUP, as in Windows.
 * The system menu (the box at the left of the caption; Alt+Space, or F10 in a window without a
 * menu bar) is one more popup of the same kind, owned by its window. It starts with the
 * commands this layer carries out: Close, which reaches the window as WM_SYSCOMMAND SC_CLOSE.
 * Left/Right move between it and the menu bar, and a double-click on the box closes the window.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_LoadMenu w16_doc_u_LoadMenu
#define u_SetMenu w16_doc_u_SetMenu
#define u_GetSystemMenu w16_doc_u_GetSystemMenu
#define u_GetMenu w16_doc_u_GetMenu
#define u_GetSubMenu w16_doc_u_GetSubMenu
#define u_GetMenuItemCount w16_doc_u_GetMenuItemCount
#define u_GetMenuState w16_doc_u_GetMenuState
#define u_GetMenuString w16_doc_u_GetMenuString
#define u_HiliteMenuItem w16_doc_u_HiliteMenuItem
#define u_CheckMenuItem w16_doc_u_CheckMenuItem
#define u_EnableMenuItem w16_doc_u_EnableMenuItem
#define u_DrawMenuBar w16_doc_u_DrawMenuBar
#endif
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define u_InsertMenu w16_overlay_u_InsertMenu
#define u_AppendMenu w16_overlay_u_AppendMenu
#define u_ModifyMenu w16_overlay_u_ModifyMenu
#define u_DeleteMenu w16_overlay_u_DeleteMenu
#define u_ChangeMenu w16_overlay_u_ChangeMenu
#endif

#if W16_SELFLOAD
#define MAXMENU 32
#else
#define MAXMENU 2
#endif
#define SYSMENU MAXMENU       /* first window-owned system menu slot */
#define MENU_SLOTS (SYSMENU + MAXWIN)
struct menu {
    u8   used, idx;
    u16  hwnd;
    i16  bar_y;                         /* frame row of the bar, set when drawn */
    struct {u8 n;struct menu_item *it;} t;
    u16 capacity;
    u8 mdi_count;                       /* generated tail only; resource/custom items stay in place */
    i16 *x0,*x1,*tw,*aw,*mx,*mw;

};
/* One allocation sized to the actual item count. Small CLOCK/system menus
 * must not each reserve the full 128-item Paintbrush capacity. */
static struct menu *menus[MENU_SLOTS];
#define USED(i) (menus[i] && menus[i]->used)
static int scr_w = 320, scr_h = 200, asc = 10;
#define DBLCLICK_MS 800                 /* system menu box double-click (the 8088 draws the popup in between) */

#define ITEMH (font_h + 3)
#define SEPH  5
static struct {
    u8   open;
    u8   mi, top;                       /* menu, and the bar item whose popup is open */
    int  sel;                           /* row selected, -1 none */
    GR_WINDOW_ID wid;
    int  x, y, w, h;
    u8   rows, item[MENU_MAXITEMS], shown;
    i16  ry[MENU_MAXITEMS + 1];
    u32  opened;                        /* server time of the click that opened the system menu, 0 by key */
} pop;

static struct menu *mdi_sync(struct menu *mn);
static void close_popup(int redraw);

/* Resource popups keep their original, unique 1-based token in id.
 * Physical indices and parent indices may move; issued handles must not. */
static int popup_index(struct menu *mn,u16 token)
{
    int k;
    if(!token || token>MENU_MAXITEMS)return -1;
    for(k=0;k<mn->t.n;k++)
        if((mn->t.it[k].flags&MF_POPUP)&&mn->t.it[k].id==token)return k;
    return -1;
}

static u16 menu_popup_handle(struct menu *mn,int k)
{
    return (u16)(HMENU_BASE+HMENU_STRIDE*mn->idx+2*mn->t.it[k].id);
}

#if W16_SELFLOAD
/* A menu handed to another menu as a popup lives on inside that menu; its own
 * handle keeps working through this record of where it went. */
static struct { u8 mi, token; } merged[MAXMENU];
#endif

static struct menu *menu_of(u16 h, int *sub)
{
    u16 k = (u16)(h - HMENU_BASE), mi = k / HMENU_STRIDE, r = k % HMENU_STRIDE;
#if W16_SELFLOAD
    if (h >= HMENU_BASE && mi < MAXMENU && !r && merged[mi].token) {
        r = 2 * merged[mi].token;
        mi = merged[mi].mi;
    }
#endif
    if (h < HMENU_BASE || mi >= MENU_SLOTS || (r & 1) || !USED(mi))
        return 0;
    *sub = r ? popup_index(menus[mi],r/2) : -1;
    if(r&&*sub<0)return 0;
    return mdi_sync(menus[mi]);
}

/* label without '&' and without the accelerator after a tab; *mn: index of the mnemonic, -1 none */
static int label(const char *s, char *out, int *mn, const char **accel)
{
    int n = 0;
    *mn = -1;
    *accel = 0;
    for (; *s; s++) {
        if (*s == '\t') {
            *accel = s + 1;
            break;
        }
        if (*s == '&' && s[1] != '&') {
            if (s[1])
                *mn = n;
            continue;
        }
        if (*s == '&')
            s++;
        out[n++] = *s;
    }
    out[n] = 0;
    return n;
}

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

static char mnemonic(const struct menu_item *it)
{
    char buf[32];
    int mn;
    const char *a;
    label(it->text, buf, &mn, &a);
    return mn >= 0 ? upper(buf[mn]) : 0;
}

static int text_w(const char *s, int n)
{
    GR_SIZE w, h, b;
    if (n <= 0)
        return 0;
    gdi_text_size((void *)s, n, &w, &h, &b);
    asc = b;
    return w;
}

static int border_w(u32 style)
{
    return (style & WS_THICKFRAME) ? 3 : (style & (WS_BORDER | WS_CAPTION)) ? 1 : 0;
}

/* label, accelerator and mnemonic widths of every item, once */
static void measure(struct menu *mn, int x)
{
    u16 k;
#if W16_SELFLOAD
    if (!mn->hwnd)              /* from CreateMenu: measured once it is attached */
        return;
#endif
    for (k = 0; k < mn->t.n; k++) {
        char lb[32];
        int m;
        const char *a;
        int n = label(mn->t.it[k].text, lb, &m, &a);
        mn->tw[k] = (i16)text_w(lb, n);
        mn->aw[k] = (i16)(a ? text_w(a, (int)strlen(a)) : 0);
        mn->mx[k] = (i16)(m > 0 ? text_w(lb, m) : 0);
        mn->mw[k] = (i16)(m >= 0 ? text_w(lb + m, 1) : 0);
        if (mn->t.it[k].parent == 0xFF) {
            mn->x0[k] = (i16)x;
            x += mn->tw[k] + 12;
            mn->x1[k] = (i16)x;
        }
    }
}

/* Enumerate visible MDI children, including minimized groups, for the actual
 * borrowed Window menu. Slot order is stable across activation/z-order changes. */
static struct wnd *mdi_menu_child(u16 menu,u16 index,int *checked)
{
 int i,j;struct wnd *c,*w;
 for(i=0;i<MAXWIN;i++) {
  c=&wins[i];
  if(!c->used||c->active||c->cls!=CLASS_MDICLIENT||c->result!=menu)continue;
  for(j=0;j<MAXWIN;j++) {
   w=&wins[j];
   if(!w->used||w->active||w->ctl||w->parent!=c->hwnd||!w->visible)continue;
   if(index--==0){*checked=c->mdi_active==w->hwnd;return w;}
  }
  break;
 }
 return 0;
}

/* Build one generated Window-menu row from current window state. No guessed
 * menu positions or command ids: CLIENTCREATESTRUCT supplies the real handle. */
static int mdi_entry(struct menu *mn,u16 base,u16 ordinal,struct menu_item *it)
{
 u16 k,n,j,h;int checked,separator,number;struct wnd *w;
 memset(it,0,sizeof(*it));
 for(k=0;k<base;k++) {
  if(!(mn->t.it[k].flags&MF_POPUP))continue;
  h=menu_popup_handle(mn,k);separator=0;number=0;
  for(n=0;(w=mdi_menu_child(h,n,&checked))!=0;n++) {
   /* A custom command with this id must retain its meaning. */
   for(j=0;j<base;j++)if(!(mn->t.it[j].flags&(MF_POPUP|MF_SEPARATOR))&&mn->t.it[j].id==w->id)break;
   if(j<base)continue;
   if(!separator++) {
    if(!ordinal){it->parent=(u8)k;it->flags=MF_SEPARATOR;return 1;}
    ordinal--;
   }
   number++;
   if(ordinal--==0) {
    char *out=it->text;const char *t=w->title;
    it->parent=(u8)k;it->id=w->id;
    it->flags=(checked?MF_CHECKED:0)|((w->style&WS_DISABLED)?MF_GRAYED:0);
    if(number<10){*out++='&';*out++='0'+number;}
    else {*out++='0'+number/10;*out++='0'+number%10;}
    *out++=' ';
    while(*t&&out<it->text+sizeof(it->text)-1) {
     if(*t=='&'){if(out>=it->text+sizeof(it->text)-2)break;*out++='&';}
     *out++=*t++;
    }
    *out=0;return 1;
   }
  }
 }
 return 0;
}

/* Refresh on display/query, rather than duplicating lifecycle state in every
 * window. Grow transactionally; allocation failure leaves all custom rows and
 * removes stale generated commands. Existing popup indices are never reused. */
static struct menu *mdi_sync(struct menu *mn)
{
 u16 base=mn->t.n-mn->mdi_count,n=0,count,bytes;int changed=0,x=mn->x0[0];
 struct menu_item it;struct menu *next;
 if(mn->idx>=SYSMENU)return mn;
 while(base+n<MENU_MAXITEMS&&mdi_entry(mn,base,n,&it)) {
  if(n>=mn->mdi_count||memcmp(&it,&mn->t.it[base+n],sizeof(it)))changed=1;
  n++;
 }
 if(n!=mn->mdi_count)changed=1;
 if(!changed)return mn;
 if(pop.open&&pop.mi==mn->idx)close_popup(0);
 count=base+n;
 if(count>mn->capacity) {
  bytes=sizeof(*mn)+count*(sizeof(it)+6*sizeof(i16));
  next=calloc(1,bytes);
  if(!next){mn->t.n=(u8)base;mn->mdi_count=0;return mn;}
  *next=*mn;next->capacity=count;next->t.it=(struct menu_item*)(next+1);
  memcpy(next->t.it,mn->t.it,base*sizeof(it));
  next->x0=(i16*)(next->t.it+count);next->x1=next->x0+count;
  next->tw=next->x1+count;next->aw=next->tw+count;
  next->mx=next->aw+count;next->mw=next->mx+count;
  menus[mn->idx]=next;free(mn);mn=next;
 }
 for(n=0;base+n<count;n++){mdi_entry(mn,base,n,&it);mn->t.it[base+n]=it;}
 mn->t.n=(u8)count;mn->mdi_count=(u8)(count-base);
 measure(mn,x);return mn;
}

/* slot i, allocated on first use (zeroed) */
static struct menu *slot(int i,u16 count)
{
    struct menu *mn;
    u16 bytes;
    if(!count||count>MENU_MAXITEMS)return 0;
    if(menus[i]&&menus[i]->capacity==count)return menus[i];
    if(menus[i]){free(menus[i]);menus[i]=0;}
    bytes=sizeof(struct menu)+count*(sizeof(struct menu_item)+6*sizeof(i16));
    mn=calloc(1,bytes);
    if(!mn){wlog("w16: no memory for a menu (%u items, %u bytes)\n",count,bytes);return 0;}
    mn->idx=(u8)i;mn->capacity=count;
    mn->t.it=(struct menu_item*)(mn+1);
    mn->x0=(i16*)(mn->t.it+count);mn->x1=mn->x0+count;
    mn->tw=mn->x1+count;mn->aw=mn->tw+count;
    mn->mx=mn->aw+count;mn->mw=mn->mx+count;
    menus[i]=mn;return mn;
}

static int free_slot(void)
{
    int i;
#if W16_SELFLOAD
    for (i = 0; i < MAXMENU && (USED(i) || merged[i].token); i++)
#else
    for (i = 0; i < MAXMENU && USED(i); i++)
#endif
        ;
    if (i < MAXMENU)
        return i;
    wlog("w16: menu table full (%d menus)\n", MAXMENU);
    return -1;
}

#if W16_SELFLOAD
/* CreateMenu(): an empty menu; one row is reserved so its metrics exist. */
u32 u_CreateMenu(u16 ss,u16 ap)
{
    struct menu *mn;
    int i=free_slot();
    (void)ss;(void)ap;
    if(i<0||!(mn=slot(i,1)))return 0;
    mn->used=1;mn->hwnd=0;mn->t.n=0;mn->mdi_count=0;
    return (u16)(HMENU_BASE+HMENU_STRIDE*i);
}

/* DestroyMenu(hMenu): a popup inside another menu goes when that menu does. */
u32 u_DestroyMenu(u16 ss,u16 ap)
{
    int sub,i;
    struct menu *mn=menu_of(AW(0),&sub);
    if(!mn||mn->idx>=SYSMENU)return 0;
    if(sub>=0)return 1;
    menu_close_for(mn->hwnd);
    for(i=0;i<MAXMENU;i++)if(merged[i].token&&merged[i].mi==mn->idx)merged[i].token=0;
    i=mn->idx;menus[i]=0;free(mn);
    return 1;
}
#endif

/* attach a MENU resource to w as its menu bar; widths are measured once, here */
u16 menu_load(struct wnd *w, const char *name, u16 id)
{
    u8 *buf = w16_scratch;             /* shared scratch; never silently truncate a resource */
    struct menu *mn;
    GR_SCREEN_INFO si;
    u32 off;
    u16 len;
    u8 count;
    int i,k;
    if ((i = free_slot()) < 0)
        return 0;
    if (ne_res_find(w16_mod, RT_MENU, name, id, &off, &len)) {
        wlog("w16: menu %s not found in the program's resources\n", name ? name : "(ordinal)");
        return 0;
    }
    if (len > W16_SCRATCH) {
        wlog("w16: menu resource too large (%u bytes)\n", len);
        return 0;
    }
    if (ne_read(w16_mod, off, buf, len) || menu_parse_into(buf,len,0,MENU_MAXITEMS,&count,w16_mod->expver)) {
        wlog("w16: menu %s is malformed or has more than %d items\n", name ? name : "(ordinal)", MENU_MAXITEMS);
        return 0;
    }
    if(!(mn=slot(i,count)))return 0;
    if(menu_parse_into(buf,len,mn->t.it,count,&mn->t.n,w16_mod->expver))return 0;
    for(k=0;k<mn->t.n;k++)if(mn->t.it[k].flags&MF_POPUP)mn->t.it[k].id=k+1;
    mn->mdi_count=0;
    GrGetScreenInfo(&si);
    if (si.cols > 0) {
        scr_w = si.cols;
        scr_h = si.rows;
    }
    mn->used = 1;
    mn->hwnd = 0;
    if(w) {
        mn->hwnd=w->hwnd;
        mn->bar_y=(i16)(border_w(w->style)+((w->style&WS_CAPTION)==WS_CAPTION?font_h+2:0));
        measure(mn,border_w(w->style)+2);
        w->hmenu=(u16)(HMENU_BASE+HMENU_STRIDE*i);
    }
    return (u16)(HMENU_BASE+HMENU_STRIDE*i);
}

/* An unattached loaded menu can be installed once; replacing a menu detaches
 * but does not destroy the old handle. Popup/system handles are not bars. */
int menu_attach(struct wnd *w,u16 h)
{
    int sub;
    struct menu *mn=h?menu_of(h,&sub):0,*old;
    if(!w || (w->style&WS_CHILD))return 0;
    if(h && (!mn || sub>=0 || mn->idx>=SYSMENU ||
       (mn->hwnd && mn->hwnd!=w->hwnd)))return 0;
    menu_close_for(w->hwnd);
    old=menu_of(w->hmenu,&sub);
    if(old)old->hwnd=0;
    w->hmenu=h;
    if(mn) {
        mn->hwnd=w->hwnd;
        mn->bar_y=(i16)(border_w(w->style)+((w->style&WS_CAPTION)==WS_CAPTION?font_h+2:0));
        measure(mn,border_w(w->style)+2);
    }
    return 1;
}

u32 u_LoadMenu(u16 ss,u16 ap)
{
    char name[34];u16 id;
    if(!w16_mod || AW(4)!=w16_mod->dgroup)return 0;
    res_name(AW(0),AW(2),name,&id);
    return menu_load(0,name[0]?name:0,id);
}

u32 u_SetMenu(u16 ss,u16 ap)
{
    struct wnd *w=win_get(AW(2));
    int before,delta;
    if(!w)return 0;
    before=w->hmenu!=0;
    if(!menu_attach(w,AW(0)))return 0;
    delta=((w->hmenu!=0)-before)*MENUH;
    w->cy+=delta;w->ch-=delta;
    if(w->ch<0)w->ch=0;
    GrMoveWindow(w->client,w->cx,w->cy);
    GrResizeWindow(w->client,w->cw?w->cw:1,w->ch?w->ch:1);
    if(w->visible)GrClearArea(w->frame,0,0,w->w,w->h,GR_TRUE);
    win_invalidate_all(w,1);
    if(delta)win_send(w,WM_SIZE,0,((u32)(u16)w->ch<<16)|(u16)w->cw);
    return 1;
}

void menu_free(u16 h)
{
    int sub;
    struct menu *mn = menu_of(h, &sub);
    if (mn && sub < 0)
        mn->used = 0;
}

void menu_census(u16 *n)
{
    int i;
    *n = 0;
    for (i = 0; i < MENU_SLOTS; i++)
        if (USED(i))
            (*n)++;
}

static void draw_label(GR_WINDOW_ID wid, struct menu *mn, int k, int x, int y, GR_COLOR c)
{
    char lb[32];
    int m;
    const char *a;
    int n = label(mn->t.it[k].text, lb, &m, &a);
    gdi_fg(c);
    gdi_usebg(0);
    if (n)
        GrText(wid, gdi_gc, x, y, lb, n, GR_TFASCII | GR_TFTOP);
    if (mn->mw[k])
        GrLine(wid, gdi_gc, x + mn->mx[k], y + asc + 1, x + mn->mx[k] + mn->mw[k] - 1, y + asc + 1);
}

void menu_draw_bar(struct wnd *w, int y)
{
    int sub, k, b = border_w(w->style);
    struct menu *mn = menu_of(w->hmenu, &sub);
    GR_COLOR black = GR_RGB(0, 0, 0), white = GR_RGB(255, 255, 255);
    if (!mn || sub >= 0)
        return;
    mn->bar_y = (i16)y;
    gdi_fill(w->frame, white, b, y, w->w - 2 * b, MENUH - 1);
    gdi_fg(black);
    GrLine(w->frame, gdi_gc, b, y + MENUH - 1, w->w - b - 1, y + MENUH - 1);
    for (k = 0; k < mn->t.n; k++) {
        int hi = (mn->t.it[k].flags&MF_HILITE) || (pop.open && menus[pop.mi] == mn && pop.top == k), gray = (mn->t.it[k].flags & MF_GRAYED) != 0;
        if (mn->t.it[k].parent != 0xFF)
            continue;
        if (hi)
            gdi_fill(w->frame, GR_RGB(0, 0, 170), mn->x0[k], y, mn->x1[k] - mn->x0[k], MENUH - 1);
        draw_label(w->frame, mn, k, mn->x0[k] + 6, y + 1, hi ? white : gray ? GR_RGB(128, 128, 128) : black);
    }
}

static void draw_row(int r)
{
    struct menu *mn = menus[pop.mi];
    int k = pop.item[r], y = pop.ry[r], hi = r == pop.sel;
    const struct menu_item *it = &mn->t.it[k];
    GR_COLOR black = GR_RGB(0, 0, 0), white = GR_RGB(255, 255, 255), gray = GR_RGB(128, 128, 128), c;
    if (it->flags & MF_SEPARATOR) {
        gdi_fill(pop.wid, white, 1, y, pop.w - 2, SEPH);
        gdi_fg(black);
        GrLine(pop.wid, gdi_gc, 1, y + SEPH / 2, pop.w - 2, y + SEPH / 2);
        return;
    }
    gdi_fill(pop.wid, hi ? GR_RGB(0, 0, 170) : white, 1, y, pop.w - 2, ITEMH);
    c = hi ? white : (it->flags & MF_GRAYED) ? gray : black;
    if (it->flags & MF_CHECKED) {               /* check mark */
        int cy = y + ITEMH / 2;
        gdi_fg(c);
        GrLine(pop.wid, gdi_gc, 3, cy, 5, cy + 2);
        GrLine(pop.wid, gdi_gc, 5, cy + 2, 9, cy - 3);
        GrLine(pop.wid, gdi_gc, 3, cy + 1, 5, cy + 3);
        GrLine(pop.wid, gdi_gc, 5, cy + 3, 9, cy - 2);
    }
    draw_label(pop.wid, mn, k, 13, y + 1, c);
    if (mn->aw[k]) {
        const char *a = strchr(it->text, '\t') + 1;
        GrText(pop.wid, gdi_gc, pop.w - 6 - mn->aw[k], y + 1, (void *)a, (int)strlen(a), GR_TFASCII | GR_TFTOP);
    }
}

static void draw_popup(void)
{
    int r;
    gdi_fg(GR_RGB(0, 0, 0));
    GrRect(pop.wid, gdi_gc, 0, 0, pop.w, pop.h);
    for (r = 0; r < pop.rows; r++)
        draw_row(r);
}

static int usable(int r)
{
    const struct menu_item *it = &menus[pop.mi]->t.it[pop.item[r]];
    return !(it->flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED));
}

static void select_row(int r)
{
    int old = pop.sel;
    if (r == old)
        return;
    pop.sel = r;
    if (old >= 0)
        draw_row(old);
    if (r >= 0)
        draw_row(r);
}

static int row_at(int y)
{
    int r;
    for (r = 0; r < pop.rows; r++)
        if (y >= pop.ry[r] && y < pop.ry[r + 1])
            return r;
    return -1;
}

/* the window's own menu bar, redrawn (no bar item highlighted unless its popup is open) */
static void redraw_bar(struct wnd *w)
{
    int sub;
    struct menu *b = menu_of(w->hmenu, &sub);
    if (b && sub < 0 && w->visible)
        menu_draw_bar(w, b->bar_y);
}

/* redraw 0: another popup opens next, which draws the bar itself */
static void close_popup(int redraw)
{
    struct wnd *w;
    if (!pop.open)
        return;
    GrDestroyWindow(pop.wid);
    pop.open = 0;
    w = win_get(menus[pop.mi]->hwnd);
    if (!w)
        return;
    if (pop.mi >= SYSMENU)
        nc_sysbox(w, 0);
    if (redraw) {
        if (pop.mi < SYSMENU)
            redraw_bar(w);
        user_menu_restore_focus(w);
        ready_write();
    }
}

/* the window is being destroyed: drop its popup without drawing */
void menu_close_for(u16 hwnd)
{
    if (pop.open && menus[pop.mi]->hwnd == hwnd) {
        GrDestroyWindow(pop.wid);
        pop.open = 0;
    }
}

static void choose(int r)
{
    const struct menu_item *it = &menus[pop.mi]->t.it[pop.item[r]];
    u16 hwnd = menus[pop.mi]->hwnd, id = it->id;
    int sys = pop.mi >= SYSMENU;
    char text[sizeof(it->text)];
    if (!usable(r) || (it->flags & MF_POPUP))
        return;
    strcpy(text,it->text);
    close_popup(1);
    vlog("w16: %s item %u \"%s\" chosen -> %s\n", sys ? "system menu" : "menu", id, text,
         sys ? "WM_SYSCOMMAND" : "WM_COMMAND");
    w16_post(hwnd, sys ? WM_SYSCOMMAND : WM_COMMAND, id, 0);
}

/* open the popup of bar item top of menu mi; sel_first selects its first usable row (keyboard) */
static void open_popup(int mi, int top, int sel_first)
{
    struct menu *mn = menus[mi];
    struct wnd *w = win_get(mn->hwnd);
    int k, y = 1, wmax = 0, entering = !pop.open;
    GR_WINDOW_ID frame;
    u16 owner,token;
    if (!w || top<0 || top>=mn->t.n || !(mn->t.it[top].flags&MF_POPUP))
        return;
    frame=w->frame;owner=w->hwnd;token=mn->t.it[top].id;
    if (pop.open)
        close_popup(0);
    if (entering)
        win_send(w, WM_INITMENU, (u16)(HMENU_BASE + HMENU_STRIDE * mi + (mi>=SYSMENU?2:0)), 0);
    mn=menus[mi];
    if(!mn||!mn->used||mn->hwnd!=owner||win_get(owner)!=w||w->frame!=frame||(top=popup_index(mn,token))<0)return;
    {
        int pos = 0;
        for (k = 0; k < top; k++)
            if (mn->t.it[k].parent == 0xFF)
                pos++;
        /* the high word of lParam is TRUE for the system menu */
        win_send(w, WM_INITMENUPOPUP, menu_popup_handle(mn,top),
                 (u32)pos | (mi >= SYSMENU ? 0x10000ul : 0));
    }
    mn=menus[mi];
    if(!mn||!mn->used||mn->hwnd!=owner||win_get(owner)!=w||w->frame!=frame||(top=popup_index(mn,token))<0)
        return;                             /* the program destroyed its window meanwhile */
    mn=mdi_sync(mn);
    memset(&pop, 0, sizeof(pop));
    pop.mi = (u8)mi;
    pop.top = (u8)top;
    pop.sel = -1;
    for (k = 0; k < mn->t.n && pop.rows < MENU_MAXITEMS; k++) {
        int iw;
        if (mn->t.it[k].parent != top)
            continue;
        pop.item[pop.rows] = (u8)k;
        pop.ry[pop.rows++] = (i16)y;
        y += (mn->t.it[k].flags & MF_SEPARATOR) ? SEPH : ITEMH;
        iw = mn->tw[k] + (mn->aw[k] ? mn->aw[k] + 12 : 0);
        if (iw > wmax)
            wmax = iw;
    }
    pop.ry[pop.rows] = (i16)y;
    pop.w = wmax + 13 + 8;
    pop.h = y + 1;
    pop.x = w->x + mn->x0[top];
    pop.y = w->y + mn->bar_y + MENUH - 1;
    if (pop.x + pop.w > scr_w) pop.x = scr_w - pop.w;
    if (pop.y + pop.h > scr_h) pop.y = scr_h - pop.h;
    if (pop.x < 0) pop.x = 0;
    if (pop.y < 0) pop.y = 0;
    if (sel_first)
        for (k = 0; k < pop.rows; k++)
            if (usable(k)) {
                pop.sel = k;
                break;
            }
    pop.wid = GrNewWindowEx(GR_WM_PROPS_NODECORATE | GR_WM_PROPS_NOMOVE, "menu", GR_ROOT_WINDOW_ID, pop.x, pop.y,
                            pop.w, pop.h, GR_RGB(255, 255, 255));
    GrSelectEvents(pop.wid, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN | GR_EVENT_MASK_BUTTON_UP |
                   GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_KEY_UP);
    pop.open = 1;
    GrMapWindow(pop.wid);
    GrSetFocus(pop.wid);
    if (mi >= SYSMENU)
        nc_sysbox(w, 1);
    redraw_bar(w);                          /* highlights the open bar item, or none */
}

static int sys_index(struct wnd *w)
{
    return SYSMENU+(int)(w-wins);
}

static struct menu *system_menu(struct wnd *w)
{
    static const struct menu_item close_item = { 0, SC_CLOSE, 0, "&Close\tAlt+F4" };
    struct menu *mn;
    int i;
    if(!w || !(w->style&WS_SYSMENU) || (w->style&WS_CAPTION)!=WS_CAPTION || w->ctl)return 0;
    i=sys_index(w);
    if(USED(i))return menus[i];
#if W16_SELFLOAD
    {   /* Programs relabel and move the standard commands. */
        static const struct {u16 id;char text[20];} std[]={
            {0xf120,"&Restore\tAlt+F5"},{0xf010,"&Move\tAlt+F7"},{0xf000,"&Size\tAlt+F8"},
            {0xf020,"Mi&nimize\tAlt+F9"},{0xf030,"Ma&ximize\tAlt+F10"},{0,""},{SC_CLOSE,"&Close\tAlt+F4"},
            {0,""},{0xf130,"S&witch To\tCtrl+Esc"}};
        const int n=sizeof(std)/sizeof(std[0]);
        if(!(mn=slot(i,n+1)))return 0;
        mn->used=1;mn->hwnd=w->hwnd;mn->t.n=n+1;
        memset(mn->t.it,0,(n+1)*sizeof(*mn->t.it));
        for(i=0;i<n;i++){
            mn->t.it[i+1].id=std[i].id;
            mn->t.it[i+1].flags=std[i].id?0:MF_SEPARATOR;
            strcpy(mn->t.it[i+1].text,std[i].text);
        }
        mn->t.it[0].flags=MF_POPUP;mn->t.it[0].id=1;mn->t.it[0].parent=0xff;
        measure(mn,0);
        return mn;
    }
#endif
    if(!(mn=slot(i,2)))return 0;
    mn->used=1;mn->hwnd=w->hwnd;mn->t.n=2;
    mn->t.it[0].flags=MF_POPUP;mn->t.it[0].id=1;
    mn->t.it[0].parent=0xff;
    mn->t.it[1]=close_item;
    measure(mn,0);
    return mn;
}

int menu_sys_allows_close(struct wnd *w)
{
    int i=sys_index(w),k;
    struct menu *mn=menus[i];
    if(!mn)return 1;
    for(k=1;k<mn->t.n;k++)
        if(mn->t.it[k].parent==0 && mn->t.it[k].id==SC_CLOSE)
            return !(mn->t.it[k].flags&(MF_DISABLED|MF_GRAYED|MF_SEPARATOR));
    return 0;
}

/* Discard the window's private system menu, including on modal teardown. */
void menu_release_system(struct wnd *w)
{
    int i=sys_index(w);
    if(pop.open && pop.mi==i)close_popup(0);
    free(menus[i]);menus[i]=0;
}

u32 u_GetSystemMenu(u16 ss,u16 ap)
{
    struct wnd *w;
    struct menu *mn;
    if(ap>0xfffcu || !(w=win_get(AW(2))))return 0;
    if(AW(0)){
        if(pop.open&&pop.mi==sys_index(w))close_popup(1);
        menu_release_system(w);
        return 0;
    }
    mn=system_menu(w);
    return mn ? (u16)(HMENU_BASE+HMENU_STRIDE*mn->idx+2) : 0;
}

/* Open the owner window's actual popup, using any application modifications. */
int menu_sys_open(struct wnd *w, int sel_first, u32 click_time)
{
    struct menu *mn=system_menu(w);
    int b,i;
    if(!mn)return 0;
    i=mn->idx;
    if(pop.open && pop.mi==i)return 1;
    if(pop.open && pop.mi>=SYSMENU)close_popup(0);
    b=border_w(w->style);
    mn->x0[0]=(i16)b;
    mn->x1[0]=(i16)(b+font_h+1);
    mn->bar_y=(i16)b;
    vlog("w16: system menu of %04x opened\n",w->hwnd);
    open_popup(i,0,sel_first);
    if(!pop.open||pop.mi!=i)return 0;
    pop.opened=click_time;
    return 1;
}

static int bar_item_at(struct menu *mn, int x)
{
    int k;
    for (k = 0; k < mn->t.n; k++)
        if (mn->t.it[k].parent == 0xFF && x >= mn->x0[k] && x < mn->x1[k])
            return k;
    return -1;
}

/* a bar item chosen: open its popup, or send a command for a plain bar item */
static void bar_choose(int mi, int k, int sel_first)
{
    struct menu *mn = menus[mi];
    if (mn->t.it[k].flags & (MF_GRAYED | MF_DISABLED))
        return;
    if (mn->t.it[k].flags & MF_POPUP) {
        open_popup(mi, k, sel_first);
        return;
    }
    close_popup(1);
    w16_post(mn->hwnd, WM_COMMAND, mn->t.it[k].id, 0);
}

int menu_bar_click(struct wnd *w, int x, int y)
{
    int sub, k;
    struct menu *mn = menu_of(w->hmenu, &sub);
    if (!mn || sub >= 0 || y < mn->bar_y || y >= mn->bar_y + MENUH)
        return 0;
    k = bar_item_at(mn, x);
    if (k >= 0)
        bar_choose(mn->idx, k, 0);
    return 1;
}

static int next_bar_item(struct menu *mn, int k, int dir)
{
    int i, n = mn->t.n;
    for (i = 1; i <= n; i++) {
        int j = ((k + dir * i) % n + n) % n;
        if (mn->t.it[j].parent == 0xFF)
            return j;
    }
    return k;
}

int menu_key(struct wnd *w, GR_KEY ch, u32 modifiers)
{
    int sub, k;
    struct menu *mn = menu_of(w->hmenu, &sub);
    if (!mn || sub >= 0)
        return 0;
    if (ch == MWKEY_F10) {
        for (k = 0; k < mn->t.n && mn->t.it[k].parent != 0xFF; k++)
            ;
        if (k < mn->t.n)
            bar_choose(mn->idx, k, 1);
        return 1;
    }
    if ((modifiers & MWKMOD_ALT) && ch > ' ' && ch < 127) {
        for (k = 0; k < mn->t.n; k++)
            if (mn->t.it[k].parent == 0xFF && mnemonic(&mn->t.it[k]) == upper((char)ch)) {
                bar_choose(mn->idx, k, 1);
                return 1;
            }
    }
    return 0;
}

int menu_event(GR_EVENT *ev)
{
    struct menu *mn;
    struct wnd *w;
    int r, k;
    if (!pop.open)
        return 0;
    mn = mdi_sync(menus[pop.mi]);
    if(!pop.open)return 0;
    switch (ev->type) {
    case GR_EVENT_TYPE_EXPOSURE:
        if (ev->exposure.wid != pop.wid)
            return 0;
        draw_popup();
        lat_shown("menu", 0);
        if (!pop.shown) {                   /* test hooks after the measurement */
            pop.shown = 1;
            vlog("w16: %s popup %u (%u rows) open at %d,%d %dx%d\n", pop.mi >= SYSMENU ? "system menu" : "menu",
                 pop.top, pop.rows, pop.x, pop.y, pop.w, pop.h);
            if (opt_dump[0] && pop.mi >= SYSMENU) {     /* -d: the system menu as drawn */
                static int nsys;
                char tag[12];
                GR_SCREEN_INFO si;
                GrGetScreenInfo(&si);       /* round trip: the server has drawn it */
                sprintf(tag, "sys%d", ++nsys);
                w16_dump_frame(tag);
            }
            ready_write();
        }
        return 1;
    case GR_EVENT_TYPE_BUTTON_DOWN:
        if (ev->button.wid == pop.wid) {
            r = row_at(ev->button.y);
            select_row(r >= 0 && usable(r) ? r : -1);
            return 1;
        }
        w = win_get(mn->hwnd);
        if (w && ev->button.wid == w->frame && ev->button.y >= mn->bar_y && ev->button.y < mn->bar_y + MENUH) {
            k = bar_item_at(mn, ev->button.x);
            if (k >= 0 && pop.mi >= SYSMENU && pop.opened && ev->button.time - pop.opened < DBLCLICK_MS && menu_sys_allows_close(w)) {
                u16 hwnd = w->hwnd;             /* double-click on the system menu box */
                close_popup(1);
                vlog("w16: system menu double-click -> WM_SYSCOMMAND SC_CLOSE\n");
                w16_post(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
            } else if (k < 0 || k == pop.top)
                close_popup(1);
            else
                bar_choose(pop.mi, k, 0);
            return 1;
        }
        close_popup(1);                     /* a click elsewhere only closes the menu */
        return 1;
    case GR_EVENT_TYPE_BUTTON_UP:
        if (ev->button.wid == pop.wid) {
            r = row_at(ev->button.y);
            if (r >= 0 && r == pop.sel)
                choose(r);
        }
        return 1;
    case GR_EVENT_TYPE_KEY_DOWN: {
        GR_KEY ch = ev->keystroke.ch;
        int n = pop.rows, i;
        if (ch == MWKEY_F4 && (ev->keystroke.modifiers & MWKMOD_ALT)) {
            /* Alt+F4 still closes the window. The key event belongs to the popup, which is gone once
             * closed, so passing it on would reach no window: send the owner SC_CLOSE here. */
            u16 owner = mn->hwnd;
            close_popup(1);
            vlog("w16: Alt+F4 with a menu open -> WM_SYSCOMMAND SC_CLOSE to %04x\n", owner);
            if((w=win_get(owner))&&menu_sys_allows_close(w))w16_post(owner, WM_SYSCOMMAND, SC_CLOSE, 0);
            return 1;
        }
        if (ch == 27 || ch == MWKEY_F10)
            close_popup(1);
        else if (ch == 13) {
            if (pop.sel >= 0)
                choose(pop.sel);
        } else if (ch == MWKEY_UP || ch == MWKEY_DOWN) {
            int dir = ch == MWKEY_UP ? -1 : 1, s = pop.sel < 0 ? (dir > 0 ? -1 : 0) : pop.sel;
            for (i = 1; i <= n; i++) {
                r = ((s + dir * i) % n + n) % n;
                if (usable(r)) {
                    select_row(r);
                    break;
                }
            }
        } else if (ch == MWKEY_LEFT || ch == MWKEY_RIGHT) {
            /* like Windows, the system menu sits before the first bar item and after the last */
            int dir = ch == MWKEY_LEFT ? -1 : 1, sub;
            struct menu *bar;
            w = win_get(mn->hwnd);
            bar = w ? menu_of(w->hmenu, &sub) : 0;
            if (bar && sub >= 0)
                bar = 0;
            if (pop.mi >= SYSMENU) {
                if (bar && bar->t.n)
                    bar_choose(bar->idx, next_bar_item(bar, dir > 0 ? bar->t.n - 1 : 0, dir), 1);
            } else {
                k = next_bar_item(mn, pop.top, dir);
                if (w && (dir > 0 ? k <= pop.top : k >= pop.top) && menu_sys_open(w, 1, 0))
                    ;                       /* wrapped past the end of the bar: the system menu */
                else
                    bar_choose(pop.mi, k, 1);
            }
        } else if (ch > ' ' && ch < 127) {
            for (r = 0; r < n; r++)
                if (usable(r) && mnemonic(&mn->t.it[pop.item[r]]) == upper((char)ch)) {
                    select_row(r);
                    choose(r);
                    break;
                }
        }
        return 1;
    }
    case GR_EVENT_TYPE_KEY_UP:
        return 1;
    }
    return 0;
}

int menu_ready_lines(char *buf, int size)
{
    int i, k, n = 0, nb, dialog = 0;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && wins[i].isdialog)
            dialog = 1;
    for (i = 0; i < MAXMENU && !dialog; i++) {
        struct wnd *w = USED(i) ? win_get(menus[i]->hwnd) : 0;
        if (!w || !w->visible)
            continue;
        for (k = 0, nb = 0; k < menus[i]->t.n; k++)
            if (menus[i]->t.it[k].parent == 0xFF && n < size - 40)
                n += sprintf(buf + n, "button %d %d %d\n", 1000 + nb++, w->x + (menus[i]->x0[k] + menus[i]->x1[k]) / 2,
                             w->y + menus[i]->bar_y + MENUH / 2);
    }
    if (pop.open)
        for (k = 0; k < pop.rows; k++)
            if (usable(k) && n < size - 40)
                n += sprintf(buf + n, "button %u %d %d\n", menus[pop.mi]->t.it[pop.item[k]].id, pop.x + pop.w / 2,
                             pop.y + (pop.ry[k] + pop.ry[k + 1]) / 2);
    return n;
}

/* ---------------------------------------------------------------- USER entry points */
/* GetMenu(hWnd) */
u32 u_GetMenu(u16 ss, u16 ap)
{
    struct wnd *w = win_get(AW(0));
    return w ? w->hmenu : 0;
}

/* GetSubMenu(hMenu, nPos) */
u32 u_GetSubMenu(u16 ss, u16 ap)
{
    int sub, k, pos = 0, want = (i16)AW(0);
    struct menu *mn = menu_of(AW(2), &sub);
    if (!mn)
        return 0;
    for (k = 0; k < mn->t.n; k++)
        if (mn->t.it[k].parent == (sub < 0 ? 0xFF : sub) && pos++ == want)
            return (mn->t.it[k].flags & MF_POPUP) ? menu_popup_handle(mn,k) : 0;
    return 0;
}

/* By command searches the chosen menu tree, not its siblings. Parent
 * indices always precede children even after insertion/compaction. */
static int menu_descendant(struct menu *mn,int k,int sub)
{
    if(sub<0)return 1;
    while(k>sub){
        int p=mn->t.it[k].parent;
        if(p==0xff||p>=k)return 0;
        k=p;
    }
    return k==sub;
}

static int menu_position(struct menu *mn,int sub,u16 idpos,u16 flags)
{
    int k,pos=0;
    for(k=0;k<mn->t.n;k++){
        struct menu_item *it=&mn->t.it[k];
        if(flags&MF_BYPOSITION){
            if(it->parent==(sub<0?0xff:sub)&&pos++==idpos)return k;
        }else if(!(it->flags&(MF_POPUP|MF_SEPARATOR))&&it->id==idpos&&
                 menu_descendant(mn,k,sub))return k;
    }
    return -1;
}

/* the item of menu h (bar or popup) named by id or by position */
static struct menu_item *find_item(u16 h, u16 idpos, u16 flags, struct menu **pmn)
{
    int sub,k;
    struct menu *mn=menu_of(h,&sub);
    if(!mn)return 0;
    *pmn=mn;k=menu_position(mn,sub,idpos,flags);
    return k<0?0:&mn->t.it[k];
}

#if W16_SELFLOAD
/* GetMenuItemID(hMenu, nPos) */
u32 u_GetMenuItemID(u16 ss,u16 ap)
{
    struct menu *mn;
    struct menu_item *it=find_item(AW(2),AW(0),MF_BYPOSITION,&mn);
    return !it?0xffff:it->flags&MF_POPUP?0xffff:it->id;
}
#endif

/* GetMenuItemCount(hMenu): direct items only, including separators/popups. */
u32 u_GetMenuItemCount(u16 ss,u16 ap)
{
    struct menu *mn;
    int sub,k,n=0;
    if(ap>0xfffeu || !(mn=menu_of(AW(0),&sub))) return 0xffff;
    for(k=0;k<mn->t.n;k++) if(mn->t.it[k].parent==(sub<0?0xff:sub)) n++;
    return (u16)n;
}

/* GetMenuState(hMenu,idOrPosition,flags). Popup count occupies high byte. */
u32 u_GetMenuState(u16 ss,u16 ap)
{
    struct menu *mn;
    struct menu_item *it=find_item(AW(4),AW(2),AW(0),&mn);
    int k,n=0,index;
    u16 state;
    if(!it) return 0xffff;
    state=it->flags;
    if(it->flags & MF_POPUP) {
        index=it-mn->t.it;
        for(k=0;k<mn->t.n;k++) if(mn->t.it[k].parent==index) n++;
        state=(state & 0xff) | ((u16)n<<8);
    }
    return state;
}

/* GetMenuString(hMenu,idOrPosition,out,maxChars,flags). Preserve the raw
 * ampersand mnemonic/tab accelerator bytes from the real resource. */
u32 u_GetMenuString(u16 ss,u16 ap)
{
    struct menu *mn;
    struct menu_item *it;
    u16 off=AW(4),seg=AW(6),n=0,max=AW(2);
    if((i16)max<=0 || !(off||seg) || (u32)off+max>0x10000UL ||
       ((u32)seg<<4)+off+max>0x100000UL) return 0;
    it=find_item(AW(10),AW(8),AW(0),&mn);
    if(it) while(n+1<max && it->text[n]) {
        wr8(seg,off+n,it->text[n]);n++;
    }
    wr8(seg,off+n,0);
    return n;
}

static void menu_changed(struct menu *mn)
{
    struct wnd *w = win_get(mn->hwnd);
    if (pop.open && menus[pop.mi] == mn)
        draw_popup();
    else if (mn->idx<SYSMENU && w && w->visible)
        menu_draw_bar(w, mn->bar_y);
}

/* Closing a changed popup must return focus to its still-live owner. Avoid
 * redraw until after compaction, as a redraw may synchronise the MDI tail. */
static int close_menu_edit(struct menu *mn)
{
    struct wnd *w;
    if(!pop.open||pop.mi!=mn->idx)return 0;
    close_popup(0);
    if((w=win_get(mn->hwnd)))user_menu_restore_focus(w);
    return 1;
}

/* The actual menu is flat storage with nested parent links. Shift only
 * indices, not popup tokens. MDI-generated rows remain an owned tail. */
#if W16_SELFLOAD
static u16 inserted;                    /* index of the row insert_menu added last */
#endif
static u32 insert_menu(u16 hm,u16 pos,u16 flags,u16 id,u16 seg,u16 off,int append)
{
    struct menu *mn,*next;
    struct menu_item item;
    u16 i,n,base,at,cap,bytes;
    /* Remember the popup before lookup. MDI sync may close it,
     * leaving a highlighted title that needs to be repainted. */
    int sub,x,k,count,closed,was_open=pop.open;
    if((flags&~(MF_BYPOSITION|MF_CHECKED|MF_DISABLED|MF_GRAYED|MF_SEPARATOR))||
       (append&&(flags&MF_BYPOSITION)))return 0;
    if(!(mn=menu_of(hm,&sub)) || (mn->idx>=SYSMENU && sub!=0))return 0;
    n=mn->t.n;base=n-mn->mdi_count;at=base;
    if(n>=MENU_MAXITEMS)return 0;
    if(!append){
        k=menu_position(mn,sub,pos,flags);
        if(k>=0){
            if(k>=base)return 0; /* generated rows are not application items */
            at=k;sub=mn->t.it[k].parent;
        }else{
            if(!(flags&MF_BYPOSITION))return 0;
            for(i=0,count=0;i<n;i++)if(mn->t.it[i].parent==(sub<0?0xff:sub))count++;
            if(pos!=0xffffu&&pos!=count)return 0;
        }
    }
    memset(&item,0,sizeof(item));
    item.parent=(u8)sub;
    item.flags=flags&~MF_BYPOSITION;
    if(!(flags&MF_SEPARATOR)){
        if(!(seg||off))return 0;
        for(i=0;i<sizeof(item.text);i++){
            if((u32)off+i>0xffffUL || ((u32)seg<<4)+off+i>0xfffffUL)return 0;
            if(!(item.text[i]=rd8(seg,off+i)))break;
        }
#if W16_SELFLOAD
        if(i==sizeof(item.text))item.text[--i]=0;       /* keep the row; its label is cut */
#else
        if(i==sizeof(item.text))return 0;
#endif
        item.id=id;
    }
    x=mn->x0[0];
    if(n==mn->capacity){
        cap=n+1;
        bytes=sizeof(*mn)+cap*(sizeof(item)+6*sizeof(i16));
        if(!(next=calloc(1,bytes)))return 0;
        *next=*mn;next->capacity=cap;next->t.it=(struct menu_item*)(next+1);
        memcpy(next->t.it,mn->t.it,n*sizeof(item));
        next->x0=(i16*)(next->t.it+cap);next->x1=next->x0+cap;
        next->tw=next->x1+cap;next->aw=next->tw+cap;
        next->mx=next->aw+cap;next->mw=next->mx+cap;
    }else next=mn;
    closed=close_menu_edit(mn);
    if(next!=mn){menus[mn->idx]=next;free(mn);mn=next;}
    for(i=0;i<n;i++)
        if(mn->t.it[i].parent!=0xff&&mn->t.it[i].parent>=at)mn->t.it[i].parent++;
    if(at<n)memmove(mn->t.it+at+1,mn->t.it+at,(n-at)*sizeof(item));
    mn->t.it[at]=item;
    mn->t.n=(u8)(n+1);
#if W16_SELFLOAD
    inserted=at;
#endif
    measure(mn,x);
    if(was_open || item.parent==0xff)menu_changed(mn);
    if(closed)ready_write();
    return 1;
}

static u32 append_menu(u16 hm,u16 flags,u16 id,u16 seg,u16 off)
{
    return insert_menu(hm,0xffff,flags,id,seg,off,1);
}

#if W16_SELFLOAD
/* Insert menu hs as a popup row: its rows move to the end of the target's flat
 * storage, below the new row, with popup tokens renumbered to stay unique. */
static u32 insert_popup(u16 hm,u16 pos,u16 flags,u16 hs,u16 seg,u16 off,int append)
{
    struct menu *mn,*from,*next;
    int sub,i;
    u16 n,m,at,token=0,cap,bytes;
    if(!(from=menu_of(hs,&sub))||sub>=0||from->idx>=SYSMENU||from->hwnd)return 0;
    if(!(mn=menu_of(hm,&sub))||mn==from||mn->mdi_count||from->mdi_count||
       mn->t.n+from->t.n>=MENU_MAXITEMS)return 0;
    if(!insert_menu(hm,pos,flags&~MF_POPUP,0,seg,off,append))return 0;
    mn=menu_of(hm,&sub);at=inserted;n=mn->t.n;m=from->t.n;cap=n+m;
    if(cap>mn->capacity){
        bytes=sizeof(*mn)+cap*(sizeof(struct menu_item)+6*sizeof(i16));
        if(!(next=calloc(1,bytes)))return 0;
        *next=*mn;next->capacity=cap;next->t.it=(struct menu_item*)(next+1);
        memcpy(next->t.it,mn->t.it,n*sizeof(struct menu_item));
        next->x0=(i16*)(next->t.it+cap);next->x1=next->x0+cap;
        next->tw=next->x1+cap;next->aw=next->tw+cap;
        next->mx=next->aw+cap;next->mw=next->mx+cap;
        next->x0[0]=mn->x0[0];
        menus[mn->idx]=next;free(mn);mn=next;
    }
    for(i=0;i<n;i++)if((mn->t.it[i].flags&MF_POPUP)&&mn->t.it[i].id>token)token=mn->t.it[i].id;
    mn->t.it[at].flags|=MF_POPUP;mn->t.it[at].id=++token;
    merged[from->idx].mi=mn->idx;merged[from->idx].token=(u8)token;
    for(i=0;i<m;i++){
        struct menu_item *it=&mn->t.it[n+i];
        *it=from->t.it[i];
        it->parent=(u8)(it->parent==0xff?at:it->parent+n);
        if(it->flags&MF_POPUP){
            int k;
            for(k=0,++token;k<MAXMENU;k++)
                if(k!=from->idx&&merged[k].token&&merged[k].mi==from->idx&&merged[k].token==it->id){
                    merged[k].mi=mn->idx;merged[k].token=(u8)token;
                }
            it->id=token;
        }
    }
    mn->t.n=(u8)cap;
    i=from->idx;menus[i]=0;free(from);
    measure(mn,mn->x0[0]);
    menu_changed(mn);
    return 1;
}
#endif

u32 u_InsertMenu(u16 ss,u16 ap)
{
#if W16_SELFLOAD
    if(ap<=0xfff4u&&(AW(6)&MF_POPUP))return insert_popup(AW(10),AW(8),AW(6),AW(4),AW(2),AW(0),0);
#endif
    return ap<=0xfff4u?insert_menu(AW(10),AW(8),AW(6),AW(4),AW(2),AW(0),0):0;
}

u32 u_AppendMenu(u16 ss,u16 ap)
{
#if W16_SELFLOAD
    if(ap<=0xfff6u&&(AW(6)&MF_POPUP))return insert_popup(AW(8),0xffff,AW(6),AW(4),AW(2),AW(0),1);
#endif
    return ap<=0xfff6u?append_menu(AW(8),AW(6),AW(4),AW(2),AW(0)):0;
}

/* ModifyMenu: update existing string commands/separators. Popup replacement
 * and bitmap/owner-drawn items need different ownership and are refused. */
static u32 modify_menu(u16 hm,u16 pos,u16 flags,u16 id,u16 seg,u16 off)
{
    struct menu *mn;
    struct menu_item *it;
    u16 i;
    int was_open=pop.open;
    char text[sizeof(mn->t.it[0].text)];
    if(flags&~(MF_BYPOSITION|MF_CHECKED|MF_DISABLED|MF_GRAYED|MF_SEPARATOR)) return 0;
    it=find_item(hm,pos,flags,&mn);
    if(!it || (it->flags&MF_POPUP)) return 0;
    text[0]=0;
    if(!(flags&MF_SEPARATOR)) {
        if(!(seg||off)) return 0;
        for(i=0;i<sizeof(text);i++) {
            if((u32)off+i>0xffffUL || ((u32)seg<<4)+off+i>0xfffffUL) return 0;
            text[i]=rd8(seg,off+i);
            if(!text[i]) break;
        }
#if W16_SELFLOAD
        if(i==sizeof(text)) text[--i]=0;
#else
        if(i==sizeof(text)) return 0;
#endif
    }
    it->id=flags&MF_SEPARATOR?0:id;
    it->flags=(it->flags&MF_END)|(flags&~MF_BYPOSITION);
    strcpy(it->text,text);
    measure(mn,mn->x0[0]);
    if(was_open || it->parent==0xff)menu_changed(mn);
    return 1;
}

u32 u_ModifyMenu(u16 ss,u16 ap)
{
    return ap<=0xfff4u?modify_menu(AW(10),AW(8),AW(6),AW(4),AW(2),AW(0)):0;
}

/* Delete a command, separator or an entire owned popup subtree. The
 * parent-index remap is computed in parent-before-child order. Deleted popup
 * tokens are never assigned to a new item in this loaded menu. RemoveMenu's
 * detached popup ownership is deliberately still unsupported. */
static u32 delete_menu(u16 h,u16 pos,u16 flags,int destroy_popup)
{
    struct menu *mn;
    struct menu_item *it;
    u8 remap[MENU_MAXITEMS];
    u16 i,k,n,base,kept=0,out=0;
    int x,closed,bar=pop.open;
    if(flags&~MF_BYPOSITION)return 0;
    it=find_item(h,pos,flags,&mn);
    if(!it||(!destroy_popup&&(it->flags&MF_POPUP)))return 0;
    if(mn->idx>=SYSMENU && h!=menu_popup_handle(mn,0))return 0;
    n=mn->t.n;base=n-mn->mdi_count;k=it-mn->t.it;
    if(k>=base)return 0; /* generated MDI entries belong to the client */
    /* Refuse before any mutation if the internal nesting is inconsistent. */
    for(i=0;i<n;i++){
        u8 p=mn->t.it[i].parent;
        if(p!=0xff&&(p>=i||!(mn->t.it[p].flags&MF_POPUP)))return 0;
    }
    if(it->parent==0xff)bar=1;
    x=mn->x0[0];
    closed=close_menu_edit(mn);
    for(i=0;i<n;i++){
        u8 p=mn->t.it[i].parent;
        if(i==k||(p!=0xff&&remap[p]==0xff)){remap[i]=0xff;continue;}
        remap[i]=(u8)out;mn->t.it[out]=mn->t.it[i];
        if(p!=0xff)mn->t.it[out].parent=remap[p];
        if(i<base)kept++;
        out++;
    }
    memset(mn->t.it+out,0,(n-out)*sizeof(*it));
    mn->t.n=(u8)out;mn->mdi_count=(u8)(out-kept);
    measure(mn,x);
    if(bar)menu_changed(mn);
    if(closed)ready_write();
    return 1;
}

u32 u_DeleteMenu(u16 ss,u16 ap)
{
    return ap<=0xfffau?delete_menu(AW(4),AW(2),AW(0),1):0;
}

/* Win16 ChangeMenu compatibility. The old insert form edits the same
 * owned string/separator tree; detached popup ownership remains refused. */
u32 u_ChangeMenu(u16 ss,u16 ap)
{
    u16 h,id,pos,flags,op;
    if(ap>0xfff4u)return 0;
    flags=AW(0);id=AW(2);pos=AW(8);h=AW(10);
    op=flags&0x1380;flags&=~0x1380;
#if W16_SELFLOAD
    if((flags&MF_POPUP)&&(op==0x0100||!op))
        return insert_popup(h,pos,op?flags&~MF_BYPOSITION:flags,id,AW(6),AW(4),op!=0);
#endif
    /* MF_APPEND ignores the old position selector; all item flags still validate. */
    if(op==0x0100)return append_menu(h,flags&~MF_BYPOSITION,id,AW(6),AW(4));
    if(op==0x0080)return modify_menu(h,pos,flags,id,AW(6),AW(4));
    if(!op)return insert_menu(h,pos,flags,id,AW(6),AW(4),0);
    if(op==0x0200||op==0x1000)return delete_menu(h,pos,flags,op==0x0200);
    return 0;
}

/* Highlight the actual menu bar item owned by this window. */
u32 u_HiliteMenuItem(u16 ss,u16 ap)
{
    struct wnd *w;struct menu *mn;struct menu_item *it;u16 f=AW(0),h=AW(4);
    if(ap>0xfff8u||(f&~(MF_HILITE|MF_BYPOSITION))||!(w=win_get(AW(6)))||w->hmenu!=h)return 0;
    it=find_item(h,AW(2),f,&mn);
    if(!it||it->parent!=0xff||it->flags&MF_SEPARATOR||mn->hwnd!=w->hwnd)return 0;
    it->flags=(it->flags&~MF_HILITE)|(f&MF_HILITE);redraw_bar(w);return 1;
}

/* CheckMenuItem(hMenu, wIDCheckItem, wCheck): previous state, or -1 */
u32 u_CheckMenuItem(u16 ss, u16 ap)
{
    struct menu *mn;
    struct menu_item *it = find_item(AW(4), AW(2), AW(0), &mn);
    u16 prev;
    if (!it)
        return 0xFFFF;
    prev = it->flags & MF_CHECKED;
    it->flags = (u16)((it->flags & ~MF_CHECKED) | (AW(0) & MF_CHECKED));
    if (pop.open && menus[pop.mi] == mn)
        draw_popup();
    return prev;
}

/* EnableMenuItem(hMenu, wIDEnableItem, wEnable): previous state, or -1 */
u32 u_EnableMenuItem(u16 ss, u16 ap)
{
    int was_open=pop.open;
    struct menu *mn;
    struct menu_item *it = find_item(AW(4), AW(2), AW(0), &mn);
    u16 prev;
    if (!it)
        return 0xFFFF;
    prev = it->flags & (MF_GRAYED | MF_DISABLED);
    it->flags = (u16)((it->flags & ~(MF_GRAYED | MF_DISABLED)) | (AW(0) & (MF_GRAYED | MF_DISABLED)));
    if(was_open || it->parent==0xff)menu_changed(mn);
    return prev;
}

/* DrawMenuBar(hWnd) */
u32 u_DrawMenuBar(u16 ss, u16 ap)
{
    int sub;
    struct wnd *w = win_get(AW(0));
    struct menu *mn = w ? menu_of(w->hmenu, &sub) : 0;
    if (mn && w->visible)
        menu_draw_bar(w, mn->bar_y);
    return 0;
}
