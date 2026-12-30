/*
 * gdi.c - GDI: stock and created objects, device contexts and drawing,
 * mapped onto Nano-X graphics contexts. Coordinates are MM_TEXT client pixels.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linuxmt/mem.h>
#ifndef MEM_GETTANDY
#define MEM_GETTANDY 14        /* not defined by stock ELKS headers */
#endif
#ifndef MEM_GETPCJR
#define MEM_GETPCJR 15          /* expanded-PCjr kernels (pcjr-video-v0.9.2); the Tandy headers lack it */
#endif
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define g_GetNearestPaletteIndex w16_doc_g_GetNearestPaletteIndex
#define g_CreateFont w16_doc_g_CreateFont
#define g_CreateFontIndirect w16_doc_g_CreateFontIndirect
#define g_Escape w16_doc_g_Escape
#define g_MulDiv w16_doc_g_MulDiv
#define g_CreateDC w16_doc_g_CreateDC
#define g_SaveDC w16_doc_g_SaveDC
#define g_RestoreDC w16_doc_g_RestoreDC
#define u_DrawFocusRect w16_doc_u_DrawFocusRect
#define u_FrameRect w16_doc_u_FrameRect
#define u_InvertRect w16_doc_u_InvertRect
#define g_GetNearestColor w16_doc_g_GetNearestColor
#endif
#if W16_NATIVE_OVL >= 3 && !defined(W16_HOST)
#define g_GetBitmapBits w16_asset_g_GetBitmapBits
#define g_SetBitmapBits w16_asset_g_SetBitmapBits
#define g_ExtFloodFill w16_asset_g_ExtFloodFill
#define u_DrawIcon w16_asset_u_DrawIcon
#endif
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define g_EnumFonts w16_overlay_g_EnumFonts
#define g_EnumObjects w16_overlay_g_EnumObjects
#endif
#include "polygon.h"
#include "dib.h"

#define OBJ_PEN   1
#define OBJ_BRUSH 2
#define OBJ_FONT  3
#define MAXOBJ    24
#define NSTOCK    17

struct gobj { u8 type, used, null; u16 style, width; u32 color; };   /* fonts: style = height, width = weight;
                                                                        pattern brushes: style BS_PATTERN, width = bitmap */
#define BS_PATTERN 3
#if W16_RM_PATTERN_BRUSH == 1
#define MAXBMP 8 /* TetraVex keeps eight transition brush snapshots. */
#elif W16_RM_PATTERN_BRUSH == 0
#define MAXBMP 4
#elif W16_RM_PATTERN_BRUSH >= 4 && W16_RM_PATTERN_BRUSH <= MAXOBJ
#define MAXBMP W16_RM_PATTERN_BRUSH
#else
#error W16_RM_PATTERN_BRUSH must be 0, 1, or a snapshot count from 4 through MAXOBJ
#endif
static struct { u8 used, w, h, mono; u16 rows[16]; u32 colors[2]; } bmps[MAXBMP];      /* monochrome bitmaps up to 16x16 */
static struct gobj stock[NSTOCK];
static struct gobj objs[MAXOBJ];
static struct dc dcs[MAXDC];
#define DC_SAVE_DEPTH 4
#ifdef W16_LAZY_UI
static struct dc *dc_saved[MAXDC];
#else
static struct dc dc_saved[MAXDC][DC_SAVE_DEPTH];
#endif
static u8 dc_saved_count[MAXDC];
GR_GC_ID gdi_gc;

#define PS_NULL 5
#define OPAQUE 2
#define TRANSPARENT 1

GR_COLOR rgb_to_gr(u32 c)
{
    return GR_RGB((u8)c, (u8)(c >> 8), (u8)(c >> 16));
}

static struct gobj *obj_get(u16 h)
{
    if (h >= HSTOCK && h < HSTOCK + 2 * NSTOCK && !(h & 1))
        return &stock[(h - HSTOCK) >> 1];
    if (h >= HOBJ_BASE && h < HOBJ_BASE + 2 * MAXOBJ && !(h & 1) && objs[(h - HOBJ_BASE) >> 1].used)
        return &objs[(h - HOBJ_BASE) >> 1];
    return 0;
}

/* Windows 3.0 default system colours (COLORREF 0x00BBGGRR), also for hbrBackground = COLOR_xxx + 1 */
static const u32 syscolors[19] = {
    0xC0C0C0ul,   /* COLOR_SCROLLBAR */          0x808000ul,   /* COLOR_BACKGROUND */
    0x800000ul,   /* COLOR_ACTIVECAPTION */      0xFFFFFFul,   /* COLOR_INACTIVECAPTION */
    0xFFFFFFul,   /* COLOR_MENU */               0xFFFFFFul,   /* COLOR_WINDOW */
    0x000000ul,   /* COLOR_WINDOWFRAME */        0x000000ul,   /* COLOR_MENUTEXT */
    0x000000ul,   /* COLOR_WINDOWTEXT */         0xFFFFFFul,   /* COLOR_CAPTIONTEXT */
    0xC0C0C0ul,   /* COLOR_ACTIVEBORDER */       0xC0C0C0ul,   /* COLOR_INACTIVEBORDER */
    0xFFFFFFul,   /* COLOR_APPWORKSPACE */       0x800000ul,   /* COLOR_HIGHLIGHT */
    0xFFFFFFul,   /* COLOR_HIGHLIGHTTEXT */      0xC0C0C0ul,   /* COLOR_BTNFACE */
    0x808080ul,   /* COLOR_BTNSHADOW */          0x808080ul,   /* COLOR_GRAYTEXT */
    0x000000ul    /* COLOR_BTNTEXT */
};

u32 gdi_sys_color(u16 idx)
{
    return idx < 19 ? syscolors[idx] : 0xFFFFFFul;
}
#define sys_color gdi_sys_color

/* cached metrics of the Nano-X system font, which draws all text here */
static int fm_h = 13, fm_asc = 10, fm_avg = 6, fm_max = 11;

u32 brush_color(u16 hbrush, int *isnull)
{
    struct gobj *o;
    *isnull = 0;
    if (hbrush >= 1 && hbrush <= 21)
        return sys_color(hbrush - 1);
    o = obj_get(hbrush);
    if (!o || o->type != OBJ_BRUSH) {
        *isnull = 1;
        return 0;
    }
    *isnull = o->null;
    return o->color;
}

/* GC state as last sent to the server. On ELKS every Nano-X request costs the server a select()
 * and two read() calls, so only changes are sent. One GC per DC slot is kept for the life of the
 * program (GetDC/ReleaseDC then need no round trip); the last one is USER's scratch GC.
 * W16_NOCACHE=1 in the environment sends every state change and a new GC per DC, to measure. */
struct gcstate { GR_GC_ID gc; u8 known, usebg; int mode; GR_COLOR fg, bg; };
#define K_MODE  1
#define K_FG    2
#define K_BG    4
#define K_USEBG 8
#define K_PIXEL 16
static struct gcstate gcs[MAXDC + 1];
static u8 nocache, servertext;   /* W16_NOCACHE, W16_SERVERTEXT: before/after measurements */
#define GS(d) (&gcs[((d)->hdc - HDC_BASE) >> 1])

static GR_PIXELVAL invert_mask;
static u8 srv_exclend;                  /* the server implements GR_MODE_EXCLUDEENDPOINT */
#ifdef GR_MODE_HAVE_PALETTE16
static u8 srv_palette16;               /* queried once; palette values stay live */
#endif

#ifdef GR_MODE_HAVE_PACKED4
#define W16_PACKED4 0x5744
static u8 srv_packed4;
#endif

static void gs_mode(struct gcstate *g, int mode)
{
    if (srv_exclend)
        mode |= GR_MODE_EXCLUDEENDPOINT;
    if (nocache || !(g->known & K_MODE) || g->mode != mode) {
        GrSetGCMode(g->gc, mode);
        g->mode = mode;
        g->known |= K_MODE;
    }
}

static void gs_fg(struct gcstate *g, GR_COLOR c)
{
    if (nocache || !(g->known & K_FG) || (g->known & K_PIXEL) || g->fg != c) {
        GrSetGCForeground(g->gc, c);
        g->fg = c;
        g->known = (g->known | K_FG) & ~K_PIXEL;
    }
}

/* VGA planar drivers implement XOR but may treat INVERT as COPY.
 * On an indexed screen with a power-of-two palette, XOR every pixel bit
 * is exactly destination inversion, even if the palette has been changed. */
static void gs_xor_pixel(struct gcstate *g,GR_PIXELVAL pixel)
{
    gs_mode(g,GR_MODE_XOR);
    if (nocache || !(g->known & K_FG) || !(g->known & K_PIXEL) || g->fg != pixel) {
        GrSetGCForegroundPixelVal(g->gc,pixel);
        g->fg=pixel;
        g->known|=K_FG|K_PIXEL;
    }
}
static void gs_invert(struct gcstate *g)
{
    if (invert_mask) {
        gs_xor_pixel(g,invert_mask);
    } else {
        gs_mode(g,GR_MODE_INVERT);
        gs_fg(g,GR_RGB(255,255,255));
    }
}

static void gs_bg(struct gcstate *g, GR_COLOR c)
{
    if (nocache || !(g->known & K_BG) || g->bg != c) {
        GrSetGCBackground(g->gc, c);
        g->bg = c;
        g->known |= K_BG;
    }
}

static void gs_usebg(struct gcstate *g, int on)
{
    if (nocache || !(g->known & K_USEBG) || g->usebg != (u8)on) {
        GrSetGCUseBackground(g->gc, on ? GR_TRUE : GR_FALSE);
        g->usebg = (u8)on;
        g->known |= K_USEBG;
    }
}

/* USER's drawing (frames, menus, controls) goes through the scratch GC, always in copy mode */
void gdi_fg(GR_COLOR c)  { gs_fg(&gcs[MAXDC], c); }
void gdi_usebg(int on)   { gs_usebg(&gcs[MAXDC], on); }

void gdi_fill(GR_WINDOW_ID wid, GR_COLOR c, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0)
        return;
    gdi_fg(c);
    GrFillRect(wid, gdi_gc, x, y, w, h);
}

