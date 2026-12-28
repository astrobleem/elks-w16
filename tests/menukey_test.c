/* Host test of menu.c's keyboard handling: Alt+F4 while a menu bar popup or the system menu is open
 * must close the popup and send the owner WM_SYSCOMMAND SC_CLOSE (the key event belongs to the popup,
 * so the normal Alt+F4 path, which looks the window up by the event's window, cannot see it).
 * Nano-X and the rest of USER are stubbed; menu.c and dlgtmpl.c (menu_parse) are the real ones.
 * Build: gcc -DW16_HOST -I$MWDIR/src/include -Isrc tests/menukey_test.c src/dlgtmpl.c */
#include <stdlib.h>
/* Simulate the small free heap left after CLOCK/About interactions. */
static size_t allocation_limit=512,last_allocation;
static void *bounded_calloc(size_t n,size_t size){last_allocation=n*size;return last_allocation>allocation_limit?0:calloc(n,size);}
#define calloc bounded_calloc
#include "../src/menu.c"
#undef calloc

/* ---- stubs: Nano-X */
static int next_wid = 100, destroyed, focus;
GR_WINDOW_ID GrNewWindowEx(GR_WM_PROPS p, const char *t, GR_WINDOW_ID par, GR_COORD x, GR_COORD y,
                           GR_SIZE w, GR_SIZE h, GR_COLOR bg) { return ++next_wid; }
void GrMoveWindow(GR_WINDOW_ID w,GR_COORD x,GR_COORD y) {}
void GrResizeWindow(GR_WINDOW_ID w,GR_SIZE x,GR_SIZE y) {}
void GrClearArea(GR_WINDOW_ID w,GR_COORD x,GR_COORD y,GR_SIZE width,GR_SIZE height,int expose) {}
void GrDestroyWindow(GR_WINDOW_ID wid) { destroyed = wid; }
void GrMapWindow(GR_WINDOW_ID wid) {}
void GrSelectEvents(GR_WINDOW_ID wid, GR_EVENT_MASK m) {}
void GrSetFocus(GR_WINDOW_ID wid) { focus = wid; }
void GrGetScreenInfo(GR_SCREEN_INFO *si) { memset(si, 0, sizeof(*si)); si->cols = 320; si->rows = 200; }
void GrLine(GR_DRAW_ID d, GR_GC_ID gc, GR_COORD x1, GR_COORD y1, GR_COORD x2, GR_COORD y2) {}
void GrRect(GR_DRAW_ID d, GR_GC_ID gc, GR_COORD x, GR_COORD y, GR_SIZE w, GR_SIZE h) {}
void GrText(GR_DRAW_ID d, GR_GC_ID gc, GR_COORD x, GR_COORD y, void *s, GR_COUNT n, GR_TEXTFLAGS f) {}

