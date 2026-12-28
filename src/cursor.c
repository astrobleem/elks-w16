/*
 * cursor.c - USER cursors, accelerator tables and WinHelp.
 *
 * Cursors: the standard arrow is Nano-X's own; the wait and cross cursors are drawn here; a
 * program's CURSOR resource (a Windows DIB with AND and XOR masks) becomes a Nano-X cursor,
 * halved from 32x32 to 16x16 because the screen is 320x200. SetCursor applies to every
 * top-level window of the program, so the shape holds wherever the pointer is over it.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_LoadAccelerators w16_doc_u_LoadAccelerators
#define u_TranslateAccelerator w16_doc_u_TranslateAccelerator
#define u_CreateCursor w16_edit_u_CreateCursor
#define u_DestroyCursorHandle w16_edit_u_DestroyCursorHandle
#endif
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define u_WinHelp w16_overlay_u_WinHelp
#endif
#include "dib.h"

/* ---------------------------------------------------------------- cursors */
#if W16_SELFLOAD
#define MAXCUR 20
#else
#define MAXCUR 8   /* four Paintbrush resources plus arrow, wait and cross */
#endif
static struct { u8 used, owned; GR_CURSOR_ID id; u16 resource; } cursors[MAXCUR];   /* HCURSOR_BASE + 2 * i; id 0 = the arrow */
static u16 cur_hcur;                /* the program's current cursor, 0 = the arrow */
static int cur_show;                /* ShowCursor count: hidden while negative */
static GR_CURSOR_ID cur_blank, cur_shown = (GR_CURSOR_ID)-1;
static u16 cur_std[3];              /* handles of the arrow, wait and cross cursors once made */

/* 16x16 hourglass and cross: fg bits are black, bg bits white (MSB = left) */
static const GR_BITMAP wait_fg[16] = { 0x7FFE, 0x7FFE, 0x2004, 0x1008, 0x0810, 0x0420, 0x0240, 0x0180,
                                       0x0180, 0x0240, 0x0420, 0x0810, 0x1008, 0x2004, 0x7FFE, 0x7FFE };
static const GR_BITMAP wait_bg[16] = { 0x0000, 0x0000, 0x1FF8, 0x0FF0, 0x07E0, 0x03C0, 0x0180, 0x0000,
                                       0x0000, 0x0180, 0x03C0, 0x07E0, 0x0FF0, 0x1FF8, 0x0000, 0x0000 };
static const GR_BITMAP cross_fg[16] = { 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0xFFFF,
                                        0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100, 0x0100 };
static const GR_BITMAP cross_bg[16] = { 0x0280, 0x0280, 0x0280, 0x0280, 0x0280, 0x0280, 0xFEFF, 0x0000,
                                        0xFEFF, 0x0280, 0x0280, 0x0280, 0x0280, 0x0280, 0x0280, 0x0280 };

static u16 cur_handle(GR_CURSOR_ID id)
{
    int i;
    for (i = 0; i < MAXCUR && cursors[i].used; i++)
        ;
    if (i == MAXCUR) {
        wlog("w16: cursor table full (%d)\n", MAXCUR);
        return 0;
    }
    memset(&cursors[i],0,sizeof(cursors[i]));
    cursors[i].used = 1;
    cursors[i].id = id;
    return (u16)(HCURSOR_BASE + 2 * i);
}

static GR_CURSOR_ID cur_id(u16 h)
{
    u16 i = (u16)(h - HCURSOR_BASE) >> 1;
    return (h >= HCURSOR_BASE && !(h & 1) && i < MAXCUR && cursors[i].used) ? cursors[i].id : 0;
}

static GR_CURSOR_ID current_id(void)
{
    static GR_BITMAP none[1];
    if (cur_show >= 0)
        return cur_id(cur_hcur);
    if (!cur_blank)
        cur_blank = GrNewCursor(1, 1, 0, 0, GR_RGB(0, 0, 0), GR_RGB(0, 0, 0), none, none);
    return cur_blank;
}

/* the cursor for every top-level window of the program (sent only when it changes) */
static void cur_apply(void)
{
    GR_CURSOR_ID id = current_id();
    int i;
    if (id == cur_shown)
        return;
    cur_shown = id;
    for (i = 0; i < MAXWIN; i++)
        if (wins[i].used && !wins[i].ctl) {
            GrSetWindowCursor(wins[i].frame, id);
            GrSetWindowCursor(wins[i].client, id);
        }
}

/* A class cursor belongs to that window (including registered children).
 * A NULL class cursor falls back to its parent/default Nano-X cursor. */