int gdi_init(void)
{
    static const u32 brushes[5] = { 0xFFFFFFul, 0xC0C0C0ul, 0x808080ul, 0x404040ul, 0x000000ul };
    int i;
    memset(stock, 0, sizeof(stock));
    memset(objs, 0, sizeof(objs));
    memset(dcs, 0, sizeof(dcs));
    for (i = 0; i < 5; i++) {               /* WHITE, LTGRAY, GRAY, DKGRAY, BLACK brushes */
        stock[i].type = OBJ_BRUSH; stock[i].color = brushes[i]; stock[i].used = 1;
    }
    stock[5].type = OBJ_BRUSH; stock[5].null = 1; stock[5].used = 1;     /* NULL_BRUSH */
    stock[6].type = OBJ_PEN; stock[6].color = 0xFFFFFFul; stock[6].used = 1;   /* WHITE_PEN */
    stock[7].type = OBJ_PEN; stock[7].color = 0; stock[7].used = 1;            /* BLACK_PEN */
    stock[8].type = OBJ_PEN; stock[8].null = 1; stock[8].used = 1;             /* NULL_PEN */
    for (i = 10; i <= 16; i++)              /* fonts: all map to the Nano-X system font */
        if (i != 15) { stock[i].type = OBJ_FONT; stock[i].used = 1; }
    stock[15].type=5;stock[15].used=1; /* DEFAULT_PALETTE */
    {
        GR_SCREEN_INFO si;
        GrGetScreenInfo(&si);
        invert_mask=0;
        if(si.pixtype==MWPF_PALETTE && si.ncolors>=2 && si.ncolors<=256 &&
           !(si.ncolors & (si.ncolors-1)))
            invert_mask=si.ncolors-1;
    }
    gdi_gc = GrNewGC();
    memset(gcs, 0, sizeof(gcs));
    gcs[MAXDC].gc = gdi_gc;
    {
        GR_GC_INFO gi;                  /* a patched server acknowledges the end-point flag */
        GrSetGCMode(gdi_gc, GR_MODE_COPY | GR_MODE_EXCLUDEENDPOINT);
        memset(&gi, 0, sizeof(gi));
        GrGetGCInfo(gdi_gc, &gi);
#ifdef GR_MODE_HAVE_PACKED4
        srv_packed4 = gi.gcid == gdi_gc && (gi.mode & GR_MODE_HAVE_PACKED4);
#endif
        srv_exclend = (gi.mode & GR_MODE_HAVE_EXCLUDEENDPOINT) != 0;
#ifdef GR_MODE_HAVE_PALETTE16
        srv_palette16 = gi.gcid == gdi_gc && (gi.mode & GR_MODE_HAVE_PALETTE16);
#endif
        GrSetGCMode(gdi_gc, GR_MODE_COPY);
        vlog("w16: Nano-X server %s line end points itself\n", srv_exclend ? "leaves out" : "draws");
    }
    {
        const char *e = getenv("W16_NOCACHE");
        nocache = e && *e == '1';
        if (nocache)
            wlog("w16: W16_NOCACHE: every GC state change is sent and every DC gets a new GC\n");
        e = getenv("W16_SERVERTEXT");
        servertext = e && *e == '1';
        if (servertext)
            wlog("w16: W16_SERVERTEXT: text is measured by the server (GrGetGCTextSize), not locally\n");
    }
    {
        GR_SIZE w, h, b;
        gdi_text_size("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &w, &h, &b);
        if (h > 4 && h < 40) {
            fm_h = h;
            fm_asc = b;
            fm_avg = (w + 26) / 52;
        }
        gdi_text_size("W", 1, &w, &h, &b);
        if (w > 0)
            fm_max = w;
    }
    return 0;
}

void gdi_census(u16 *ndc, u16 *nobj)
{
    int i;
    *ndc = *nobj = 0;
    for (i = 0; i < MAXDC; i++)
        if (dcs[i].used)
            (*ndc)++;
    for (i = 0; i < MAXOBJ; i++)
        if (objs[i].used)
            (*nobj)++;
    for (i = 0; i < MAXBMP; i++)
        if (bmps[i].used)
            (*nobj)++;
}


void gdi_shutdown(void)
{
    int i;
    bitmap_shutdown();
    palette_shutdown();
#if W16_RM_CLIP
    win_region_shutdown();
#endif
    for (i = 0; i < MAXDC; i++) {
#if W16_RM_CLIP
        if(dcs[i].used)dc_release(dcs[i].hdc);
#endif
        dcs[i].used = dcs[i].screen_measure = 0;
        dc_saved_count[i] = 0;
#ifdef W16_LAZY_UI
        free(dc_saved[i]); dc_saved[i] = 0;
#endif
        if (gcs[i].gc)
            GrDestroyGC(gcs[i].gc);
        gcs[i].gc = 0;
    }
    if (gdi_gc)
        GrDestroyGC(gdi_gc);
    gdi_gc = 0;
}

struct dc *dc_get(u16 hdc)
{
    u16 i = (u16)(hdc - HDC_BASE) >> 1;
    if (hdc < HDC_BASE || (hdc & 1) || i >= MAXDC || !dcs[i].used)
        return 0;
    return &dcs[i];
}

u16 dc_create(struct wnd *w, int paint)
{
    int i;
    struct dc *d;
    for (i = 0; i < MAXDC && dcs[i].used; i++)
        ;
    if (i == MAXDC) {
        wlog("w16: out of device contexts (%d)\n", MAXDC);
        return 0;
    }
    d = &dcs[i];
    dc_saved_count[i] = 0;
    memset(d, 0, sizeof(*d));
    d->used = 1; d->paint = paint; d->hdc = HDC_BASE + 2 * i; d->w = w;
    d->wid = w ? w->client : GR_ROOT_WINDOW_ID;    /* no window: the whole screen */
    if (!gcs[i].gc || nocache) {
        gcs[i].gc = GrNewGC();                     /* a round trip: done once per slot */
        gcs[i].known = 0;
    }
    d->gc = gcs[i].gc;
    d->rop2 = R2_COPYPEN;
    d->stretchmode = 1;
    gdi_map_init(d);
    d->pen = HSTOCK + 2 * 7;        /* BLACK_PEN */
    d->brush = HSTOCK + 2 * 0;      /* WHITE_BRUSH */
    d->palette=HSTOCK+2*15;
    d->font = HSTOCK + 2 * 13;      /* SYSTEM_FONT */
    d->textcolor = 0; d->bkcolor = 0xFFFFFFul; d->bkmode = OPAQUE;
    return d->hdc;
}

/* A private class DC is allocated on first use, not one per window slot.
 * Its identity and drawing state survive GetDC/ReleaseDC and paint cycles. */
u16 dc_create_owned(struct wnd *w,int paint)
{
    int i;u16 hdc;
    for(i=0;i<MAXDC;i++)if(dcs[i].used&&dcs[i].owned&&dcs[i].w==w){
        if(paint){
            if(dcs[i].paint)return 0;
            dcs[i].paint=1;
        }
        return dcs[i].hdc;
    }
    hdc=dc_create(w,paint);
    if(hdc)dc_get(hdc)->owned=1;
    return hdc;
}

void dc_release(u16 hdc)
{
    struct dc *d = dc_get(hdc);
    if (!d)
        return;
#if W16_RM_CLIP
    {
        int i=(hdc-HDC_BASE)>>1,j;
        struct dcclip *old=d->clip;
        if(d->owned)dc_clip_finish(d);
        d->clip=0;
        if(old)dc_clip_bind(d);
        dc_clip_drop(old);
        for(j=0;j<dc_saved_count[i];j++)dc_clip_drop(dc_saved[i][j].clip);
    }
#endif
    if (nocache) {
        GrDestroyGC(d->gc);
        GS(d)->gc = 0;
    }
#ifdef W16_LAZY_UI
    free(dc_saved[(hdc-HDC_BASE)>>1]); dc_saved[(hdc-HDC_BASE)>>1] = 0;
#endif
    dc_saved_count[(hdc-HDC_BASE)>>1] = 0;
    d->used = 0;
}

void dc_finish_paint(u16 hdc)
{
    struct dc *d=dc_get(hdc);
    if(!d||!d->owned){dc_release(hdc);return;}
#if W16_RM_CLIP
    dc_clip_finish(d);
#endif
    d->paint=0;
}
void dc_destroy_owned(struct wnd *w)
{
    int i;
    for(i=0;i<MAXDC;i++)if(dcs[i].used&&dcs[i].owned&&dcs[i].w==w)
        dc_release(dcs[i].hdc);
}

/* Saved selections remain live references even after the live DC changes.
 * ReleaseDC/DeleteDC drops all saves before a numeric handle can be reused. */
static int saved_object(u16 h)
{
    int i,j;
    for(i=0;i<MAXDC;i++)for(j=0;j<dc_saved_count[i];j++)
        if(dc_saved[i][j].pen==h||dc_saved[i][j].brush==h||dc_saved[i][j].font==h||dc_saved[i][j].palette==h)return 1;
    return 0;
}
u32 g_SaveDC(u16 ss,u16 ap)
{
    struct dc*d=dc_get(AW(0));int i,n;
    if(!d)return bitmap_savedc(AW(0));
    i=(AW(0)-HDC_BASE)>>1;n=dc_saved_count[i];
    if(n==DC_SAVE_DEPTH)return 0;
#ifdef W16_LAZY_UI
    if(!dc_saved[i] && !(dc_saved[i]=calloc(DC_SAVE_DEPTH,sizeof(*dc_saved[i]))))return 0;
#endif
#if W16_RM_CLIP
    dc_clip_retain(d->clip);
#endif
    dc_saved[i][n]=*d;
#if W16_RM_CLIP
    /* An update-region restriction belongs to BeginPaint, not SaveDC. */
    dc_saved[i][n].paint_clip=0;
    dc_saved[i][n].paint_region=0;
#endif
    dc_saved_count[i]++;return n+1;
}
u32 g_RestoreDC(u16 ss,u16 ap)
{
    struct dc*d=dc_get(AW(2));int i,n,target;u8 paint; i16 level=(i16)AW(0);
    if(!d)return bitmap_restoredc(AW(2),level);
    i=(AW(2)-HDC_BASE)>>1;n=dc_saved_count[i];
    target=level<0?(long)n+level:(long)level-1;
    if(!level||target<0||target>=n)return 0;
    paint=d->paint;
#if W16_RM_CLIP
    {
        struct dcclip *effective;
        GR_REGION_ID update;
        int j;
        /* Transfer the saved user clip only after a new paint intersection
         * (when needed) has been allocated. A failed restore changes nothing. */
        if(!dc_clip_replace(d,dc_saved[i][target].clip))return 0;
        effective=d->paint_clip;update=d->paint_region;
        *d=dc_saved[i][target];
        d->paint_clip=effective;d->paint_region=update;
        for(j=target+1;j<n;j++)dc_clip_drop(dc_saved[i][j].clip);
    }
#else
    *d=dc_saved[i][target];
#endif
    if(d->owned)d->paint=paint;
    dc_saved_count[i]=target;
#ifdef W16_LAZY_UI
    if(!target){free(dc_saved[i]);dc_saved[i]=0;}
#endif
    GS(d)->known=0; /* force the next draw to reapply restored server state */
    return 1;
}
u32 g_GetROP2(u16 ss,u16 ap)
{
    struct dc*d=dc_get(AW(0));return d?d->rop2:bitmap_rop2(AW(0),0);
}

/* ---------------------------------------------------------------- objects */
static u16 obj_new(u8 type, u32 color, u16 style, u16 width)
{
    int i;
    for (i = 0; i < MAXOBJ && objs[i].used; i++)
        ;
    if (i == MAXOBJ) {
        wlog("w16: GDI object table full (%d)\n", MAXOBJ);
        return 0;
    }
    objs[i].used = 1; objs[i].type = type; objs[i].color = color & 0xFFFFFFul;
    objs[i].style = style; objs[i].width = width; objs[i].null = type == OBJ_PEN && style == PS_NULL;
    return HOBJ_BASE + 2 * i;
}

/* GetStockObject(fnObject) */
u32 g_GetStockObject(u16 ss, u16 ap)
{
    u16 i = AW(0);
    if (i >= NSTOCK || !stock[i].used)
        return 0;
    return HSTOCK + 2 * i;
}

/* CreateSolidBrush(crColor) */
u32 g_CreateSolidBrush(u16 ss, u16 ap) { return obj_new(OBJ_BRUSH, AL(0), 0, 0); }

/* CreatePen(fnPenStyle, nWidth, crColor) */
u32 g_CreatePen(u16 ss, u16 ap)
{
    u16 style = AW(6), width = AW(4);
    if (style != 0 && style != PS_NULL)
        vlog("w16: CreatePen style %u drawn as a solid line\n", style);
    return obj_new(OBJ_PEN, AL(0), style, width);
}

/* Validate ownership transfer, or release an unselected clipboard object. */
int gdi_clipboard(u16 h,u16 format,int release)
{
    int i;
    if(format==2)return bitmap_clipboard(h,release);
    if(format!=9||h==HSTOCK+2*15||!palette_valid(h)||
       saved_object(h)||bitmap_object_used(h))return 0;
    for(i=0;i<MAXDC;i++)if(dcs[i].used&&dcs[i].palette==h)return 0;
    if(release)palette_delete(h);
    return 1;
}

/* DeleteObject(hObject) */
u32 g_DeleteObject(u16 ss, u16 ap)
{
    u16 h = AW(0), i;
    struct gobj *o = obj_get(h);
    if(clipboard_owns_gdi(h))return 0;
#if W16_RM_CLIP
    {int r=win_region_delete(h);if(r>=0)return r;}
#endif
    {int r=bitmap_delete(h);if(r>=0)return r;}
    if(palette_valid(h)){
        if(h==HSTOCK+2*15)return 1;
        if(saved_object(h)||bitmap_object_used(h))return 0;
        for(i=0;i<MAXDC;i++)if(dcs[i].used&&dcs[i].palette==h)return 0;
        return palette_delete(h);
    }
    if (!o)
        return 0;
    if (h < HOBJ_BASE)
        return 1;                       /* stock objects are never deleted */
    if(saved_object(h)||bitmap_object_used(h))return 0;
    for (i = 0; i < MAXDC; i++)
        if (dcs[i].used && (dcs[i].pen == h || dcs[i].brush == h || dcs[i].font == h)) {
            vlog("w16: DeleteObject %04x refused: still selected\n", h);
            return 0;
        }
    if(o->type==OBJ_BRUSH&&o->style==BS_PATTERN)bmps[o->width].used=0;
    o->used = 0;
    return 1;
}

/* SelectObject(hdc, hObject) */
u32 g_SelectObject(u16 ss, u16 ap)
{
    u16 h = AW(0), prev;
    struct dc *d = dc_get(AW(2));
    struct gobj *o = obj_get(h);
#if W16_RM_CLIP
    if(h){int k=win_region_select(d,h);if(k>=0)return (u16)k;}
#endif
    if (!d) return o?bitmap_object(AW(2),o->type,h):bitmap_select(AW(2),h);
    if (!o) return 0;
    switch (o->type) {
    case OBJ_PEN:   prev = d->pen;   d->pen = h;   return prev;
    case OBJ_BRUSH: prev = d->brush; d->brush = h; return prev;
    case OBJ_FONT:  prev = d->font;  d->font = h;  return prev;
    }
    return 0;
}

/* SetTextColor(hdc, crColor) / SetBkColor(hdc, crColor) / SetBkMode(hdc, iBkMode) */
u32 g_SetTextColor(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(4));
    u32 prev;
    if (!d) return bitmap_setcolor(AW(4),AL(0),0);
    prev = d->textcolor; d->textcolor = AL(0) & 0xFFFFFFul;
    return prev;
}