/* ---- stubs: the rest of w16 */
struct wnd wins[MAXWIN];
int font_h = 10;
GR_GC_ID gdi_gc;
char opt_dump[40];
u8 w16_scratch[W16_SCRATCH];
/* Actual fixture is a Windows 3.x MENU resource, owned by this module. */
static struct ne_module menu_module={.expver=0x0300};
struct ne_module *w16_mod=&menu_module;
static u8 fake_mem[65536];
u8 *host_ptr(u16 seg, u16 off, u16 n) { return fake_mem + (u16)(seg * 16 + off); }   /* never reached */
static int nposts;
static u16 post_hwnd, post_msg, post_wp;
struct wnd *win_get(u16 hwnd)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && wins[i].hwnd == hwnd)
            return &wins[i];
    return 0;
}
static u16 init_handle,popup_handle,popup_flags;
static int reset_in_init,mutate_in_init;
static u16 mutate_menu;
static void mutate_font_menu(int insert)
{
    if(insert){
        strcpy((char*)fake_mem+100,"New font");
        wr16(0,0,100);wr16(0,2,0);wr16(0,4,400);wr16(0,6,0);
        wr16(0,8,301);wr16(0,10,mutate_menu);
        if(!u_InsertMenu(0,0))mutate_in_init=-1;
    }else{
        wr16(0,0,0);wr16(0,2,400);wr16(0,4,mutate_menu);
        if(!u_DeleteMenu(0,0))mutate_in_init=-1;
    }
}
u32 win_send(struct wnd *w, u16 msg, u16 wp, u32 lp)
{
    if(msg==WM_INITMENU) {
        init_handle=wp;
        if(mutate_in_init==1)mutate_font_menu(1);
        if(reset_in_init) {
            wr16(0,0,1);wr16(0,2,w->hwnd);u_GetSystemMenu(0,0);
        }
    }
    if(msg==WM_INITMENUPOPUP){popup_handle=wp;popup_flags=(u16)(lp>>16);if(mutate_in_init==2)mutate_font_menu(0);}
    return 0;
}
void w16_post(u16 hwnd, u16 msg, u16 wp, u32 lp) { nposts++; post_hwnd = hwnd; post_msg = msg; post_wp = wp; }
void win_invalidate_all(struct wnd *w,int erase) {}
void res_name(u16 off,u16 seg,char *name,u16 *id) {name[0]=0;*id=off;}
void nc_sysbox(struct wnd *w, int open) {}
void user_menu_restore_focus(struct wnd *w) { GrSetFocus(w->client); }
void ready_write(void) {}
void lat_shown(const char *what, int synced) {}
int w16_dump_frame(const char *tag) { return 0; }
static unsigned bitmap_draws;
int bitmap_menu_size(u16 h,int *w,int *height)
{
    if(h!=0x0a20)return 0;
    *w=22;*height=18;return 1;
}
void bitmap_menu_draw(u16 h,GR_WINDOW_ID wid,int x,int y,int width,int height,GR_COLOR fg,GR_COLOR bg)
{
    if(h==0x0a20&&width==22&&height==18)bitmap_draws++;
}
void gdi_fg(GR_COLOR c) {}
static unsigned bar_fills, popup_fills;
void gdi_fill(GR_WINDOW_ID wid, GR_COLOR c, int x, int y, int w, int h)
{
    if(wid==wins[0].frame)bar_fills++;
    if(pop.open && wid==pop.wid)popup_fills++;
}
void gdi_usebg(int on) {}
void gdi_text_size(const char *s, int n, GR_SIZE *w, GR_SIZE *h, GR_SIZE *b) { *w = 8 * n; *h = 10; *b = 8; }
u32 gdi_sys_color(u16 idx) { return 0; }
void wlog(const char *f, ...) {}
void vlog(const char *f, ...) {}
/* a MENU resource: popup "&Settings" holding "&Analog" (1) and "&Digital" (2) */
static const u8 menu_res[] = { 0, 0, 0, 0,
    0x90, 0, '&', 'S', 'e', 't', 't', 'i', 'n', 'g', 's', 0,
    0x00, 0, 1, 0, '&', 'A', 'n', 'a', 'l', 'o', 'g', 0,
    0x80, 0, 2, 0, '&', 'D', 'i', 'g', 'i', 't', 'a', 'l', 0 };
static const u8 *active_res=menu_res;
static u16 active_len=sizeof(menu_res);
int ne_res_find(struct ne_module *m, u16 type, const char *name, u16 id, u32 *off, u16 *len)
{
    *off = 0; *len = active_len; return 0;
}
int ne_read(struct ne_module *m, u32 off, void *buf, u16 n) { memcpy(buf, active_res + off, n); return 0; }

/* ---- the test */
static int fails, cases;
static void check(int ok, const char *what)
{
    cases++;
    if (!ok)
        fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}