void cursor_class(GR_WINDOW_ID frame,GR_WINDOW_ID client,u16 h)
{
    GR_CURSOR_ID id=cur_id(h);
    GrSetWindowCursor(frame,id);
    GrSetWindowCursor(client,id);
}

/* a new top-level window takes the current cursor */
void cursor_attach(GR_WINDOW_ID frame, GR_WINDOW_ID client)
{
    GR_CURSOR_ID id = current_id();
    if (id) {
        GrSetWindowCursor(frame, id);
        GrSetWindowCursor(client, id);
    }
}

/* a program CURSOR resource: WORD hot x, WORD hot y, BITMAPINFOHEADER (height doubled), two colours,
 * XOR rows, AND rows; rows bottom-up. AND 1 is transparent, else XOR 1 is white and 0 black. */
static u16 res_cursor(const char *name, u16 id)
{
    u16 glen, len, cid = 0, w, h, bpp, stride, x, y, hx, hy, scale;
    u8 *g = res_load(RT_GROUP_CURSOR, name, id, &glen), *d;
    struct dib_info info;struct dib_memory memory;u32 and_pixels;
    GR_BITMAP fg[16], bg[16];
    GR_CURSOR_ID r;
    u16 handle;
    int i;
#if W16_SELFLOAD
    if (!g) {                                           /* Windows 2.x: no group directory */
        for (i = 0; i < MAXCUR; i++)
            if (id && cursors[i].used && cursors[i].resource == id)
                return (u16)(HCURSOR_BASE + 2 * i);
        d = win2_image(res_load(RT_CURSOR, name, id, &len), &len);
        if (!d)
            return 0;
        cid = id;
        goto have_image;
    }
#endif
    if (!g)
        return 0;
    if (glen >= 20)                                     /* first entry: WORD w, h, planes, bits, DWORD size, WORD id */
        cid = (u16)(g[18] | (g[19] << 8));
    free(g);
    if (!cid)
        return 0;
    /* Resource aliases resolve to the same task-owned cursor. Repeated tool
     * changes must not consume handles or allocate another server cursor. */
    for (i = 0; i < MAXCUR; i++)
        if (cursors[i].used && cursors[i].resource == cid)
            return (u16)(HCURSOR_BASE + 2 * i);
    if (!(d = res_load(RT_CURSOR, 0, cid, &len)))
        return 0;
#if W16_SELFLOAD
have_image:
#endif
    if(len<4){free(d);return 0;}
    hx=(u16)(d[0]|(d[1]<<8));hy=(u16)(d[2]|(d[3]<<8));
    memory.data=d+4;memory.length=len-4;
    if(!dib_icon_open(&info,dib_read_memory,&memory,len-4,&and_pixels)){free(d);return 0;}
    w=info.width;h=info.height;bpp=info.bpp;stride=(u16)info.stride;
    if(bpp!=1 || (w!=32&&w!=16) || h!=w || hx>=w || hy>=h){free(d);return 0;}
    scale = w / 16;
    memset(fg, 0, sizeof(fg));
    memset(bg, 0, sizeof(bg));
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            u16 sx = x * scale, sy = y * scale;
            const u8 *xr=d+4+info.pixels+stride*(h-1-sy), *ar=d+4+and_pixels+stride*(h-1-sy);
            int a = (ar[sx >> 3] >> (7 - (sx & 7))) & 1, v = (xr[sx >> 3] >> (7 - (sx & 7))) & 1;
            if (!a && v)
                fg[y] |= (GR_BITMAP)(0x8000u >> x);     /* white */
            else if (!a || v)
                bg[y] |= (GR_BITMAP)(0x8000u >> x);     /* black, and the inverting pixels */
        }
    free(d);
    handle = cur_handle(0);       /* refuse before allocating on the server */
    if (!handle)
        return 0;
    i = (handle - HCURSOR_BASE) / 2;
    r = GrNewCursor(16, 16, hx / scale, hy / scale, GR_RGB(255, 255, 255), GR_RGB(0, 0, 0), fg, bg);
    vlog("w16: cursor %u: %ux%u resource, hot spot %u,%u -> Nano-X cursor %d at 16x16\n", cid, w, h, hx, hy, (int)r);
    if (!r) {
        cursors[i].used = 0;
        return 0;
    }
    cursors[i].id = r;
    cursors[i].resource = cid;
    return handle;
}

/* Win16 CreateCursor accepts word-aligned top-down monochrome masks.
 * Nano-X cursor bits choose foreground (0) or background (1) under an opacity
 * mask. It cannot invert a pixel; refuse an XOR-only shape rather than lie.
 * Some VGA servers draw at most one 16-bit word per row. */