u32 g_GetBkColor(u16 ss,u16 ap)
{
    struct dc *d=dc_get(AW(0));
    return d?d->bkcolor:bitmap_getcolor(AW(0),1);
}

u32 g_GetTextColor(u16 ss, u16 ap)
{
    struct dc *d=dc_get(AW(0));
    return d?d->textcolor:bitmap_getcolor(AW(0),0);
}

u32 g_SetBkColor(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(4));
    u32 prev;
    if (!d) return bitmap_setcolor(AW(4),AL(0),1);
    prev = d->bkcolor; d->bkcolor = AL(0) & 0xFFFFFFul;
    return prev;
}

u32 g_SetBkMode(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(2));
    u16 prev;
    if (!d) return bitmap_textmode(AW(2),AW(0),0);
    prev = d->bkmode; d->bkmode = AW(0);
    return prev;
}

/* ---------------------------------------------------------------- drawing */
static int pen_of(struct dc *d, GR_COLOR *c)
{
    struct gobj *o = obj_get(d->pen);
    if (!o || o->null)
        return 0;
    *c = rgb_to_gr(o->color);
    return 1;
}

static int brush_of(struct dc *d, GR_COLOR *c)
{
    struct gobj *o = obj_get(d->brush);
    if (!o || o->null)
        return 0;
    *c = rgb_to_gr(o->color);
    return 1;
}

static int brush_pat(struct dc *d)
{
    struct gobj *o = obj_get(d->brush);
    return o && o->type == OBJ_BRUSH && o->style == BS_PATTERN && bmps[o->width].used ? o->width : -1;
}

/* Sample a validated solid or snapshotted pattern brush in device coordinates.
 * Monochrome pattern bits use the destination DC text/background colours. */
int gdi_pattern_color(struct dc*d,int x,int y,u32*color)
{
 struct gobj*o=obj_get(d->brush);int i,bit;
 if(!o||o->type!=OBJ_BRUSH||o->null)return 0;
 if(!o->style){*color=o->color;return 1;}
 if(o->style!=BS_PATTERN||(i=o->width)>=MAXBMP||!bmps[i].used)return 0;
 x=((long)x-d->brushx)%bmps[i].w;if(x<0)x+=bmps[i].w;
 y=((long)y-d->brushy)%bmps[i].h;if(y<0)y+=bmps[i].h;
 bit=(bmps[i].rows[y]>>(15-x))&1;
 *color=bmps[i].mono?(bit?d->bkcolor:d->textcolor):bmps[i].colors[bit];
 return 1;
}

/* Monochrome pattern phase is relative to the DC brush origin. Scratch holds
 * bounded rows; each packet leaves room for the Nano-X request header. */
static int pat_fill(struct dc *d, int x, int y, int w, int h, int bi, int xnor)
{
    GR_BITMAP *buf = (GR_BITMAP *)w16_scratch;      /* at most1280 bytes */
    int wpr, batch, r, k, y0, bw = bmps[bi].w, bh = bmps[bi].h, same = 16 % bw == 0;
    if (w <= 0 || h <= 0)return 1;
    if (w>640||h>480||(long)x+w-1>32767L||(long)y+h-1>32767L)return 0;
    wpr = (w + 15) / 16;
    /* ELKS Nano-X accepts 512-byte requests, including the 16-byte header.
     * Its legacy GrBitmap splitter only checks payload size. Keep 32 bytes
     * spare here so neither exact-512 payloads nor full-width rows kill it. */
    batch = 480 / (2 * wpr);
    if (batch > 16) batch = 16;
    if (xnor) {
        GR_PIXELVAL one=255,zero=255,base;
        /* For indexed pixels, PDxn = D XOR (~P & mask). XOR the zero-bit
         * brush colour over the rectangle, then the difference at set bits.
         * Transparent bitmap XOR avoids double-setting the background. */
        GrFindColor(rgb_to_gr(bmps[bi].mono?d->bkcolor:bmps[bi].colors[1]),&one);
        GrFindColor(rgb_to_gr(bmps[bi].mono?d->textcolor:bmps[bi].colors[0]),&zero);
        if(!invert_mask||invert_mask>15||one>invert_mask||zero>invert_mask)return 0;
        base=invert_mask^zero;
        if(base){gs_xor_pixel(GS(d),base);GrFillRect(d->wid,d->gc,x,y,w,h);}
        if(one==zero)return 1;
        gs_xor_pixel(GS(d),one^zero);gs_usebg(GS(d),0);
    } else {
        gs_mode(GS(d), GR_MODE_COPY);
        gs_fg(GS(d), rgb_to_gr(bmps[bi].mono?d->bkcolor:bmps[bi].colors[1]));
        gs_bg(GS(d), rgb_to_gr(bmps[bi].mono?d->textcolor:bmps[bi].colors[0]));
        gs_usebg(GS(d), 1);
    }
    for (y0 = 0; y0 < h; y0 += batch) {
        int rows = h - y0 > batch ? batch : h - y0;
        for (r = 0; r < rows; r++) {
            u16 pr = bmps[bi].rows[(((long)y + y0 + r - d->brushy) % bh + bh) % bh], word = 0;
            for (k = 0; k < wpr; k++) {
                int px;
                if (!k || !same) {
                    word = 0;
                    for (px = 0; px < 16; px++)
                        if (pr & (0x8000u >> ((((long)x + 16 * k + px - d->brushx) % bw + bw) % bw)))
                            word |= (u16)(0x8000u >> px);
                }
                buf[r * wpr + k] = word;
            }
        }
        GrBitmap(d->wid, d->gc, x, y + y0, w, rows, buf);
    }
    return 1;
}

/* Set the GC for pen or brush output in colour c under the DC's binary raster op (SetROP2).
 * Returns 0 when the op leaves the screen alone, 2 when it combines with the screen (XOR-like). */
static int set_rop(struct dc *d, GR_COLOR c)
{
    int mode = GR_MODE_COPY, r = 1;
    switch (d->rop2) {
    case R2_BLACK:       c = GR_RGB(0, 0, 0); break;
    case R2_WHITE:       c = GR_RGB(255, 255, 255); break;
    case R2_NOTCOPYPEN:  mode = GR_MODE_COPYINVERTED; break;
    case R2_NOT:         gs_invert(GS(d)); return 2;
    case R2_XORPEN:      mode = GR_MODE_XOR; r = 2; break;
    case R2_NOTXORPEN:   mode = GR_MODE_EQUIV; r = 2; break;
    case R2_MERGEPEN:    mode = GR_MODE_OR; break;
    case R2_MASKPEN:     mode = GR_MODE_AND; break;
    case R2_NOTMERGEPEN: mode = GR_MODE_NOR; break;
    case R2_NOTMASKPEN:  mode = GR_MODE_NAND; break;
    case R2_MERGEPENNOT: mode = GR_MODE_ORREVERSE; break;
    case R2_MASKPENNOT:  mode = GR_MODE_ANDREVERSE; break;
    case R2_MERGENOTPEN: mode = GR_MODE_ORINVERTED; break;
    case R2_MASKNOTPEN:  mode = GR_MODE_ANDINVERTED; break;
    case R2_NOP:         return 0;
    }
    gs_mode(GS(d), mode);
    gs_fg(GS(d), c);
    return r;
}

/* SetROP2(hdc, nDrawMode) */
u32 g_SetROP2(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(2));
    u16 prev, r = AW(0);
    if (!d)
        return bitmap_rop2(AW(2),r);
    prev = d->rop2;
    if (r >= 1 && r <= 16)
        d->rop2 = (u8)r;
    return prev;
}

/* ALTERNATE is the only supported polygon fill mode. Querying the memory
 * DC's ROP with mode zero validates its handle without changing any state. */
u32 g_SetPolyFillMode(u16 ss,u16 ap)
{
 if(ap>0xfffcu||AW(0)!=1)return 0;
 return dc_get(AW(2))||bitmap_rop2(AW(2),0)?1:0;
}

struct polygon_screen { struct dc *d; GR_COLOR pen,brush; };
static void polygon_screen_span(void *ctx,int x,int y,int width,int kind)
{
 struct polygon_screen *s=ctx;
 if(set_rop(s->d,kind==2?s->pen:s->brush))
  GrFillRect(s->d->wid,s->d->gc,x,y,width,1);
}
/* ExtFloodFill(hdc,x,y,color,type): solid brush, surface or boundary fill. */
u32 g_ExtFloodFill(u16 ss,u16 ap)
{
 struct dc*d;struct gobj*brush;struct polygon_screen out;u16 h;int x,y;
 if(ap>0xfff4u)return 0;
 h=AW(10);x=(i16)AW(8);y=(i16)AW(6);d=dc_get(h);
 brush=obj_get(d?d->brush:bitmap_object(h,OBJ_BRUSH,0));
 if(!brush||(!brush->null&&brush->style))return 0;
 if(brush->null)return 1;
 if(d&&!gdi_map_point(d,&x,&y))return 0;
 out.d=d;out.brush=rgb_to_gr(brush->color);
 return bitmap_flood(h,d,x,y,AL(2),AW(0),brush->color,polygon_screen_span,&out);
}
/* A zero count selects the three-point rounded-box descriptor. */
static int draw_shape(u16 h,struct poly_point*p,int n)
{
 struct dc*d=dc_get(h);struct gobj *pen,*brush;
 struct polygon_screen out;GR_SCREEN_INFO si;int i,width,height,stroke,arc=n==OVAL_ARC,count=n<0?-n:n;
#if W16_RM_PATTERN_BRUSH >= 4
 int pat=-1;
#endif
 pen=obj_get(d?d->pen:bitmap_object(h,OBJ_PEN,0));
 brush=arc?0:obj_get(d?d->brush:bitmap_object(h,OBJ_BRUSH,0));
#if W16_RM_PATTERN_BRUSH >= 4
 if(!pen||(!arc&&!brush))return 0;
 if(!arc&&n>=0&&!brush->null&&brush->style){
  if(d||!n||brush->style!=BS_PATTERN||brush->width>=MAXBMP||!bmps[brush->width].used)return 0;
  pat=brush->width;
 }
#else
 if(!pen||(!arc&&(!brush||(n>=0&&!brush->null&&brush->style))))return 0;
#endif
 stroke=pen->null?0:pen->width?pen->width:1;
 /* PS_INSIDEFRAME is identical to PS_SOLID at cosmetic widths.
  * Polygons/polylines have no bounding-rectangle inset rule. */
 if(arc&&stroke>1)return 0;
 if(stroke&&(n?((pen->style!=0&&pen->style!=6)||stroke>32):
     ((pen->style!=0&&pen->style!=6)||(stroke>1&&pen->style!=6)||stroke>640)))return 0;
 /* Thick logical widths are supported in MM_TEXT only, never silently scaled. */
 if(stroke>1&&d&&d->mapmode!=1)return 0;
#if W16_RM_PATTERN_BRUSH >= 4
 if(pat>=0){
  struct polygon_brush fill;
  fill.rows=bmps[pat].rows;fill.w=bmps[pat].w;fill.h=bmps[pat].h;
  fill.colors[0]=bmps[pat].mono?bitmap_getcolor(h,0):bmps[pat].colors[0];
  fill.colors[1]=bmps[pat].mono?bitmap_getcolor(h,1):bmps[pat].colors[1];
  return bitmap_pattern_polygon(h,p,n,pen->color,stroke,&fill);
 }
#endif
 if(!d)return bitmap_polygon(h,p,n,pen->color,stroke,arc?0:brush->color,arc||brush->null);
 if(n&&!arc){for(i=0;i<count;i++)if(!gdi_map_point(d,&p[i].x,&p[i].y))return 0;}
 else{
  /* Corner diameters currently use MM_TEXT units. Ellipse uses the full box. */
  if(!arc&&p[2].x!=32767&&d->mapmode!=1)return 0;
  if(!gdi_map_rect(d,&p[0].x,&p[0].y,&p[1].x,&p[1].y))return 0;
  if(arc)for(i=2;i<4;i++)if(!gdi_map_point(d,&p[i].x,&p[i].y))return 0;
 }
 if(d->w){width=d->w->cw;height=d->w->ch;}
 else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);width=si.cols;height=si.rows;}
 out.d=d;out.pen=rgb_to_gr(pen->color);
 if(arc)return arc_raster(p,width,height,stroke,polygon_screen_span,&out);
 out.brush=rgb_to_gr(brush->color);
 return n?polygon_raster(p,n,width,height,stroke,!brush->null,polygon_screen_span,&out):
          oval_raster(p,width,height,stroke,!brush->null,polygon_screen_span,&out);
}
/* Polygon(hdc, far POINT[], count). Does not change the current position. */
static u32 polygon_api(u16 ss,u16 ap,int closed)
{
 u16 n,off,seg;int i,result;struct poly_point *p;
 if(ap>0xfff8u)return 0;
 n=AW(0);off=AW(2);seg=AW(4);
 if(n<2||n>128||(!seg&&!off)||(u32)off+4UL*n>65536UL||
    ((u32)seg<<4)+off+4UL*n>0x100000UL)return 0;
 p=malloc(n*sizeof(*p));if(!p)return 0;
 for(i=0;i<n;i++){
  p[i].x=(i16)rd16(seg,off+4*i);p[i].y=(i16)rd16(seg,off+4*i+2);
 }
 result=draw_shape(AW(6),p,closed?(int)n:-(int)n);free(p);return result;
}