static int key(GR_KEY ch, int mods)
{
    GR_EVENT ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = GR_EVENT_TYPE_KEY_DOWN;
    ev.keystroke.wid = pop.open ? pop.wid : 0;
    ev.keystroke.ch = ch;
    ev.keystroke.modifiers = mods;
    return menu_event(&ev);
}
static struct wnd *mkwin(int i, u16 hwnd)
{
    struct wnd *w = &wins[i];
    memset(w, 0, sizeof(*w));
    w->used = w->visible = 1;
    w->hwnd = hwnd;
    w->style = WS_CAPTION | WS_SYSMENU;
    w->x = 10; w->y = 10; w->w = 200; w->h = 150;
    w->frame = 10 + i; w->client = 20 + i;
    return w;
}
static u16 system_handle(struct wnd *w,int reset)
{
    wr16(0,0,reset);wr16(0,2,w?w->hwnd:0);
    return u_GetSystemMenu(0,0);
}
static u16 item_flags(u16 h,u16 id,u16 flags)
{
    wr16(0,0,flags);wr16(0,2,id);wr16(0,4,h);
    return u_GetMenuState(0,0);
}
int main(void)
{
    struct wnd *w = mkwin(0, 0x100), *box = mkwin(1, 0x102);
    w->hmenu = menu_load(w, 0, 1);
    check(w->hmenu != 0, "menu bar loaded from a MENU resource");
    check(last_allocation<=512&&menus[0]->capacity==3,"tiny menu fits fragmented 512-byte heap budget");
    /* Exercise the genuine menu_load owner-version selector. The exact
       same old bytes are accepted from Win2 and rejected from Win3/unknown. */
    {
      static const u8 legacy_res[]={
        0x90,'&','S','e','t','t','i','n','g','s',0,
        0x00,1,0,'&','A','n','a','l','o','g',0,
        0x80,2,0,'&','D','i','g','i','t','a','l',0};
      struct menu *m;int sub;u16 legacy;
      active_res=legacy_res;active_len=sizeof(legacy_res);menu_module.expver=0x0203;
      legacy=menu_load(0,0,1);m=menu_of(legacy,&sub);
      check(legacy&&m&&sub<0&&m->t.n==3&&!strcmp(m->t.it[0].text,"&Settings")&&
            m->t.it[1].id==1&&m->t.it[2].id==2,"own Win2 module loads actual byte-flag MENU");
      if(legacy)menu_free(legacy);
      menu_module.expver=0x0300;
      check(!menu_load(0,0,1),"own Win3 module does not fall back to old MENU format");
      menu_module.expver=0;
      check(!menu_load(0,0,1),"unknown module version retains strict modern MENU format");
      menu_module.expver=0x0300;active_res=menu_res;active_len=sizeof(menu_res);
      legacy=menu_load(0,0,1);
      check(legacy!=0,"own Win3 module still loads actual word-flag MENU");
      if(legacy)menu_free(legacy);
    }

    {
      u16 second=menu_load(0,0,2),first=w->hmenu;
      check(second!=0 && menu_attach(w,second),"unattached menu replaces bar");
      check(menu_attach(box,first),"replaced menu can be reused");
      check(!menu_attach(w,first),"cannot share attached menu across windows");
      check(!menu_attach(w,second+2),"popup cannot become menu bar");
      check(menu_attach(box,0) && menu_attach(w,first),"detach and restore menu");
      menu_free(second);
    }
    /* menu bar popup, opened with F10 */
    nposts = 0;
    check(menu_key(w, MWKEY_F10, 0) && pop.open, "F10 opens the Settings popup");
    check(key(MWKEY_F4, MWKMOD_ALT) == 1, "Alt+F4 with the popup open is taken by the menu code");
    check(!pop.open && destroyed, "the popup is closed");
    check(nposts == 1 && post_hwnd == 0x100 && post_msg == WM_SYSCOMMAND && post_wp == SC_CLOSE,
          "the window gets WM_SYSCOMMAND SC_CLOSE");

    /* system menu, opened as Alt+Space does */
    nposts = 0;
    check(menu_sys_open(w, 1, 0) && pop.open && pop.mi == SYSMENU, "Alt+Space opens the system menu");
    check(last_allocation<=512&&menus[SYSMENU]->capacity==2,"system menu allocates only its two entries");
    check(key(MWKEY_F4, MWKMOD_ALT) == 1 && !pop.open, "Alt+F4 with the system menu open closes it");
    check(nposts == 1 && post_hwnd == 0x100 && post_msg == WM_SYSCOMMAND && post_wp == SC_CLOSE,
          "the window gets WM_SYSCOMMAND SC_CLOSE");

    /* the system menu of a second window (a message box): SC_CLOSE goes to that window */
    nposts = 0;
    menu_sys_open(box, 1, 0);
    key(MWKEY_F4, MWKMOD_ALT);
    check(nposts == 1 && post_hwnd == 0x102 && post_wp == SC_CLOSE, "a message box's system menu: SC_CLOSE to the box");

    {
        u16 h=system_handle(w,0),other=system_handle(box,0),fresh;
        struct wnd *plain=mkwin(2,0x104);
        plain->style=WS_CAPTION;
        check(h&&other&&h!=other&&system_handle(w,0)==h,"system copies are stable and window-owned");
        check(!system_handle(plain,0)&&!system_handle(0,0),"no handle for a window without a system menu");
        check(item_flags(h,0,MF_BYPOSITION)==0,"first popup row is the default Close command");
        check(!menu_attach(w,h),"system popup cannot become an application menu bar");
        item_flags(h,SC_CLOSE,0);
        wr16(0,0,MF_GRAYED);
        check(!u_EnableMenuItem(0,0)&&!menu_sys_allows_close(w)&&menu_sys_allows_close(box),
              "disabling Close is isolated to the owner");
        menu_sys_open(w,1,0);nposts=0;
        check(init_handle==h&&popup_handle==h&&popup_flags==1&&pop.sel==-1,
              "init notifications identify the returned popup and reflect disabled Close");
        key(MWKEY_F4,MWKMOD_ALT);
        check(!nposts&&!pop.open,"Alt+F4 honors disabled Close in the popup");
        strcpy((char*)fake_mem+100,"&Custom");
        wr16(0,0,100);wr16(0,2,0);wr16(0,4,0x210);wr16(0,6,0);wr16(0,8,h);
        check(u_AppendMenu(0,0)&&pop.open==0,"append a string to the system popup");
        menu_sys_open(w,1,0);nposts=0;key('c',0);
        check(nposts==1&&post_msg==WM_SYSCOMMAND&&post_wp==0x210&&post_hwnd==w->hwnd,
              "private command dispatches WM_SYSCOMMAND to its owner");
        wr16(0,0,0x0080);wr16(0,2,0x211);wr16(0,4,100);wr16(0,6,0);wr16(0,8,0x210);wr16(0,10,h);
        check(u_ChangeMenu(0,0)&&item_flags(h,0x211,0)==0,"legacy modify changes the command ID");
        wr16(0,0,0x0200);wr16(0,2,0);wr16(0,8,0x211);
        check(u_ChangeMenu(0,0)&&item_flags(h,0x211,0)==0xffff&&!u_ChangeMenu(0,0),
              "legacy delete removes a leaf and fails on nonexistent item");
        check(!system_handle(w,1)&&item_flags(h,SC_CLOSE,0)==0xffff,"reset invalidates the previous menu");
        fresh=system_handle(w,0);
        check(fresh&&item_flags(fresh,SC_CLOSE,0)==0&&item_flags(fresh,0x210,0)==0xffff,
              "reset restores defaults without the custom item");
        nposts=0;reset_in_init=1;
        check(!menu_sys_open(w,1,0)&&!pop.open&&!nposts,"reentrant reset during WM_INITMENU leaves no dangling popup");
        reset_in_init=0;
        menu_release_system(box);
        check(item_flags(other,SC_CLOSE,0)==0xffff,"window teardown invalidates its menu handle");
        plain->used=0;
    }

    /* A real bitmap command stores only the HBITMAP, honors its geometry
     * and dispatches the same command when clicked or keyed. */
    {
      u16 hm=w->hmenu+2; int sub;struct menu *m=menu_of(hm,&sub);u16 count=m->t.n;
      check(append_menu(hm,MF_BITMAP,0x310,0xbeef,0x0a20),"append accepts a validated low-word bitmap handle");
      m=menu_of(hm,&sub);
      check(m->t.n==count+1&&m->t.it[count].bitmap==0x0a20&&!m->t.it[count].text[0]&&m->tw[count]==22,"bitmap is a borrowed handle with measured width");
      check(!append_menu(hm,MF_BITMAP,0x311,0,0x0a22),"invalid bitmap is not installed");
      check(menu_key(w,MWKEY_F10,0)&&pop.open,"bitmap popup opens");
      check(pop.rows>=1&&pop.ry[pop.rows]-pop.ry[pop.rows-1]==20,"bitmap row uses its own height");
      bitmap_draws=0;draw_popup();check(bitmap_draws==1,"bitmap row is actually drawn");
      nposts=0;select_row(pop.rows-1);key(MWKEY_ENTER,0);
      check(nposts==1&&post_wp==0x310&&post_msg==WM_COMMAND,"bitmap chooses ordinary command");
      strcpy((char*)fake_mem+100,"Text again");
      check(modify_menu(hm,0x310,0,0x312,0,100),"bitmap can be changed back into text");
      m=menu_of(hm,&sub);check(!m->t.it[count].bitmap&&!strcmp(m->t.it[count].text,"Text again"),"string replacement clears bitmap handle");
      check(delete_menu(hm,0x312,0,1),"delete restored text command");
    }

    /* controls: Esc and a plain F4 close the popup without closing anything */
    nposts = 0;
    menu_key(w, MWKEY_F10, 0);
    key(27, 0);
    check(!pop.open && nposts == 0, "Esc closes the popup and sends nothing");
    menu_sys_open(w, 1, 0);
    key(MWKEY_F4, 0);
    check(pop.open && nposts == 0, "F4 without Alt does not close the window");
    key(27, 0);
    check(key(MWKEY_F4, MWKMOD_ALT) == 0 && nposts == 0, "with no menu open Alt+F4 is left to the window");


    allocation_limit=65535;
    /* Large menu resources and later popup handles must not alias other menus. */
    { int sub, i; u16 h;
      menu_free(w->hmenu);
      { static u8 large[1600];unsigned p=4,j;
        for(j=0;j<104;j++) {
            large[p++]=j==103?MF_END:0;large[p++]=0;
            large[p++]=(u8)j;large[p++]=1;
            memcpy(large+p,"Example",8);p+=8;
        }
        active_res=large;active_len=p;
        check(menu_load(w,0,1)!=0 && menus[0]->t.n==104,
              "runtime loader reads a complete 1252-byte menu");
        menu_free(w->hmenu);
      }
      memset(&menus[0]->t,0,sizeof(menus[0]->t));
      check(slot(0,MENU_MAXITEMS)!=0,"full-capacity menu allocation remains supported");
      menus[0]->used=1;menus[0]->t.n=MENU_MAXITEMS;
      for(i=0;i<MENU_MAXITEMS;i++) {
          menus[0]->t.it[i].parent=0xff;
          menus[0]->t.it[i].flags=MF_POPUP;menus[0]->t.it[i].id=i+1;
      }
      for(i=0;i<MENU_MAXITEMS;i++) {
          h=HMENU_BASE+2*(i+1);
          check(menu_of(h,&sub)==menus[0]&&sub==i,"popup handle retains full item index");
      }
      check(menu_of(HMENU_BASE+1,&sub)==0,"odd handles rejected");

    }
    /* The real retained Window submenu, custom rows and real child ids. */
    {
      struct wnd *c=mkwin(2,0x104),*a=mkwin(3,0x108),*b=mkwin(4,0x10c);
      struct menu *m;int sub;u16 h=HMENU_BASE+2;
      menu_free(w->hmenu);m=slot(0,3);m->used=1;m->hwnd=w->hwnd;m->t.n=3;w->hmenu=HMENU_BASE;
      memset(m->t.it,0,3*sizeof(*m->t.it));
      m->t.it[0].flags=MF_POPUP;m->t.it[0].id=1;m->t.it[0].parent=255;strcpy(m->t.it[0].text,"&Window");
      m->t.it[1].parent=0;m->t.it[1].id=301;strcpy(m->t.it[1].text,"&Cascade");
      m->t.it[2].parent=0;m->t.it[2].id=302;strcpy(m->t.it[2].text,"Custom");
      measure(m,5);
      c->cls=CLASS_MDICLIENT;c->parent=w->hwnd;c->result=h;c->mdi_active=a->hwnd;
      a->parent=b->parent=c->hwnd;a->id=1000;b->id=1001;
      strcpy(a->title,"Alpha & Beta");strcpy(b->title,"Games");b->style|=WS_MINIMIZE;
      m=menu_of(h,&sub);
      check(m&&m->t.n==6&&m->mdi_count==3&&sub==0,"MDI creates separator and visible/minimized children in actual submenu");
      check(m->t.it[1].id==301&&m->t.it[2].id==302&&m->x0[0]==5,"custom entries, ids and bar origin preserved");
      check(!strcmp(m->t.it[4].text,"&1 Alpha && Beta")&&m->t.it[4].flags==MF_CHECKED&&m->t.it[5].id==1001,"escaped title, current checkmark and actual child id");
      /* Hidden submenu edits must keep metrics and flags current without
       * painting the owner. Visible edits still need immediate feedback. */
      bar_fills=popup_fills=0;
      wr16(0,0,MF_GRAYED);wr16(0,2,301);wr16(0,4,h);
      check(u_EnableMenuItem(0,0)==0 && !bar_fills && !popup_fills &&
            (m->t.it[1].flags&MF_GRAYED),"no repaint for hidden command state");
      wr16(0,0,0);
      check(u_EnableMenuItem(0,0)==MF_GRAYED && !bar_fills,"hidden command reenabled");
      strcpy((char*)fake_mem+100,"Longer caption");
      check(modify_menu(h,301,0,301,0,100) && m->tw[1]==14*8 && !bar_fills,
            "hidden caption is measured without a bar repaint");
      strcpy((char*)fake_mem+100,"&Cascade");
      check(modify_menu(h,301,0,301,0,100) && !bar_fills,"hidden caption restored");
      wr16(0,0,MF_BYPOSITION|MF_GRAYED);wr16(0,2,0);wr16(0,4,HMENU_BASE);
      check(u_EnableMenuItem(0,0)==0 && bar_fills,"top-level state repaints bar");
      wr16(0,0,MF_BYPOSITION);u_EnableMenuItem(0,0);
      check(menu_key(w,'w',MWKMOD_ALT)&&pop.open,"open popup for visible edit");
      bar_fills=popup_fills=0;
      wr16(0,0,MF_GRAYED);wr16(0,2,301);wr16(0,4,h);
      check(u_EnableMenuItem(0,0)==0 && popup_fills,"visible command redraws popup");
      strcpy(b->title,"New title");wr16(0,0,0);
      check(u_EnableMenuItem(0,0)==MF_GRAYED && !pop.open && bar_fills,
            "MDI update closed popup and cleared highlight");
      strcpy(b->title,"Games");m=menu_of(h,&sub);
      check(menu_key(w,'w',MWKMOD_ALT)&&pop.open,"keyboard opens MDI Window menu");
      nposts=0;key('2',0);
      check(nposts==1&&post_msg==WM_COMMAND&&post_wp==1001&&post_hwnd==w->hwnd,"numbered child mnemonic posts existing restore/activation command");
      c->mdi_active=b->hwnd;strcpy(b->title,"Renamed");m=menu_of(h,&sub);
      check(!m->t.it[4].flags&&m->t.it[5].flags==MF_CHECKED&&!strcmp(m->t.it[5].text,"&2 Renamed"),"activation and title changes refresh without replacing custom rows");
      a->visible=0;m=menu_of(h,&sub);
      check(m->mdi_count==2&&m->t.it[4].id==1001&&!strcmp(m->t.it[4].text,"&1 Renamed"),"hidden child removed and remaining child numbered");
      menu_key(w,'w',MWKMOD_ALT);nposts=0;b->used=0;key('1',0);
      check(!pop.open&&!nposts,"lifecycle change closes stale popup before a command can target a dead child");
      m=menu_of(h,&sub);
      check(m->t.n==3&&!m->mdi_count&&m->t.it[2].id==302,"last child destruction removes generated separator and commands");
      a->visible=1;a->id=301;m=menu_of(h,&sub);
      check(m->t.n==3,"conflicting custom command id never duplicated");
      bar_fills=0;strcpy((char*)fake_mem+100,"&Cascade");
      check(insert_menu(h,0,0,305,0,100,1) && !bar_fills,"hidden append skips repaint");
      check(delete_menu(h,305,0,1) && !bar_fills,"hidden delete skips repaint");
      a->id=1000;b->used=1;allocation_limit=1;
      /* Force growth beyond the previous two-child allocation. */
      {struct wnd *d=mkwin(5,0x110);d->parent=c->hwnd;d->id=1002;strcpy(d->title,"Third");}
      m=menu_of(h,&sub);
      check(m->t.n==3&&!m->mdi_count&&m->t.it[1].id==301,"failed growth preserves custom rows and leaves no stale child ids");
      allocation_limit=65535;m=menu_of(h,&sub);
      check(m->mdi_count==4&&m->t.n==7,"retry after allocation failure populates live children");
      c->used=0;m=menu_of(h,&sub);
      check(m->t.n==3&&!m->mdi_count,"client destruction clears only generated rows");
      c->used=1;m=menu_of(h,&sub);check(m->capacity==7&&m->mdi_count==4,"reuse fixture has a generated tail");
      {static u8 reload[64];unsigned p=4,j;
       for(j=0;j<7;j++){reload[p++]=j==6?MF_END:0;reload[p++]=0;reload[p++]=20+j;reload[p++]=0;reload[p++]='X';reload[p++]=0;}
       menu_free(w->hmenu);active_res=reload;active_len=p;
       check(menu_load(w,0,1)!=0,"same-capacity menu slot reloads a different resource");
       m=menu_of(w->hmenu,&sub);
       check(m->t.n==7&&!m->mdi_count&&m->t.it[6].id==26,"resource reload cannot inherit the old generated-tail ownership");}

    }
    /* Paintbrush-like dynamic font entries precede later popups. The
     * actual resource parser, menu lookup, rendering and callbacks are used. */
    {
      static const u8 mutation_res[]={
        0,0,0,0,
        0x10,0,'&','F','o','n','t',0,
        0x80,0,0x2d,1,'P','l','a','c','e',0,
        0x10,0,'&','S','t','y','l','e',0,
        0x10,0,'N','e','s','t',0,
        0x80,0,0xf5,1,'N','e','s','t','e','d',0,
        0x80,0,0xf6,1,'&','X','r','a','y',0,
        0x90,0,'S','i','&','z','e',0,
        0x80,0,0x59,2,'S','i','z','e',0
      };
      struct menu *m;int sub,j;
      u16 font,style,nest,size,h;
      for(j=2;j<MAXWIN;j++)wins[j].used=0;
      menu_free(w->hmenu);active_res=mutation_res;active_len=sizeof(mutation_res);h=menu_load(w,0,1);
      check(h!=0,"ordinary nested menu resource loads");
      wr16(0,2,h);wr16(0,0,0);font=u_GetSubMenu(0,0);
      wr16(0,0,1);style=u_GetSubMenu(0,0);
      wr16(0,0,2);size=u_GetSubMenu(0,0);
      wr16(0,2,style);wr16(0,0,0);nest=u_GetSubMenu(0,0);
      check(font&&style&&nest&&size&&font!=style&&style!=size,"later and nested popup handles are distinct");
      m=menu_of(h,&sub);
      check(m&&m->t.n==8,"initial eight items");
      strcpy((char*)fake_mem+100,"New font");
      wr16(0,0,100);wr16(0,2,0);wr16(0,4,400);wr16(0,6,0);wr16(0,8,301);wr16(0,10,font);
      allocation_limit=1;
      check(!u_InsertMenu(0,0)&&menu_of(h,&sub)==m&&m->t.n==8,"allocation failure leaves every item and handle untouched");
      allocation_limit=65535;
      wr16(0,10,size);check(!u_InsertMenu(0,0),"by-command insert cannot target a sibling menu");
      wr16(0,10,font);wr16(0,6,MF_POPUP);check(!u_InsertMenu(0,0),"unsupported popup insertion refuses without mutation");
      wr16(0,6,0);check(u_InsertMenu(0,0)&&menu_of(style,&sub)&&sub==3,"insert before command shifts later popup index but not handle");
      check(menu_of(nest,&sub)&&sub==4&&menu_of(size,&sub)&&sub==7,"all original nested/later popup handles still resolve");
      check(item_flags(font,0,MF_BYPOSITION)==0&&item_flags(font,400,0)==0&&item_flags(size,400,0)==0xffff,"new item is first in the correct popup");
      wr16(0,0,0);wr16(0,2,400);wr16(0,4,font);
      check(u_DeleteMenu(0,0)&&menu_of(style,&sub)&&sub==2&&!u_DeleteMenu(0,0),"delete new command restores original order, missing id refused");
      mutate_menu=font;mutate_in_init=1;
      check(menu_key(w,'s',MWKMOD_ALT)&&mutate_in_init==1&&popup_handle==style&&pop.open,"WM_INITMENU can insert before requested popup without retargeting");
      nposts=0;key('x',0);
      check(nposts==1&&post_msg==WM_COMMAND&&post_wp==502,"real keyboard selects original Style command after insertion");
      mutate_in_init=2;
      check(menu_key(w,'s',MWKMOD_ALT)&&mutate_in_init==2&&popup_handle==style&&pop.open,"WM_INITMENUPOPUP can delete earlier item without retargeting");
      mutate_in_init=0;key(27,0);
      wr16(0,0,MF_BYPOSITION);wr16(0,2,0);wr16(0,4,style);
      check(u_DeleteMenu(0,0)&&!menu_of(nest,&sub)&&menu_of(size,&sub)&&sub==4,"delete popup removes descendants and invalidates only its handle");
      wr16(0,0,MF_BYPOSITION);wr16(0,2,0);wr16(0,4,h);
      check(u_DeleteMenu(0,0)&&!menu_of(font,&sub)&&menu_of(style,&sub)&&menu_of(size,&sub),"delete first popup preserves remaining original handles");
      wr16(0,0,0);wr16(0,2,h);check(u_GetSubMenu(0,0)==style,"remaining first popup has original Style handle");
      wr16(0,0,1);check(u_GetSubMenu(0,0)==size,"remaining second popup has original Size handle");
    }
    printf("== menus: %d passed, %d failed\n", cases - fails, fails);
    return fails != 0;
}