static int cursor_mask_range(u16 seg,u16 off,u16 n)
{
    return (seg||off)&&(u32)off+n<=0x10000UL&&((u32)seg<<4)+off+n<=0x100000UL;
}

u32 u_CreateCursor(u16 ss,u16 ap)
{
    u16 w,h,hx,hy,as,ao,xs,xo,stride,sx,sy,x,y,handle,slot;
    GR_BITMAP image[16]={0},opaque[16]={0};
    u8 and_row[4],xor_row[4];
    GR_CURSOR_ID id;
    if(ap>0xffeeu)return 0;
    if(AW(16)&&(!w16_mod||AW(16)!=w16_mod->dgroup))return 0;
    w=AW(10);h=AW(8);hx=AW(14);hy=AW(12);
    if(!w||!h||w>32||h>32||hx>=w||hy>=h)return 0;
    as=AW(6);ao=AW(4);xs=AW(2);xo=AW(0);stride=((w+15)/16)*2;
    if(!cursor_mask_range(as,ao,stride*h)||!cursor_mask_range(xs,xo,stride*h))return 0;
    sx=w>16?2:1;sy=h>16?2:1;
    /* Use two rows/columns per output bit on wide/tall formats, as with resources. */
    for(y=0;y<h;y++){
        fcopy_in(and_row,as,ao+y*stride,stride);
        fcopy_in(xor_row,xs,xo+y*stride,stride);
        for(x=0;x<w;x++){
            int bit=128>>(x&7),a=and_row[x>>3]&bit,b=xor_row[x>>3]&bit;
            if(a&&b)return 0;
            if(!a && !(y%sy) && !(x%sx)){
                GR_BITMAP out=(GR_BITMAP)(0x8000u>>(x/sx));
                opaque[y/sy]|=out;
                if(b)image[y/sy]|=out;
            }
        }
    }
    handle=cur_handle(0);
    if(!handle)return 0;
    slot=(handle-HCURSOR_BASE)/2;
    id=GrNewCursor((w+sx-1)/sx,(h+sy-1)/sy,hx/sx,hy/sy,
                   GR_RGB(0,0,0),GR_RGB(255,255,255),image,opaque);
    if(!id){cursors[slot].used=0;return 0;}
    cursors[slot].id=id;cursors[slot].owned=1;
    return handle;
}

u32 u_DestroyCursorHandle(u16 ss,u16 ap)
{
    u16 h,i;
    extern u32 u_DestroyCursor(u16,u16);        /* legacy global cursor images */
    if(ap>0xfffeu)return 0;
    h=AW(0);i=(u16)(h-HCURSOR_BASE)>>1;
    if(h<HCURSOR_BASE||i>=MAXCUR||(h&1))return u_DestroyCursor(ss,ap);
    if(!cursors[i].used||!cursors[i].owned||h==cur_hcur||cursor_class_uses(h))return 0;
    GrDestroyCursor(cursors[i].id);
    cursors[i].used=0;
    return 1;
}

/* LoadCursor(hInstance, lpCursorName): IDC_WAIT and IDC_CROSS are drawn here, every other standard
 * cursor is the arrow; a program's own cursor comes from its resources */
u32 u_LoadCursor(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2), hinst = AW(4), id;
    char name[34];
    u16 handle;
    int which = 0;
    if (!hinst) {
        which = off == 0x7F02 ? 1 : off == 0x7F03 ? 2 : 0;
        if (!cur_std[which]) {
            handle = cur_handle(0);
            if (!handle)
                return 0;
            if (which) {
                int i = (handle - HCURSOR_BASE) / 2;
                cursors[i].id = GrNewCursor(16, 16, 7, 7, GR_RGB(0, 0, 0), GR_RGB(255, 255, 255),
                    (GR_BITMAP *)(which == 1 ? wait_fg : cross_fg),
                    (GR_BITMAP *)(which == 1 ? wait_bg : cross_bg));
                if (!cursors[i].id) {
                    cursors[i].used = 0;
                    return 0;
                }
            }
            cur_std[which] = handle;
        }
        return cur_std[which];
    }
    res_name(off, seg, name, &id);
    handle = res_cursor(name[0] ? name : 0, id);
    if (!handle) {
        wlog("w16: LoadCursor: cursor %s%s is not usable; the arrow stands in\n", name[0] ? name : "#", name[0] ? "" : "(ordinal)");
        if (!cur_std[0])
            cur_std[0] = cur_handle(0);
        return cur_std[0];
    }
    return handle;
}

/* SetCursor(hCursor): returns the previous cursor */
u32 u_SetCursor(u16 ss, u16 ap)
{
    u16 prev = cur_hcur;
    cur_hcur = AW(0);
    cur_apply();
    return prev;
}