u32 g_Polygon(u16 ss,u16 ap){return polygon_api(ss,ap,1);}
u32 g_Polyline(u16 ss,u16 ap){return polygon_api(ss,ap,0);}

/* Rectangle(hdc, left, top, right, bottom): right/bottom exclusive */
u32 g_Rectangle(u16 ss, u16 ap)
{
    int b = (i16)AW(0), r = (i16)AW(2), t = (i16)AW(4), l = (i16)AW(6);
    struct dc *d = dc_get(AW(8));
    GR_COLOR pc, bc;
    int pen, bi;
    if(!d){
        struct gobj*p=obj_get(bitmap_object(AW(8),OBJ_PEN,0)),*br=obj_get(bitmap_object(AW(8),OBJ_BRUSH,0));
        if(!p||!br)return 0;
        return bitmap_rectangle(AW(8),l,t,r,b,p->color,p->style,p->width,p->null,br->color,br->style,br->null);
    }
    if (!d || !gdi_map_rect(d,&l,&t,&r,&b) || r <= l || b <= t)
        return 0;
    pen = pen_of(d, &pc);
    if ((bi = brush_pat(d)) >= 0) {             /* pattern brush inside the outline */
        if(!pat_fill(d, l + pen, t + pen, r - l - 2 * pen, b - t - 2 * pen, bi, 0))return 0;
        if (pen && set_rop(d, pc))
            GrRect(d->wid, d->gc, l, t, r - l, b - t);
        return 1;
    }
    if (pen && d->rop2 == R2_COPYPEN && brush_of(d, &bc) && bc == pc && !nocache) {
        set_rop(d, bc);                         /* outline and inside alike: one request */
        GrFillRect(d->wid, d->gc, l, t, r - l, b - t);
        return 1;
    }
    if (brush_of(d, &bc) && set_rop(d, bc)) {
        if (!pen)
            GrFillRect(d->wid, d->gc, l, t, r - l, b - t);
        else if (r - l > 2 && b - t > 2)        /* inside the outline, so XOR modes do not hit it twice */
            GrFillRect(d->wid, d->gc, l + 1, t + 1, r - l - 2, b - t - 2);
    }
    if (pen && set_rop(d, pc))
        GrRect(d->wid, d->gc, l, t, r - l, b - t);
    return 1;
}

/* Solid hairline Ellipse and RoundRect share the same memory/display raster. */
u32 g_Ellipse(u16 ss,u16 ap)
{
 struct poly_point p[3];
 if(ap>0xfff6u)return 0;
 p[0].x=(i16)AW(6);p[0].y=(i16)AW(4);p[1].x=(i16)AW(2);p[1].y=(i16)AW(0);
 p[2].x=p[2].y=32767;
 return draw_shape(AW(8),p,0);
}
/* Arc uses the pen only, and leaves the current point untouched. */
u32 g_Arc(u16 ss,u16 ap)
{
 struct poly_point p[4];int i;
 if(ap>0xffeeu)return 0;
 for(i=0;i<4;i++){
  p[i].x=(i16)AW(14-4*i);
  p[i].y=(i16)AW(12-4*i);
 }
 return draw_shape(AW(16),p,OVAL_ARC);
}
u32 g_RoundRect(u16 ss,u16 ap)
{
 struct poly_point p[3];
 if(ap>0xfff2u)return 0;
 p[0].x=(i16)AW(10);p[0].y=(i16)AW(8);p[1].x=(i16)AW(6);p[1].y=(i16)AW(4);
 p[2].x=(i16)AW(2);p[2].y=(i16)AW(0);
 return draw_shape(AW(12),p,0);
}

/* MoveTo(hdc, x, y): returns the previous position, y in the high word */
u32 g_MoveTo(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(4));
    u32 prev;
    if (!d)
        return bitmap_moveto(AW(4),(i16)AW(2),(i16)AW(0));
    prev = ((u32)(u16)d->cury << 16) | (u16)d->curx;
    d->curx = (i16)AW(2); d->cury = (i16)AW(0);
    return prev;
}

/* LineTo(hdc, x, y). Windows draws from the current position up to but not including (x, y), so a
 * zero-length line draws nothing and joined segments never touch their shared corner twice. The
 * patched Nano-X server leaves the end point out itself (GR_MODE_EXCLUDEENDPOINT, probed at
 * start); with a stock server the end point is drawn, and in the modes that combine with the
 * screen it is drawn again to undo it. In plain copy modes on a stock server it stays drawn. */
u32 g_LineTo(u16 ss, u16 ap)
{
    int y=(i16)AW(0),x=(i16)AW(2),tx=x,ty=y,fx,fy,k;
    struct dc*d=dc_get(AW(4));GR_COLOR c;
    if(!d){
        struct gobj*p=obj_get(bitmap_object(AW(4),OBJ_PEN,0));if(!p)return 0;
        return bitmap_lineto(AW(4),x,y,p->color,p->style,p->width,p->null);
    }
    fx=d->curx;fy=d->cury;
    if(!gdi_map_point(d,&fx,&fy)||!gdi_map_point(d,&tx,&ty))return 0;
    if((fx!=tx||fy!=ty)&&pen_of(d,&c)&&(k=set_rop(d,c))!=0){
        GrLine(d->wid,d->gc,fx,fy,tx,ty);
        if(k==2&&!srv_exclend)GrPoint(d->wid,d->gc,tx,ty);
    }
    d->curx=x;d->cury=y;return 1;
}

/* Display InvertRect: map logical corners, then clip signed exclusive
 * device bounds before computing dimensions. Preserve the existing wide
 * identity rectangle clipping rather than narrowing its full width. */
u32 u_InvertRect(u16 ss,u16 ap)
{
    struct dc *d; u16 off,seg; int l,t,r,b,width,height;
    GR_SCREEN_INFO si;
    if(ap>0xfffau) return 0;
    off=AW(0);seg=AW(2);d=dc_get(AW(4));
    if(!d || (!seg&&!off) || off>0xfff8u || ((u32)seg<<4)+off>0xffff8UL) return 0;
    if(d->w){width=d->w->cw;height=d->w->ch;}
    else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);width=si.cols;height=si.rows;}
    l=(i16)rd16(seg,off);t=(i16)rd16(seg,off+2);
    r=(i16)rd16(seg,off+4);b=(i16)rd16(seg,off+6);
    if(r<=l||b<=t)return 1;
    if(d->mapmode!=1||d->wx||d->wy||d->vx||d->vy){
        int k;
        if(!gdi_map_point(d,&l,&t)||!gdi_map_point(d,&r,&b))return 0;
        if(l>r){k=l;l=r;r=k;}
        if(t>b){k=t;t=b;b=k;}
    }
    if(l<0)l=0;
    if(t<0)t=0;
    if(r>width)r=width;
    if(b>height)b=height;
    if(r>l&&b>t){
        gs_invert(GS(d));
        GrFillRect(d->wid,d->gc,l,t,r-l,b-t);
    }
    return 1;
}

/* One-pixel transparent mask strips. Preserve checker phase when clipped,
 * and stay within the stock Nano-X request size even on long edges.
 * The display checker tracks brush origin parity, as on Windows 3.0 VGA. */
static void focus_edge(struct dc *d,int x,int y,int end,int limit,int across)
{
    GR_BITMAP *bits=(GR_BITMAP *)w16_scratch;
    int pos=across?x:y,n,i,phase;
    if(pos<0)pos=0;
    if(end>limit)end=limit;
    while(pos<end){
        n=end-pos;if(n>224)n=224;
        phase=(pos^(across?y:x)^d->brushx^d->brushy^1)&1;
        if(across){
            for(i=0;i<(n+15)/16;i++)bits[i]=phase?0x5555U:0xaaaaU;
            GrBitmap(d->wid,d->gc,pos,y,n,1,bits);
        }else{
            for(i=0;i<n;i++)bits[i]=((i^phase)&1)?0:0x8000U;
            GrBitmap(d->wid,d->gc,x,pos,1,n,bits);
        }
        pos+=n;
    }
}

/* Win16 DrawFocusRect is void. It does not use the selected pen/brush,
 * colors or ROP2. The four disjoint strips never invert a corner twice. */
u32 u_DrawFocusRect(u16 ss,u16 ap)
{
    u16 off,seg,h;int l,t,r,b,w,ht;
    struct dc *d;GR_SCREEN_INFO si;
    if(ap>0xfffaU)return 0;
    off=AW(0);seg=AW(2);h=AW(4);
    if((!off&&!seg)||off>0xfff8U||((u32)seg<<4)+off>0xffff8UL)return 0;
    l=(i16)rd16(seg,off);t=(i16)rd16(seg,off+2);
    r=(i16)rd16(seg,off+4);b=(i16)rd16(seg,off+6);
    if(r<=l||b<=t)return 0;
    d=dc_get(h);
    if(!d){bitmap_focus_rect(h,l,t,r,b);return 0;}
    if(d->mapmode!=1||!gdi_map_point(d,&l,&t)||!gdi_map_point(d,&r,&b))return 0;
    if(d->w){w=d->w->cw;ht=d->w->ch;}
    else{GrGetScreenInfo(&si);w=si.cols;ht=si.rows;}
    if(r<=0||b<=0||l>=w||t>=ht)return 0;
    gs_invert(GS(d));gs_usebg(GS(d),0);
    if(t>=0)focus_edge(d,l,t,r,w,1);
    if(b-1!=t&&b<=ht)focus_edge(d,l,b-1,r,w,1);
    if(l>=0)focus_edge(d,l,t+1,b-1,ht,0);
    if(r-1!=l&&r<=w)focus_edge(d,r-1,t+1,b-1,ht,0);
    return 0;
}

/* FillRect(hdc, lpRect, hbr) and FrameRect use the supplied brush,
 * independently of the selected brush and ROP2. Share the established
 * mapped/clipped band painter, including its selected memory DDB path.
 * A frame maps its one-logical-unit bands before clipping. */
static int frame_band(struct dc*d,u16 h,struct gobj*brush,int bi,
                      int l,int t,int r,int b)
{
 GR_SCREEN_INFO si;int width,height;
 if(r<=l||b<=t)return 1;
 if(!d){
  if((long)r-l>32767L||(long)b-t>32767L)return 0;
  return bitmap_patblt(h,l,t,r-l,b-t,0x00f00021UL,
                       brush->color,brush->style,brush->null);
 }
 if(!gdi_map_rect(d,&l,&t,&r,&b))return 0;
 if(d->w){width=d->w->cw;height=d->w->ch;}
 else{GrGetScreenInfo(&si);width=si.cols;height=si.rows;}
 if(l<0)l=0;if(t<0)t=0;if(r>width)r=width;if(b>height)b=height;
 if(r<=l||b<=t)return 1;
 if(bi>=0)return pat_fill(d,l,t,r-l,b-t,bi,0);
 gs_mode(GS(d),GR_MODE_COPY);gs_fg(GS(d),rgb_to_gr(brush->color));
 GrFillRect(d->wid,d->gc,l,t,r-l,b-t);return 1;
}
static u32 brush_rect(u16 ss,u16 ap,int frame)
{
 u16 h,hbr,off,seg;int l,t,r,b,bi=-1;struct dc*d;struct gobj*brush,sys;
 if(ap>0xfff8u)return 0;
 h=AW(6);hbr=AW(0);off=AW(2);seg=AW(4);d=dc_get(h);brush=obj_get(hbr);
 if(!brush&&!frame&&hbr>=1&&hbr<=21){
  /* FillRect accepts COLOR_* + 1, as its previous display path did. */
  sys.type=OBJ_BRUSH;sys.null=sys.style=0;sys.color=sys_color(hbr-1);brush=&sys;
 }
 if((!d&&!bitmap_rop2(h,0))||!brush||brush->type!=OBJ_BRUSH||
    (!seg&&!off)||off>0xfff8u||((u32)seg<<4)+off>0xffff8UL)return 0;
 l=(i16)rd16(seg,off);t=(i16)rd16(seg,off+2);
 r=(i16)rd16(seg,off+4);b=(i16)rd16(seg,off+6);
 if(r<=l||b<=t)return !frame;
 if(brush->null)return 1;
 if(brush->style){
  if(!d||brush->style!=BS_PATTERN||brush->width>=MAXBMP||!bmps[brush->width].used)return 0;
  bi=brush->width;
 }
 if(!frame)return frame_band(d,h,brush,bi,l,t,r,b);
 return frame_band(d,h,brush,bi,l,t,r,t+1)&&
        ((long)b-t==1||frame_band(d,h,brush,bi,l,b-1,r,b))&&
        frame_band(d,h,brush,bi,l,t+1,l+1,b-1)&&
        ((long)r-l==1||frame_band(d,h,brush,bi,r-1,t+1,r,b-1));
}
u32 u_FillRect(u16 ss,u16 ap){return brush_rect(ss,ap,0);}
u32 u_FrameRect(u16 ss,u16 ap){return brush_rect(ss,ap,1);}

/* ---------------------------------------------------------------- bitmaps, pattern brushes, PatBlt */
/* All DDBs, including small monochrome masks, are selectable memory objects. */
u32 g_CreateBitmap(u16 ss,u16 ap)
{
 /* Planes and depth are BYTEs in a Win16 Pascal stack word. Some compilers
  * leave the upper half of those stack words unspecified. */
 return bitmap_create(AW(10),AW(8),(u8)AW(6),(u8)AW(4),AW(2),AW(0));
}

/* Get/SetBitmapBits(hBitmap,LONG count,far bits). */
u32 g_GetBitmapBits(u16 ss,u16 ap){return bitmap_bits(AW(8),AL(4),AW(2),AW(0),0);}
u32 g_SetBitmapBits(u16 ss,u16 ap){return bitmap_bits(AW(8),AL(4),AW(2),AW(0),1);}

/* CreatePatternBrush copies source rows independently of the bitmap lifetime. */
static u16 create_pattern_brush(u16 bitmap)
{
 int i,type;u16 h;
 for(i=0;i<MAXBMP&&bmps[i].used;i++);
 if(i==MAXBMP){
  if(opt_trace)wlog("w16: no free pattern brush snapshot (%u slots)\n",MAXBMP);
  return 0;
 }
 type=bitmap_pattern(bitmap,&bmps[i].w,&bmps[i].h,bmps[i].rows,bmps[i].colors);
 if(!type)return 0;
 bmps[i].mono=type==1;
 h=obj_new(OBJ_BRUSH,0x808080ul,BS_PATTERN,(u16)i);
 if(h)bmps[i].used=1;
 return h;
}

u32 g_CreatePatternBrush(u16 ss,u16 ap)
{ return create_pattern_brush(AW(0)); }

/* Win16 LOGBRUSH is eight packed bytes. Hatch and DIB pattern modes
 * remain unsupported; don't silently replace them with a solid brush. */
u32 g_CreateBrushIndirect(u16 ss,u16 ap)
{
    u16 off,seg,style,h;
    if(ap>0xfffcu)return 0;
    off=AW(0);seg=AW(2);
    if(!(off||seg)||(u32)off+8>0x10000UL||
       ((u32)seg<<4)+off+8>0x100000UL)return 0;
    style=rd16(seg,off);
    if(style==0)return obj_new(OBJ_BRUSH,rd32(seg,off+2),0,0);
    if(style==BS_PATTERN)return create_pattern_brush(rd16(seg,off+6));
    if(style!=1)return 0;
    h=obj_new(OBJ_BRUSH,0,1,0);
    if(h)obj_get(h)->null=1;
    return h;
}

/* Map the two logical corners before clipping the exclusive rectangle.
 * Clipping before narrowing dimensions keeps device brush phase unchanged. */
static int pat_mapped_rect(struct dc*d,int*x,int*y,int*w,int*h)
{
    long right=(long)*x+*w,bottom=(long)*y+*h;
    int r,b,width,height;
    GR_SCREEN_INFO si;
    if(right < -32768L||right>32767L||bottom < -32768L||bottom>32767L)return 0;
    r=(int)right;b=(int)bottom;
    if(!gdi_map_rect(d,x,y,&r,&b))return 0;
    if(d->w){width=d->w->cw;height=d->w->ch;}
    else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);width=si.cols;height=si.rows;}
    if(*x<0)*x=0;if(*y<0)*y=0;if(r>width)r=width;if(b>height)b=height;
    *w=r>*x?r-*x:0;*h=b>*y?b-*y:0;
    return 1;
}

/* PDxn on an indexed screen only; its existing clipping, palette and
 * brush rules apply unchanged. Memory DDBs do not approximate this ROP. */
static int pat_xnor(struct dc *d,int x,int y,int w,int h)
{
    int bi;
    GR_PIXELVAL pixel=255;
    GR_COLOR c;
    if(!invert_mask||invert_mask>15||!pat_mapped_rect(d,&x,&y,&w,&h))return 0;
    if(!w||!h)return 1;
    if((bi=brush_pat(d))>=0)return pat_fill(d,x,y,w,h,bi,1);
    if(!brush_of(d,&c))return 1;
    GrFindColor(c,&pixel);
    if(pixel>invert_mask)return 0;
    pixel^=invert_mask;
    if(pixel){gs_xor_pixel(GS(d),pixel);GrFillRect(d->wid,d->gc,x,y,w,h);}
    return 1;
}

/* PatBlt(hDC, X, Y, nWidth, nHeight, dwRop): fill with the brush, invert, blacken or whiten */
u32 g_PatBlt(u16 ss, u16 ap)
{
    if(ap>0xfff2u)return 0;
    u32 rop = AL(0);
    int h = (i16)AW(4), w = (i16)AW(6), y = (i16)AW(8), x = (i16)AW(10), bi;
    struct dc *d = dc_get(AW(12));
    GR_COLOR c;
    if (!d) {
        struct gobj*o=obj_get(bitmap_object(AW(12),OBJ_BRUSH,0));
        if(!o)return 0;
        return bitmap_patblt(AW(12),x,y,w,h,rop,o->color,o->style,o->null);
    }
    if(rop==0x00a50065UL)return pat_xnor(d,x,y,w,h);
    if(!w||!h)return 1;
    if(d->mapmode!=1||d->wx||d->wy||d->vx||d->vy){
        if(!pat_mapped_rect(d,&x,&y,&w,&h))return 0;
    }else{
        if(w<0){x+=w;w=-w;}
        if(h<0){y+=h;h=-h;}
    }
    if(!w||!h)return 1;
    switch (rop) {
    case 0x00F00021ul:                                      /* PATCOPY */
        if ((bi = brush_pat(d)) >= 0) {
            return pat_fill(d, x, y, w, h, bi, 0);
        }
        if (!brush_of(d, &c))
            return 1;
        gs_mode(GS(d), GR_MODE_COPY); gs_fg(GS(d), c);
        break;
    case 0x005A0049ul:                                      /* PATINVERT: brush XOR screen */
        if (!brush_of(d, &c))
            return 1;
        gs_mode(GS(d), GR_MODE_XOR); gs_fg(GS(d), c);
        break;
    case 0x00550009ul:                                      /* DSTINVERT */
        gs_invert(GS(d));
        break;
    case 0x00000042ul:                                      /* BLACKNESS */
        gs_mode(GS(d), GR_MODE_COPY); gs_fg(GS(d), GR_RGB(0, 0, 0));
        break;
    case 0x00FF0062ul:                                      /* WHITENESS */
        gs_mode(GS(d), GR_MODE_COPY); gs_fg(GS(d), GR_RGB(255, 255, 255));
        break;
    default:
        wlog("w16: PatBlt raster operation %08lx drawn as PATCOPY\n", (unsigned long)rop);
        if (!brush_of(d, &c))
            return 1;
        gs_mode(GS(d), GR_MODE_COPY); gs_fg(GS(d), c);
        break;
    }
    GrFillRect(d->wid, d->gc, x, y, w, h);
    return 1;
}

static int dc_guest_span(u16 seg,u16 off,u16 n)
{
    return (seg||off) && (u32)off+n<=0x10000UL &&
           ((u32)seg<<4)+off+n<=0x100000UL;
}

/* Win16 GetObject for the logical solid/null pens and brushes we own.
 * Pattern snapshots are internal storage, not a returned bitmap handle.
 * Return only complete packed descriptors, preserving the selected object. */
u16 gdi_logobject(u16 h,i16 count,u16 seg,u16 off)
{
    struct gobj *o=obj_get(h);
    u16 words[5];int pen,size;
    if(!o)return 0;
    pen=o->type==OBJ_PEN;
    if(pen?(o->style!=0&&o->style!=PS_NULL):(o->type!=OBJ_BRUSH||o->style>1))return 0;
    size=pen?10:8;
    if(count<size||!seg||!dc_guest_span(seg,off,size))return 0;
    words[0]=o->null?(pen?PS_NULL:1):o->style;
    if(pen) {
        words[1]=o->width;words[2]=0;
        words[3]=(u16)o->color;words[4]=(u16)(o->color>>16);
    } else {
        words[1]=(u16)o->color;words[2]=(u16)(o->color>>16);words[3]=0;
    }
    fcopy_out(seg,off,words,size);
    return size;
}

/* Win3 Calendar queries the system-font extent after ReleaseDC(NULL,...).
 * Retain only this read-only measurement of a once-valid common screen DC,
 * never revive its drawable/selection. dc_create clears the slot on reuse. */
static struct dc *dc_text_measure(u16 hdc)
{
    struct dc *d=dc_get(hdc);u16 i;
    if(d)return d;
    if(hdc<HDC_BASE||(hdc&1))return 0;
    i=(hdc-HDC_BASE)>>1;
    if(i>=MAXDC)return 0;
    d=&dcs[i];
    return !d->used&&d->screen_measure&&d->hdc==hdc&&!d->w&&!d->paint?d:0;
}
/* GetTextExtent(hDC, lpString, nCount): width in low word, height high. */
u32 g_GetTextExtent(u16 ss,u16 ap)
{
    char buf[128];int n,k,i;GR_SIZE w,h,b;long width=0;
    struct text_justify *state,j;
    struct dc *d;u16 hdc,seg,off;
    if(ap>0xfff8u)return 0;
    n=(i16)AW(0);hdc=AW(6);d=dc_text_measure(hdc);
    if((!d&&!bitmap_rop2(hdc,0))||n<=0)return 0;
    seg=AW(4);off=AW(2);
    if(!dc_guest_span(seg,off,(u16)n))return 0;
    state=d?&d->justify:bitmap_justification(hdc);
    j.count=0;if(state)j=*state;
    /* The supported raster font is additive. Keep the bounded buffer but
     * measure the complete validated string; rounding follows the entire
     * line and querying its extent never consumes DC justification state. */
    while(n){
        k=n>(int)sizeof(buf)?(int)sizeof(buf):n;
        fcopy_in(buf,seg,off,(u16)k);gdi_text_size(buf,k,&w,&h,&b);
        width+=w;
        if(j.count)for(i=0;i<k;i++)if(buf[i]==' ')width+=justify_step(&j);
        n-=k;if(n)off+=k;
    }
    if(width<0||width>32767L)return 0;
    return ((u32)(u16)h<<16)|(u16)width;
}

u32 g_UnrealizeObject(u16 ss, u16 ap) { (void)ss; (void)ap; return 1; }   /* pattern realization is computed per draw */

/* ---------------------------------------------------------------- text */
#define TA_UPDATECP   1
#define TA_RIGHT      2
#define TA_CENTER     6
#define TA_BOTTOM     8
#define TA_BASELINE  24
#define ETO_OPAQUE    2
#define ETO_CLIPPED   4

/* Shared screen text drawing after the caller's own preflight. The
 * caller carries justification rounding across bounded long-text chunks. */
static void text_colors(struct dc *d)
{
    gs_fg(GS(d),rgb_to_gr(d->textcolor));
    gs_bg(GS(d),rgb_to_gr(d->bkcolor));
    gs_usebg(GS(d),d->bkmode==OPAQUE);
}
static long text_justified(struct dc *d,long px,int y,char *buf,int n,
                           struct text_justify *j)
{
    long cell;
    int k,i;
    GR_SIZE w,h,b;
    for(k=0;k<n;){
        if(buf[k]==' '){
            cell=(long)gdi_char_width(' ')+justify_step(j);
            if(cell>0&&d->bkmode==OPAQUE&&cell<=32767L){
                gs_fg(GS(d),rgb_to_gr(d->bkcolor));
                GrFillRect(d->wid,d->gc,(int)px,y,(int)cell,fm_h);
                gs_fg(GS(d),rgb_to_gr(d->textcolor));
            }
            px+=cell;++k;
        }else{
            i=k;while(k<n&&buf[k]!=' ')++k;
            gdi_text_size(buf+i,k-i,&w,&h,&b);
            GrText(d->wid,d->gc,(int)px,y,buf+i,k-i,GR_TFASCII|GR_TFTOP);
            px+=w;
        }
    }
    return px;
}