/* ShowCursor(bShow): a display count, hidden while negative */
u32 u_ShowCursor(u16 ss, u16 ap)
{
    cur_show += AW(0) ? 1 : -1;
    cur_apply();
    return (u16)cur_show;
}

void cursor_census(u16 *n)
{
    int i;
    *n = 0;
    for (i = 0; i < MAXCUR; i++)
        if (cursors[i].used && cursors[i].id)
            (*n)++;
}

/* Drag cursors are temporary server objects, kept on the caller's stack.
 * A native mono image is snapshotted rather than cached under a recycled
 * global handle. Nano-X cannot represent XOR-only cursor pixels. */
static GR_CURSOR_ID drag_native_cursor(u16 h)
{
 u8 *d;u16 len,x,y,w,ht,scale,hx,hy;u32 ptr,mask;GR_CURSOR_ID id=0;
 struct dib_info info;struct dib_memory memory;GR_BITMAP fg[16],bg[16];
 d=image_snapshot(h,&len);if(!d)return 0;
 memory.data=d;memory.length=len;
 if(!dib_icon_open(&info,dib_read_memory,&memory,len,&mask)||info.bpp!=1||info.width!=info.height||(info.width!=16&&info.width!=32))goto done;
 if(!global_pointer(h,&ptr)||!ptr)goto done;
 hx=rd16(ptr>>16,0);hy=rd16(ptr>>16,2);global_unlock(h);
 w=info.width;ht=info.height;if(hx>=w||hy>=ht)goto done;
 scale=w/16;memset(fg,0,sizeof(fg));memset(bg,0,sizeof(bg));
 for(y=0;y<16;y++)for(x=0;x<16;x++){
  u16 sx=x*scale,sy=y*scale;
  const u8 *xr=d+info.pixels+info.stride*(ht-1-sy),*ar=d+mask+((w+31)/32)*4*(ht-1-sy);
  int a=(ar[sx>>3]>>(7-(sx&7)))&1,v=(xr[sx>>3]>>(7-(sx&7)))&1;
  if(a&&v)goto done;
  if(!a){if(v)fg[y]|=(GR_BITMAP)(0x8000u>>x);else bg[y]|=(GR_BITMAP)(0x8000u>>x);}
 }
 id=GrNewCursor(16,16,hx/scale,hy/scale,GR_RGB(255,255,255),GR_RGB(0,0,0),fg,bg);
done:
 free(d);return id;
}
static int drag_cursor_id(u16 h,GR_CURSOR_ID *id,int *owned)
{
 u16 i=(u16)(h-HCURSOR_BASE)/2;*owned=0;
 if(!h){*id=0;return 1;}
 if(h>=HCURSOR_BASE&&!(h&1)&&i<MAXCUR&&cursors[i].used){*id=cursors[i].id;return 1;}
 if(!global_image(h,0))return 0;
 *id=drag_native_cursor(h);*owned=1;return *id!=0;
}
int cursor_drag_start(struct drag_cursor *state,u16 h)
{
 GR_BITMAP fg[16],bg[16];int x,y,owned;
 memset(state,0,sizeof(*state));state->old=cur_hcur;
 if(cur_show==32767||!drag_cursor_id(h,&state->good,&owned))return 0;
 state->owned=(u8)owned;memset(fg,0,sizeof(fg));memset(bg,0,sizeof(bg));
 for(y=0;y<16;y++)for(x=0;x<16;x++){
  int dx=x-7,dy=y-7,r=dx*dx+dy*dy;
  if(r<=45){if(r>=25||(dx-dy<=1&&dx-dy>=-1))fg[y]|=(GR_BITMAP)(0x8000u>>x);else bg[y]|=(GR_BITMAP)(0x8000u>>x);}
 }
 state->bad=GrNewCursor(16,16,7,7,GR_RGB(0,0,0),GR_RGB(255,255,255),fg,bg);
 if(!state->bad){if(state->owned)GrDestroyCursor(state->good);return 0;}
 cur_show++;return 1;
}
void cursor_drag_choose(struct drag_cursor *state,u16 reply)
{
 GR_CURSOR_ID id=reply?state->good:state->bad,retired=0;int i,owned;
 if(reply>1){
  if(state->alternate_handle!=reply){
   GR_CURSOR_ID next;
   if(drag_cursor_id(reply,&next,&owned)){
    retired=state->alternate;
    state->alternate=owned?next:0;state->alternate_handle=owned?reply:0;id=next;
   }
  }else id=state->alternate;
 }
 if(cur_show<0)id=current_id();
 if(id!=cur_shown){
  cur_shown=id;
  for(i=0;i<MAXWIN;i++)if(wins[i].used&&!wins[i].ctl){GrSetWindowCursor(wins[i].frame,id);GrSetWindowCursor(wins[i].client,id);}
 }
 if(retired)GrDestroyCursor(retired);
}
void cursor_drag_end(struct drag_cursor *state)
{
 cur_hcur=state->old;cur_show--;cur_apply();
 if(state->owned)GrDestroyCursor(state->good);
 if(state->alternate)GrDestroyCursor(state->alternate);
 GrDestroyCursor(state->bad);
}