static int text_out(struct dc *d, int x, int y, u16 seg, u16 off, int n, u16 opts, const int *rc)
{
    char buf[128];
    GR_SIZE tw = 0, th = fm_h, tb = fm_asc;
    struct text_justify j=d->justify;long width,px,cell;int k;
    if (n < 0)
        n = 0;
    if (n > (int)sizeof(buf))
        n = sizeof(buf);
    fcopy_in(buf, seg, off, (u16)n);

    if (j.count || (d->textalign & (TA_CENTER | TA_UPDATECP)))
        gdi_text_size(buf,n,&tw,&th,&tb);
    if(j.count){width=(long)tw+justify_extra(buf,n,j);if(width<0||width>32767L)return 0;tw=(GR_SIZE)width;}
    if (d->textalign & TA_UPDATECP) {
        x = d->curx;
        y = d->cury;
    }
    if ((d->textalign & TA_CENTER) == TA_CENTER)
        x -= tw / 2;
    else if (d->textalign & TA_RIGHT)
        x -= tw;
    if ((d->textalign & TA_BASELINE) == TA_BASELINE)
        y -= fm_asc;
    else if (d->textalign & TA_BOTTOM)
        y -= fm_h;
    if(j.count){
        struct text_justify check=j;px=x;
        for(k=0;k<n;k++){
            cell=gdi_char_width((u8)buf[k]);if(buf[k]==' ')cell+=justify_step(&check);
            if(px< -32768L||px>32767L||px+cell< -32768L||px+cell>32767L)return 0;
            px+=cell;
        }
    }
    gs_mode(GS(d), GR_MODE_COPY);
    if (rc && (opts & ETO_OPAQUE) && rc[2] > rc[0] && rc[3] > rc[1]) {
        gs_fg(GS(d), rgb_to_gr(d->bkcolor));
        GrFillRect(d->wid, d->gc, rc[0], rc[1], rc[2] - rc[0], rc[3] - rc[1]);
    }
    if (!n)
        return 1;
    text_colors(d);
    if(!j.count)GrText(d->wid,d->gc,x,y,buf,n,GR_TFASCII|GR_TFTOP);
    else {
        text_justified(d,x,y,buf,n,&j);
        d->justify=j;
    }
    if (d->textalign & TA_UPDATECP)
        d->curx = (d->textalign & TA_RIGHT) ? d->curx - tw : d->curx + tw;
    return 1;
}

/* Long screen TextOut in the existing normal MM_TEXT coordinate space.
 * Validate the complete line and coordinate extrema before any drawing.
 * Keep all raster requests bounded and preserve line-wide justification. */
static int text_out_long(struct dc *d,int x,int y,u16 seg,u16 off,int n)
{
    char buf[128];
    struct text_justify j=d->justify;
    long width=0,lo=0,hi=0,px,py,next,cell;
    u16 at=off;int left=n,k,i;
    GR_SIZE w,h,b;
    if(d->mapmode!=1||d->wx||d->wy||d->vx||d->vy||!dc_guest_span(seg,off,(u16)n))return 0;
    while(left){
        k=left>(int)sizeof(buf)?(int)sizeof(buf):left;
        fcopy_in(buf,seg,at,k);
        if(j.count){
            for(i=0;i<k;i++){
                cell=gdi_char_width((u8)buf[i]);if(buf[i]==' ')cell+=justify_step(&j);
                width+=cell;if(width<lo)lo=width;if(width>hi)hi=width;
            }
        }else{gdi_text_size(buf,k,&w,&h,&b);if(w<0)return 0;width+=w;hi=width;}
        left-=k;if(left)at+=k;
    }
    if(width<0||width>32767L)return 0;
    if(d->textalign&TA_UPDATECP){x=d->curx;y=d->cury;}
    px=x;py=y;next=d->curx;
    if((d->textalign&TA_CENTER)==TA_CENTER)px-=width/2;
    else if(d->textalign&TA_RIGHT)px-=width;
    if((d->textalign&TA_BASELINE)==TA_BASELINE)py-=fm_asc;
    else if(d->textalign&TA_BOTTOM)py-=fm_h;
    if(d->textalign&TA_UPDATECP)next+=(d->textalign&TA_RIGHT)?-width:width;
    if(px+lo< -32768L||px+hi>32767L||py< -32768L||py+fm_h-1>32767L||
       next< -32768L||next>32767L)return 0;
    gs_mode(GS(d),GR_MODE_COPY);text_colors(d);
    j=d->justify;left=n;at=off;
    while(left){
        k=left>(int)sizeof(buf)?(int)sizeof(buf):left;
        fcopy_in(buf,seg,at,k);
        if(!j.count){
            GrText(d->wid,d->gc,(int)px,(int)py,buf,k,GR_TFASCII|GR_TFTOP);
            gdi_text_size(buf,k,&w,&h,&b);px+=w;
        }else px=text_justified(d,px,(int)py,buf,k,&j);
        left-=k;if(left)at+=k;
    }
    if(j.count)d->justify=j;
    if(d->textalign&TA_UPDATECP)d->curx=(int)next;
    return 1;
}

/* TextOut(hdc, x, y, lpString, nCount) */
u32 g_TextOut(u16 ss, u16 ap)
{
    struct dc *d;
    if(ap>0xfff4u)return 0;
    d=dc_get(AW(10));
    if (!d) return bitmap_text(AW(10),(i16)AW(8),(i16)AW(6),AW(4),AW(2),(i16)AW(0),0,0);
    if ((i16)AW(0) < 0) return 0;
    if ((i16)AW(0) > 128) return text_out_long(d,(i16)AW(8),(i16)AW(6),AW(4),AW(2),(i16)AW(0));
    return text_out(d, (i16)AW(8), (i16)AW(6), AW(4), AW(2), (i16)AW(0), 0, 0);
}

/* ExtTextOut: the legacy display path ignores spacing (lpDx);
 * the owned-memory path explicitly requires default advances. */
u32 g_ExtTextOut(u16 ss, u16 ap)
{
    u16 n = AW(4), so = AW(6), sg = AW(8), ro = AW(10), rs = AW(12), opts = AW(14);
    struct dc *d = dc_get(AW(20));
    int rc[4];
    static u8 warned;
    if (!d) {
        const int *rect=0;
        /* Ordinary owned-memory raster text only, with the existing
         * system font, default advances and rectangular clipping.
         * Validate every new argument before an opaque fill can write. */
        if(ap>0xffeau||(opts&~(ETO_OPAQUE|ETO_CLIPPED))||!bitmap_rop2(AW(20),0))return 0;
        if(n&&(n>128||AW(0)||AW(2)||!dc_guest_span(sg,so,n)))return 0;
        if(!n&&opts==ETO_CLIPPED)return 0; /* existing empty-glyph scope */
        if(opts&&(rs||ro)){
            if(!dc_guest_span(rs,ro,8))return 0;
            rc[0]=(i16)rd16(rs,ro);rc[1]=(i16)rd16(rs,ro+2);
            rc[2]=(i16)rd16(rs,ro+4);rc[3]=(i16)rd16(rs,ro+6);rect=rc;
        }
        if(!n)return !rect||!(opts&ETO_OPAQUE)?1:
            bitmap_opaque_rect(AW(20),rc[0],rc[1],rc[2],rc[3]);
        if((opts&ETO_CLIPPED)&&!rect)return 0;
        return bitmap_text(AW(20),(i16)AW(18),(i16)AW(16),
                           sg,so,n,opts,rect);
    }
    if (rs || ro) {
        rc[0] = (i16)rd16(rs, ro); rc[1] = (i16)rd16(rs, ro + 2);
        rc[2] = (i16)rd16(rs, ro + 4); rc[3] = (i16)rd16(rs, ro + 6);
    }
    if ((opts & ETO_CLIPPED) && !warned) {
        warned = 1;
        vlog("w16: ExtTextOut: ETO_CLIPPED is drawn unclipped\n");
    }
    return text_out(d, (i16)AW(18), (i16)AW(16), sg, so, (i16)n, opts, (rs || ro) ? rc : 0);
}

/* Win3.0 MulDiv: signed WORD inputs, wide product, nearest integer
 * (ties away from zero). Match the actual original rather than the later
 * Win32 -1 error convention. Overflow/divisor zero saturates by sign;
 * original DX is 1 on success, 0 on that error. The legacy minimum-short
 * divisor has one extra unit of magnitude after normal rounding. */
u32 g_MulDiv(u16 ss,u16 ap)
{
    i16 a,b,c;
    u32 ma,mb,den,q;
    u16 negative;
    if(ap>0xfffau)return 0x7fff;
    a=(i16)AW(4);b=(i16)AW(2);c=(i16)AW(0);
    negative=(a<0)^(b<0)^(c<0);
    ma=a<0?(u32)(-(i32)a):(u32)a;
    mb=b<0?(u32)(-(i32)b):(u32)b;
    den=c<0?(u32)(-(i32)c):(u32)c;
    if(!den)return negative?0x8000u:0x7fffu;
    q=(ma*mb+den/2)/den;
    if(c==(-32767-1))q++; /* observed legacy signed-minimum divisor quirk */
    if(q>32767UL)return negative?0x8000u:0x7fffu;
    return 0x00010000UL|(u16)(negative?-(i16)q:(i16)q);
}

/* SetTextAlign(hdc, wFlags) */
u32 g_SetTextAlign(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(2));
    u16 prev;
    if (!d)
        return bitmap_textmode(AW(2),AW(0),1);
    prev = d->textalign;
    d->textalign = AW(0);
    return prev;
}

/* Win3.0 UINT GetTextAlign(hdc): query the current flags only; do not
 * change the current point or resurrect a released measurement DC. */
u32 g_GetTextAlign(u16 ss,u16 ap)
{
    struct dc *d;
    if(ap>0xfffeu)return 0;
    d=dc_get(AW(0));
    return d?d->textalign:bitmap_get_textalign(AW(0));
}

/* EnumFonts(hdc,face,callback,lParam): only the actual system raster font. */
u32 g_EnumFonts(u16 ss,u16 ap)
{
    if(!dc_get(AW(12))) return 0;
    return enum_system_font(AW(8),AW(10),AW(4),AW(6),AL(0),fm_h,fm_asc,fm_avg,fm_max);
}

/* GetTextMetrics(hdc, lpMetrics): the Nano-X system font, whatever font is selected */
u32 g_GetTextMetrics(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2);
    struct dc *d = dc_get(AW(4));
    if (!d && !bitmap_rop2(AW(4),0))
        return 0;
    fzero(seg, off, 31);
    wr16(seg, off + 0, fm_h);                   /* tmHeight */
    wr16(seg, off + 2, fm_asc);                 /* tmAscent */
    wr16(seg, off + 4, fm_h - fm_asc);          /* tmDescent */
    wr16(seg, off + 6, 0);                      /* tmInternalLeading */
    wr16(seg, off + 8, 0);                      /* tmExternalLeading */
    wr16(seg, off + 10, fm_avg);                /* tmAveCharWidth */
    wr16(seg, off + 12, fm_max);                /* tmMaxCharWidth */
    wr16(seg, off + 14, 400);                   /* tmWeight */
    wr8(seg, off + 19, 0x20);                   /* tmFirstChar */
    wr8(seg, off + 20, 0xFF);                   /* tmLastChar */
    wr8(seg, off + 21, '?');                    /* tmDefaultChar */
    wr8(seg, off + 22, ' ');                    /* tmBreakChar */
    wr8(seg, off + 23, 0x21);                   /* tmPitchAndFamily: variable pitch, FF_SWISS */
    wr16(seg, off + 27, 100);                   /* tmDigitizedAspectX */
    wr16(seg, off + 29, 100);                   /* tmDigitizedAspectY */
    return 1;
}

/* CreateFontIndirect(lpLogFont): recorded; text is drawn with the system font */
u32 g_CreateFontIndirect(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2);
    char face[33];
    i16 h = (i16)rd16(seg, off);
    u16 weight = rd16(seg, off + 8);
    fstrncpy_in(face, seg, off + 18, sizeof(face));
    vlog("w16: CreateFontIndirect \"%s\" height %d weight %u: drawn with the %d-pixel system font\n", face, h,
         weight, fm_h);
    return obj_new(OBJ_FONT, 0, (u16)h, weight);
}

/* CreateFont has 13 WORD attributes followed by a far face name. As with
 * CreateFontIndirect, retain a logical font but draw the system font. */
u32 g_CreateFont(u16 ss,u16 ap)
{
    if(ap>0xffe2u)return 0;
    return obj_new(OBJ_FONT,0,AW(28),AW(20));
}

/* AddFontResource(lpFilename) / RemoveFontResource(lpFilename): font files are not loaded */
u32 g_AddFontResource(u16 ss, u16 ap)
{
    char name[40];
    if (AW(2))
        fstrncpy_in(name, AW(2), AW(0), sizeof(name));
    else
        strcpy(name, "(module handle)");
    wlog("w16: AddFontResource(\"%s\"): font files are not supported; text uses the system font\n", name);
    return 0;
}

u32 g_RemoveFontResource(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }

/* GetNearestColor(hdc, crColor) */
u32 g_GetNearestColor(u16 ss, u16 ap)
{
    u32 c = AL(0) & 0xFFFFFFul, best = 0, bd = 0xFFFFFFFFul;
    int i;
    GR_PALETTE *p=(GR_PALETTE *)w16_scratch;
    memset(p,0,sizeof(*p));GrGetSystemPalette(p);
    if(p->count<1||p->count>16)return 0;
    for (i = 0; i < p->count; i++) {
        u32 actual=(u32)p->palette[i].r|((u32)p->palette[i].g<<8)|((u32)p->palette[i].b<<16);
        long dr = (long)(c & 0xFF) - (long)(actual & 0xFF);
        long dg = (long)((c >> 8) & 0xFF) - (long)((actual >> 8) & 0xFF);
        long db = (long)((c >> 16) & 0xFF) - (long)((actual >> 16) & 0xFF);
        u32 dd = (u32)(dr * dr + dg * dg + db * db);
        if (dd < bd) {
            bd = dd;
            best = actual;
        }
    }
    return best;
}

/* ---------------------------------------------------------------- device contexts for the display */
/* Win3 loads a named driver, not any device as if it were the screen.
 * This runtime has one DISPLAY driver and no printer driver or spooler. */
u32 g_CreateDC(u16 ss,u16 ap)
{
    static const char display[]="DISPLAY";
    u16 off,seg,i;
    if(ap>0xfff0u)return 0;
    off=AW(12);seg=AW(14);
    if(!dc_guest_span(seg,off,sizeof(display)))return 0;
    for(i=0;i<sizeof(display);i++){
        u8 c=rd8(seg,off+i);
        if(c>='a'&&c<='z')c-='a'-'A';
        if(c!=(u8)display[i])return 0;
    }
    return dc_create(0,0);
}

#ifdef GR_MODE_HAVE_PACKED4
/* Private display Escape. Device indices, not RGB or logical palette
 * entries. Preflight the entire far span before sending the first row.
 * Only the server knows which pixels of the window are visible. */
struct packed4 {
    i16 left, top;
    u16 width, rows, pitch;
    u8 sx, sy;
    u16 off, seg;
};
typedef char packed4_size[(sizeof(struct packed4)==16 && W16_SCRATCH>=320)?1:-1];

static int packed4_draw(struct dc *d,u16 seg,u16 off,u16 size)
{
    struct packed4 b;
    int x,y;
    u16 bytes;
    u32 n;
    if(!srv_packed4 || !d->w || d->mapmode!=1 ||
       size!=sizeof(b) || !dc_guest_span(seg,off,size))return 0;
    fcopy_in(&b,seg,off,size);
    if(!b.width || b.width>640 || !b.sx || b.sx>2 || b.width*b.sx>640 ||
       !b.rows || b.rows>480 || !b.sy || b.sy>4 || b.rows*b.sy>480)return 0;
    bytes=(b.width+1)>>1;
    n=(u32)(b.rows-1)*b.pitch+bytes;
    if(b.pitch<bytes || n>65535UL || !dc_guest_span(b.seg,b.off,(u16)n))return 0;
    x=b.left;y=b.top;
    if(!gdi_map_point(d,&x,&y) || (long)y+(b.rows-1)*b.sy>32767L)return 0;
    gs_mode(GS(d),GR_MODE_COPY);
    for(;;){
        fcopy_in(w16_scratch,b.seg,b.off,bytes);
        GrPacked4(d->wid,d->gc,x,y,b.width,b.sx,b.sy,w16_scratch);
        if(!--b.rows)break;
        b.off+=b.pitch;
        y+=b.sy;
    }
    return 1;
}
#endif

/* Escape on the display driver: Win3 supports querying capabilities and
 * reading its color table, not printer operations. A memory DC does not
 * advertise the hardware escapes. Unsupported requests leave output alone. */
u32 g_Escape(u16 ss,u16 ap)
{
    u16 fn,word,ino,ins,outo,outs;
    GR_PALETTE *p=(GR_PALETTE *)w16_scratch;
    GR_SCREEN_INFO si;
    GR_PALENTRY *entry;
    struct dc *d;
    if(ap>0xfff2u || !(d=dc_get(AW(12))))return 0;
    fn=AW(10);
#ifdef GR_MODE_HAVE_PACKED4
    if(fn==W16_PACKED4)return packed4_draw(d,AW(6),AW(4),AW(8));
#endif
    if(fn!=5 && fn!=8)return 0; /* GETCOLORTABLE, QUERYESCSUPPORT */
    ino=AW(4);ins=AW(6);
    if((i16)AW(8)<2 || !dc_guest_span(ins,ino,2))return 0;
    word=rd16(ins,ino);
#ifdef GR_MODE_HAVE_PACKED4
    if(fn==8 && word==W16_PACKED4)return srv_packed4 && d->w && d->mapmode==1;
#endif
    if(fn==8)return word==5 || word==8;
    outo=AW(0);outs=AW(2);
    if(!dc_guest_span(outs,outo,4) || word>=16)return 0;
    memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
    if(si.ncolors<=1 || word>=si.ncolors)return 0;
    memset(p,0,sizeof(*p));GrGetSystemPalette(p);
    if(p->count<1 || word>=p->count)return 0;
    entry=&p->palette[word];
    wr32(outs,outo,(u32)entry->r|((u32)entry->g<<8)|((u32)entry->b<<16));
    return 1;
}

u32 g_DeleteDC(u16 ss, u16 ap)
{
    int r=ic_handle(AW(0),1); if(r>=0)return r;
    r=bitmap_deletedc(AW(0));if(r>=0)return r;
    { struct dc *d=dc_get(AW(0));
      if(!d||d->owned)return 0; /* window owns its private DC */ }
    dc_release(AW(0));
    return 1;
}

/* Pixel dimensions come from the display. Other legacy Tandy caps are unchanged. */
u32 g_GetDeviceCaps(u16 ss, u16 ap)
{
    if(ic_handle(AW(2),0)==0) return 0;
    switch (AW(0)) {
    case 0:  return 0x0300;     /* DRIVERVERSION */
    case 2:  return 1;          /* TECHNOLOGY: DT_RASDISPLAY */
    case 4:  return 240;        /* HORZSIZE, mm */
    case 6:  return 180;        /* VERTSIZE, mm */
    case 8: case 10: {
        GR_SCREEN_INFO si;
        memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
        return AW(0)==8?si.cols:si.rows;
    }
    case 12: case 24: {
        GR_SCREEN_INFO si;memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
        return AW(0)==12?si.bpp:si.ncolors;
    }
    case 14: return 1;          /* PLANES */
    case 16: return 16;         /* NUMBRUSHES */
    case 18: return 16;         /* NUMPENS */
    case 22: return 1;          /* NUMFONTS */
    case 36: return 1;          /* CLIPCAPS: rectangles */
    case 40: return 10;         /* ASPECTX: a pixel is 0.75 mm wide... */
    case 42: return 12;         /* ASPECTY: ...and 0.9 mm high */
    case 44: return 16;         /* ASPECTXY */
    case 88: case 90: {        /* device logical DPI, not physical millimeters */
        GR_SCREEN_INFO si;
        memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
        /* The original Win3 standard VGA 640x480 driver reports 96 DPI
         * in both directions. Retain the legacy Tandy/other-mode values;
         * do not apply VGA layout scaling to 200-line displays. */
        if(si.cols==640 && si.rows==480)return 96;
        return AW(0)==88?34:28;
    }
    }
    return 0;
}

/* ---------------------------------------------------------------- icons */
/* Draw a Windows 3.x DIB icon image (BITMAPINFOHEADER, palette, XOR bits, AND mask; rows bottom-up)
 * of up to 32x32 at 1 or 4 bits per pixel, using (destination AND mask) XOR image.
 * One Nano-X GrBitmap per colour present keeps the request count small. */
static int draw_icon_gc(GR_WINDOW_ID wid,struct gcstate *gc,int x0,int y0,const u8 *d,u16 len)
{
    GR_BITMAP bits[32*2];struct dib_info info;struct dib_memory memory={d,len};
    u32 and_off;u16 c,x,y,words,index;u8 used[16];
    if(!dib_icon_open(&info,dib_read_memory,&memory,len,&and_off) ||
       (long)x0+info.width>32767L || (long)y0+info.height>32767L)return -1;
    words=(info.width+15)/16;memset(used,0,sizeof(used));memset(bits,0,sizeof(bits));
    /* Validate all XOR indices before issuing either compositing pass. */
    for(y=0;y<info.height;y++)for(x=0;x<info.width;x++) {
        const u8 *xr=d+info.pixels+info.stride*(info.height-1-y),*ar=d+and_off+((info.width+31)/32)*4*(info.height-1-y);
        index=info.bpp==4?(xr[x>>1]>>((x&1)?0:4))&15:(xr[x>>3]>>(7-(x&7)))&1;
        if(index>=info.colors)return -1;
        used[index]=1;
        if(!(ar[x>>3]&(0x80>>(x&7))))bits[y*words+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
    }
    /* Clearing exactly the AND-zero pixels implements destination AND mask
     * using the ordinary COPY primitive, without screen-readback support. */
    gs_usebg(gc,0);gs_mode(gc,GR_MODE_COPY);gs_fg(gc,GR_RGB(0,0,0));
    GrBitmap(wid,gc->gc,x0,y0,info.width,info.height,bits);
    gs_mode(gc,GR_MODE_XOR);
    for(c=0;c<info.colors;c++)if(used[c]) {
        memset(bits,0,sizeof(bits));
        for(y=0;y<info.height;y++)for(x=0;x<info.width;x++) {
            const u8 *xr=d+info.pixels+info.stride*(info.height-1-y);
            index=info.bpp==4?(xr[x>>1]>>((x&1)?0:4))&15:(xr[x>>3]>>(7-(x&7)))&1;
            if(index==c)bits[y*words+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
        }
        gs_fg(gc,GR_RGB(info.palette[c].r,info.palette[c].g,info.palette[c].b));
        GrBitmap(wid,gc->gc,x0,y0,info.width,info.height,bits);
    }
    gs_mode(gc,GR_MODE_COPY);return 0;
}
int gdi_draw_icon(GR_WINDOW_ID wid,int x,int y,const u8 *d,u16 len)
{return draw_icon_gc(wid,&gcs[MAXDC],x,y,d,len);}
/* Win16 DrawIcon(HDC,short x,short y,HICON), eight Pascal argument bytes.
 * Clone the display DC's GC to retain its clipping without altering its state. */
u32 u_DrawIcon(u16 ss,u16 ap)
{
 struct dc *d;struct gcstate gc;struct dib_info info;struct dib_memory memory;
 const u8 *image;u8 *snapshot=0;u16 len;u32 mask;int x,y,result=0;
 if(ap>0xfff8u || !(d=dc_get(AW(6))))return 0;
 image=snapshot=image_snapshot(AW(0),&len);
 if(!image)return 0;
 memory.data=image;memory.length=len;
 if(!dib_icon_open(&info,dib_read_memory,&memory,len,&mask) || info.width!=32 || info.height!=32)goto done;
 x=(i16)AW(4);y=(i16)AW(2);if(!gdi_map_point(d,&x,&y))goto done;
 memset(&gc,0,sizeof(gc));gc.gc=GrCopyGC(d->gc);if(!gc.gc)goto done;
 result=draw_icon_gc(d->wid,&gc,x,y,image,len)==0;GrDestroyGC(gc.gc);
done:
 free(snapshot);return result;
}

/* ---------------------------------------------------------------- text extents
 * Every GC here draws with the server's standard font (w16 never sets another), whose text size is the
 * sum of its character widths, with characters outside the font measured as its first one (Nano-X
 * gen_gettextsize). The width table comes once from GrGetFontInfo, so measuring text needs no round
 * trip: the profile showed GrGetGCTextSize at 20-25 ms of server time each, plus the client's wait. */
static struct { u8 ok, fixed, first, last; i16 height, base, maxw; u8 w[256]; } fm;

void gdi_text_size(const char *s, int n, GR_SIZE *pw, GR_SIZE *ph, GR_SIZE *pb)
{
    int x = 0;
    if (servertext) {
        GrGetGCTextSize(gdi_gc, (void *)s, n, GR_TFASCII, pw, ph, pb);
        return;
    }
    if (!fm.ok) {
        /* the font info (about 290 bytes) goes in the shared scratch: the first call is from gdi_init */
        GR_FONT_INFO *f = (GR_FONT_INFO *)w16_scratch;
        int i;
        GrGetFontInfo(0, f);
        fm.ok = 1;
        fm.fixed = f->fixed != 0;
        fm.first = (u8)f->firstchar;
        fm.last = (u8)(f->lastchar > 255 ? 255 : f->lastchar);
        fm.height = (i16)f->height;
        fm.base = (i16)f->baseline;
        fm.maxw = (i16)f->maxwidth;
        for (i = 0; i < 256; i++)
            fm.w[i] = f->widths[i];
        if (opt_verbose) {              /* the log shows the table agrees with the server's own measure */
            static const char sample[] = "About Clock... Reversi 0123 &Wjy~\x7f\xe9";
            GR_SIZE sw, sh, sb, lw, lh, lb;
            GrGetGCTextSize(gdi_gc, (void *)sample, sizeof(sample) - 1, GR_TFASCII, &sw, &sh, &sb);
            gdi_text_size(sample, sizeof(sample) - 1, &lw, &lh, &lb);
            wlog("w16: text extents from the font's width table: %dx%d base %d, server %dx%d base %d%s\n",
                 lw, lh, lb, sw, sh, sb, lw == sw && lh == sh && lb == sb ? "" : " (MISMATCH)");
        }
    }
    if (fm.fixed)
        x = n * fm.maxw;
    else
        while (n-- > 0) {
            u8 c = (u8)*s++;
            x += fm.w[c < fm.first || c > fm.last ? fm.first : c];
        }
    *pw = x;
    *ph = fm.height;
    *pb = fm.base;
}

/* ---------------------------------------------------------------- frame buffer dump (-d) */
int w16_dump_frame(const char *tag)
{
    static unsigned seg;
    char name[64], buf[512];
    unsigned off;
    int fd;
    if (!seg) {
        int k = open("/dev/kmem", O_RDONLY);
        unsigned r = 0;
        if (k >= 0) {           /* the screen driver's test: Tandy 9800h, else expanded PCjr 1800h */
#ifdef MEM_GETTANDY
            if (ioctl(k, MEM_GETTANDY, &r) < 0 || r != 0x9800)
                r = 0;
#endif
            if (!r && (ioctl(k, MEM_GETPCJR, &r) < 0 || r != 0x1800))
                r = 0;
            close(k);
        }
        seg = r ? r : 0xB800;
    }
    sprintf(name, "%s%s.bin", opt_dump, tag);
    fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    for (off = 0; off < 0x8000; off += sizeof(buf)) {
        fcopy_in(buf, seg, off, sizeof(buf));
        write(fd, buf, sizeof(buf));
    }
    close(fd);
    vlog("w16: frame buffer %04x:0000 (32768 bytes) written to %s\n", seg, name);
    if (opt_debugport) {
        char line[80];
        sprintf(line, "@@DUMP %s\n", name);
        e9puts(line);
    }
    return 0;
}

/* SetBrushOrg(HDC,x,y): signed device coordinates, old POINT packed in DWORD. */
u32 g_SetBrushOrg(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(4));u32 old; i16 x=(i16)AW(2),y=(i16)AW(0);
 if(!d)return bitmap_brushorg(AW(4),x,y,&old)?old:0;
 old=(u16)d->brushx|((u32)(u16)d->brushy<<16);
 d->brushx=x;d->brushy=y;return old;
}

/* GetBrushOrg(HDC): current device-coordinate origin, x low / y high.
 * Read only live DC state; never revive a released common DC. */
u32 g_GetBrushOrg(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(0));
 return d?(u16)d->brushx|((u32)(u16)d->brushy<<16):bitmap_get_brushorg(AW(0));
}