/* ---------------------------------------------------------------- accelerators */
#if W16_SELFLOAD
#define MAXACC 4
#else
#define MAXACC 2
#endif
struct accel { u8 fl; u16 key, cmd; };          /* FVIRTKEY 1, FNOINVERT 2, FSHIFT 4, FCONTROL 8, FALT 16, last 0x80 */
static struct { u8 used, n; struct accel e[16]; } accels[MAXACC];

/* LoadAccelerators(hInstance, lpTableName) */
u32 u_LoadAccelerators(u16 ss, u16 ap)
{
    char name[34];
    u16 id, len, k;
    u8 *d;
    int i;
    res_name(AW(0), AW(2), name, &id);
    for (i = 0; i < MAXACC && accels[i].used; i++)
        ;
    if (i == MAXACC) {
        wlog("w16: LoadAccelerators: table full (%d)\n", MAXACC);
        return 0;
    }
    d = res_load(RT_ACCELERATOR, name[0] ? name : 0, id, &len);
    if (!d) {
        wlog("w16: LoadAccelerators: table %s%s not found\n", name[0] ? name : "#", name[0] ? "" : "(ordinal)");
        return 0;
    }
    accels[i].used = 1;
    accels[i].n = 0;
    for (k = 0; k + 5 <= len && accels[i].n < 16; k += 5) {
        struct accel *a = &accels[i].e[accels[i].n++];
        a->fl = d[k];
        a->key = (u16)(d[k + 1] | (d[k + 2] << 8));
        a->cmd = (u16)(d[k + 3] | (d[k + 4] << 8));
        if (a->fl & 0x80)
            break;
    }
    free(d);
    vlog("w16: LoadAccelerators %s: %u entries\n", name[0] ? name : "#", accels[i].n);
    return (u16)(HACCEL_BASE + 2 * i);
}

/* TranslateAccelerator(hWnd, hAccel, lpMsg): a matching key goes to the window as WM_COMMAND with 1 in
 * the high word of lParam; the key-up of a matched key is swallowed as well */
u32 u_TranslateAccelerator(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2), h = AW(4), i = (u16)(h - HACCEL_BASE) >> 1;
    u16 msg = rd16(seg, off + 2), key = rd16(seg, off + 4), mods = user_key_mods(), k;
    struct wnd *w = win_get(AW(6));
    if (h < HACCEL_BASE || (h & 1) || i >= MAXACC || !accels[i].used || !w)
        return 0;
    if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP && msg != WM_CHAR)
        return 0;
    for (k = 0; k < accels[i].n; k++) {
        const struct accel *a = &accels[i].e[k];
        int virt = a->fl & 1;
        if (a->key != key || (virt ? msg == WM_CHAR : msg != WM_CHAR))
            continue;
        if (virt && (((a->fl & 4) != 0) != ((mods & MWKMOD_SHIFT) != 0) ||
                     ((a->fl & 8) != 0) != ((mods & MWKMOD_CTRL) != 0) ||
                     ((a->fl & 16) != 0) != ((mods & MWKMOD_ALT) != 0)))
            continue;
        if (msg != WM_KEYUP && msg != WM_SYSKEYUP) {
            vlog("w16: accelerator key %04x -> WM_COMMAND %u\n", key, a->cmd);
            win_send(w, WM_COMMAND, a->cmd, 0x00010000ul);
        }
        return 1;
    }
    return 0;
}

/* WinHelp(hWnd, lpHelpFile, wCommand, dwData): there is no help viewer; HELP_QUIT (2) is silent */
u32 u_WinHelp(u16 ss, u16 ap)
{
    char file[40];
    u16 cmd = AW(4);
    if (cmd == 2)
        return 1;
    if (AW(8))
        fstrncpy_in(file, AW(8), AW(6), sizeof(file));
    else
        strcpy(file, "(none)");
    wlog("w16: WinHelp(\"%s\", command %u): no help viewer is available\n", file, cmd);
    message_box("Help is not available under w16.", "Help", 0x40);     /* MB_ICONASTERISK */
    return 0;
}