/* Display SetPixel maps logical coordinates before checking the existing
 * device bounds/clip and using the actual native palette. Memory pixels
 * retain their own mapping, storage and palette. */
typedef char pixel_palette_fits_scratch[(sizeof(GR_PALETTE)<=W16_SCRATCH)?1:-1];
u32 g_SetPixel(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(8));int x=(i16)AW(6),y=(i16)AW(4);u32 c=AL(0),best=0;
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;GR_SCREEN_INFO si;
 GR_PALENTRY *entries;
 int count;
#ifdef GR_MODE_HAVE_PALETTE16
 GR_PALETTE16 compact;
#endif
 long dr,dg,db,dist,closest=0x7fffffffL;int i,w,h;
 if(!d)return bitmap_setpixel(AW(8),x,y,c);
 if(c&0xff000000UL)return 0xffffffffUL;
 if((d->mapmode!=1||d->wx||d->wy||d->vx||d->vy)&&
    !gdi_map_point(d,&x,&y))return 0xffffffffUL;
 if(x<0||y<0)return 0xffffffffUL;
 if(d->w){w=d->w->cw;h=d->w->ch;}else{memset(&si,0,sizeof(si));GrGetScreenInfo(&si);w=si.cols;h=si.rows;}
 if(x>=w||y>=h)return 0xffffffffUL;
#if W16_RM_CLIP
 if(!dc_clip_point(d,x,y))return 0xffffffffUL;
#endif
#ifdef GR_MODE_HAVE_PALETTE16
 if(srv_palette16){
  GrGetSystemPalette16(&compact);
  count=compact.count;entries=compact.palette;
 }else
#endif
 {
  memset(p,0,sizeof(*p));GrGetSystemPalette(p);
  count=p->count;entries=p->palette;
 }
 if(count<1||count>16)return 0xffffffffUL;
 for(i=0;i<count;i++){
  dr=(long)(c&255)-entries[i].r;dg=(long)((c>>8)&255)-entries[i].g;db=(long)((c>>16)&255)-entries[i].b;
  dist=dr*dr+dg*dg+db*db;if(dist<closest){closest=dist;best=(u32)entries[i].r|((u32)entries[i].g<<8)|((u32)entries[i].b<<16);}
 }
 gs_mode(GS(d),GR_MODE_COPY);gs_fg(GS(d),rgb_to_gr(best));GrPoint(d->wid,d->gc,x,y);return best;
}

/* DrawText supplies explicit top-left coordinates independent of TextAlign. */
void gdi_draw_text(struct dc *d, int x, int y, const char *text, int n)
{
    gs_mode(GS(d), GR_MODE_COPY);
    gs_fg(GS(d), rgb_to_gr(d->textcolor));
    gs_bg(GS(d), rgb_to_gr(d->bkcolor));
    gs_usebg(GS(d), d->bkmode == OPAQUE);
    GrText(d->wid, d->gc, x, y, text, n, GR_TFASCII | GR_TFTOP);
}

void gdi_tab_background(struct dc *d,int x,int y,int width,int height)
{
    if(d->bkmode!=OPAQUE)return;
    gs_mode(GS(d),GR_MODE_COPY);
    gs_fg(GS(d),rgb_to_gr(d->bkcolor));
    GrFillRect(d->wid,d->gc,x,y,width,height);
}

/* Owned memory pixel readback or negotiated visible framebuffer readback. */
u32 g_GetPixel(u16 ss, u16 ap)
{
    struct dc *d = 0;
    static u16 failures;
    u16 why = 1;
    int x=0,y=0;
    GR_GC_INFO gi;
    GR_PIXELVAL pixel = 255;
    GR_PALETTE *p = (GR_PALETTE *)w16_scratch;
    memset(&gi,0,sizeof(gi));
    if (ap > 0xfffa) goto failed;
    x=(i16)AW(2);y=(i16)AW(0);d=dc_get(AW(4));
    if(!d)return bitmap_getpixel(AW(4),x,y);
    why=2;
    /* Like drawing, display readback uses logical coordinates. Apply the
     * existing checked mapping before device bounds and immutable clip. */
    if((d->mapmode!=1||d->wx||d->wy||d->vx||d->vy)&&
       !gdi_map_point(d,&x,&y))goto failed;
    if (x<0 || y<0 || (d->w && (x>=d->w->cw || y>=d->w->ch)))
        goto failed;
#if W16_RM_CLIP
    if(d->paint&&dc_clip_paint_outside(d,x,y))goto failed;
#endif
    memset(&gi,0,sizeof(gi));GrGetGCInfo(d->gc,&gi);
    why=3;
    if (gi.gcid!=d->gc || !(gi.mode & 0x1000)) goto failed;
#if W16_RM_CLIP
    if(gi.region && (!dc_clip_active(d)||!dc_clip_point(d,x,y)))goto failed;
#else
    if(gi.region)goto failed;
#endif
    GrReadArea(d->wid,x,y,1,1,&pixel);
    why=4;
    if (pixel>=16) goto failed;
#ifdef GR_MODE_HAVE_PALETTE16
    if(srv_palette16){
        GR_PALETTE16 compact;
        GrGetSystemPalette16(&compact);
        why=5;
        if(pixel>=compact.count||compact.count<1||compact.count>16)goto failed;
        return (u32)compact.palette[pixel].r | ((u32)compact.palette[pixel].g<<8) |
               ((u32)compact.palette[pixel].b<<16);
    }
#endif
    memset(p,0,sizeof(*p));GrGetSystemPalette(p);
    why=5;
    if (pixel>=p->count || p->count<1 || p->count>16) goto failed;
    return (u32)p->palette[pixel].r | ((u32)p->palette[pixel].g<<8) |
           ((u32)p->palette[pixel].b<<16);
failed:
    if (opt_trace && failures < 32) {
        failures++;
        wlog("w16: GetPixel refused reason=%u xy=%d,%d wid=%u client=%d,%d gc=%u mode=%04x region=%u pixel=%u\n",
             why,x,y,d?(unsigned)d->wid:0,d&&d->w?d->w->cw:-1,d&&d->w?d->w->ch:-1,
             (unsigned)gi.gcid,(unsigned)gi.mode,(unsigned)gi.region,(unsigned)pixel);
    }
    return 0xffffffffUL;
}

/* DC device origin in screen coordinates, including all ancestor clients.
 * Root/display and the separate source-memory DCs have origin(0,0). */
u32 g_GetDCOrg(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(0));int x=0,y=0;
 if(d&&d->w)win_client_origin(d->w,&x,&y);
 return (u16)x|((u32)(u16)y<<16);
}

/* Same bounded visible native DC domain as GetPixel. */
u32 g_PtVisible(u16 ss, u16 ap)
{
    return g_GetPixel(ss, ap) != 0xffffffffUL;
}

/* EnumObjects(hDC, OBJ_PEN/OBJ_BRUSH, callback, callerData). Enumerate the
 * actual physical colors advertised by our indexed display driver. */
u32 g_EnumObjects(u16 ss,u16 ap)
{
    GR_PALETTE *p=(GR_PALETTE *)w16_scratch;
    u32 colors[16]; u16 i,kind,hdc;
    if(ap>0xfff4u) return 0;
    kind=AW(8); hdc=AW(10);
    if((kind!=OBJ_PEN && kind!=OBJ_BRUSH) || !dc_get(hdc)) return 0;
    memset(p,0,sizeof(*p)); GrGetSystemPalette(p);
    if(p->count<1||p->count>16) return 0;
    for(i=0;i<p->count;i++) colors[i]=(u32)p->palette[i].r |
        ((u32)p->palette[i].g<<8) | ((u32)p->palette[i].b<<16);
    return enum_palette_objects(kind,AW(4),AW(6),AL(0),colors,p->count);
}

/* SelectPalette is USER in Win16, although the object belongs to GDI. */
u32 u_SelectPalette(u16 ss,u16 ap)
{
    u16 h=AW(2),dc=AW(4),old;struct dc*d=dc_get(dc);
    if(!palette_valid(h))return 0;
    if(!d)return bitmap_object(dc,5,h);
    old=d->palette;d->palette=h;return old;
}
u32 u_RealizePalette(u16 ss,u16 ap)
{
    /* RC_PALETTE is not advertised for this fixed-color VGA device. No
     * physical palette entries can change. Return zero changed entries. */
    struct dc*d=dc_get(AW(0));
    if(!d&&!bitmap_object(AW(0),5,0))return 0;
    return 0;
}
u32 g_GetNearestPaletteIndex(u16 ss,u16 ap)
{
    GR_PALETTE*p=(GR_PALETTE*)w16_scratch;u32 colors[16];int i,n;
    memset(p,0,sizeof(*p));GrGetSystemPalette(p);n=p->count;if(n>16)n=16;
    for(i=0;i<n;i++)colors[i]=(u32)p->palette[i].r|((u32)p->palette[i].g<<8)|((u32)p->palette[i].b<<16);
    return palette_nearest(AW(4),AL(0),colors,n);
}
