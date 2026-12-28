/* KERNEL, USER and GDI entry points imported by Word for Windows 1.1a that
 * no earlier supported program needed. Built only with W16_SELFLOAD=1. */
#include "wapi.h"
#if W16_SELFLOAD
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- KERNEL memory and code handles ---- */
/* DefineHandleTable(offset): a DGROUP table { count, clear, segment[count] }.
 * KERNEL rewrites an entry when the block it names moves; an entry for a
 * discarded code segment is cleared, so the program asks for it again. */
static u16 handle_table;
u32 k_DefineHandleTable(u16 ss, u16 ap) { handle_table = AW(0); return 1; }
void handle_table_moved(u16 from, u16 to)
{
    u16 n, p;
    if (!handle_table || !w16_mod || !from)
        return;
    p = handle_table + 4;
    for (n = rd16(w16_mod->dgroup, handle_table); n; n--, p += 2)
        if (rd16(w16_mod->dgroup, p) == from)
            wr16(w16_mod->dgroup, p, to);
}

/* GlobalHandle(handle or segment): AX = handle, DX = segment. */
u32 k_GlobalHandle(u16 ss, u16 ap) { return global_handle_of(AW(0)); }
u32 k_GlobalFlags(u16 ss, u16 ap) { return global_flags(AW(0)); }
u32 k_GlobalWire(u16 ss, u16 ap) { u32 p; return global_pointer(AW(0), &p) ? p : 0; }
u32 k_GlobalLRUOldest(u16 ss, u16 ap) { return AW(0); }
/* No swap area exists: report what was asked for as both current and maximum. */
u32 k_SetSwapAreaSize(u16 ss, u16 ap) { u16 n = AW(0); return ((u32)n << 16) | n; }
u32 k_Yield(u16 ss, u16 ap) { (void)ss; (void)ap; return 1; }

/* GetCodeHandle(proc): AX = handle, DX = segment; loads an absent segment.
 * Code segments have no separate handle here, so both are the segment. */
u32 k_GetCodeHandle(u16 ss, u16 ap)
{
    u16 sel = ne_code_segment(w16_mod, AW(2), AW(0));
    return ((u32)sel << 16) | sel;
}

/* ---- SYSTEM ---- */
/* InquireSystem(code, drive): 0 = timer resolution, 1 = drive type (AX 0 if
 * absent, 2 removable, 3 fixed), 2 = single-floppy flag. */
u32 k_GetDriveType(u16, u16);
u32 y_InquireSystem(u16 ss, u16 ap)
{
    switch (AW(2)) {
    case 0: return 54925UL;
    case 1: return k_GetDriveType(ss, ap);
    }
    return 0;
}

/* ---- USER ---- */
u32 u_GetTopWindow(u16 ss, u16 ap) { u16 h = AW(0); return user_window_relative(h ? h : DESKTOP_HWND, 5); }
u32 u_GetNextWindow(u16 ss, u16 ap) { return user_window_relative(AW(2), AW(0)); }

/* Task message hooks are recorded and chained, but no hook is ever invoked:
 * their only Word clients are the CBT tutorial and the Help key filter. */
#define NHOOK 8
static u32 hooks[NHOOK];
u32 u_SetWindowsHook(u16 ss, u16 ap)
{
    u16 k = AW(4) + 1;
    u32 old;
    if (k >= NHOOK) return 0;
    old = hooks[k]; hooks[k] = AL(0);
    return old;
}
u32 u_UnhookWindowsHook(u16 ss, u16 ap)
{
    u16 k = AW(4) + 1;
    if (k >= NHOOK || hooks[k] != AL(0)) return 0;
    hooks[k] = 0;
    return 1;
}
u32 u_DefHookProc(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }
u32 u_CallMsgFilter(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }

/* ---- GDI ---- */
u32 g_CreatePen(u16, u16);
u32 g_CreatePenIndirect(u16 ss, u16 ap)
{
    u16 off = AW(0), seg = AW(2), a;
    u32 r;
    if (!seg || seg_alloc(1, &a)) return 0;
    wr16(a, 6, 0);
    wr32(a, 0, rd32(seg, off + 6));      /* CreatePen(style, width, colour), Pascal order */
    wr16(a, 4, rd16(seg, off + 2));
    wr16(a, 6, rd16(seg, off));
    r = g_CreatePen(a, 0);
    seg_free(a);
    return r;
}
u32 g_GetViewportExt(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(0));
    return d ? (u16)d->vex | ((u32)(u16)d->vey << 16) : 0;
}
u32 g_SetMapperFlags(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }
/* No printer environment is stored. */
u32 g_GetEnvironment(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }

/* A Windows 2.x image is { type, hot x, hot y, width, height, row bytes, colour }
 * and top-down AND then XOR monochrome rows; type 0x0101 is an icon, 0x0103 a
 * cursor. Return the Win3 resource form (a cursor keeps its leading hot spot),
 * sampling a 64-pixel image down to 32. Consumes d; 0 if it is not one. */
u8 *win2_image(u8 *d, u16 *len)
{
    u16 w, h, stride, x, y, step, hot;
    u8 *out = 0, *o;
    if (!d)
        return 0;
    if (*len < 14 || d[1] != 1 || (d[0] != 1 && d[0] != 3))
        goto done;
    w = d[6] | (d[7] << 8); h = d[8] | (d[9] << 8); stride = d[10] | (d[11] << 8);
    if (w != h || (w != 32 && w != 64) || stride != w / 8 || d[12] || d[13] || *len < 14 + 2 * stride * h)
        goto done;
    step = w / 32;
    hot = d[0] == 3 ? 4 : 0;
    out = calloc(1, hot + 48 + 256);
    if (!out)
        goto done;
    if (hot) { out[0] = d[2] / step; out[2] = d[4] / step; }
    o = out + hot;
    o[0] = 40; o[4] = 32; o[8] = 64; o[12] = 1; o[14] = 1;
    o[44] = o[45] = o[46] = 255;
    o += 48;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++) {
            u16 at = stride * (y * step) + x * step / 8, to = 4 * (31 - y) + x / 8;
            u8 bit = 128 >> (x * step & 7), dest = 128 >> (x & 7);
            if (d[14 + at] & bit) o[128 + to] |= dest;
            if (d[14 + stride * h + at] & bit) o[to] |= dest;
        }
    *len = hot + 48 + 256;
done:
    free(d);
    return out;
}

#if W16_SELFLOAD
/* ---- more USER ---- */
u16 W16_CDECL w16_get_ds(void);
#define NATIVE_ARGS(a) w16_get_ds(), (u16)(unsigned)(a)    /* Pascal words, last argument first */

/* WindowFromPoint(POINT): the innermost visible window under a screen point. */
static struct wnd *child_at(u16 parent, int px, int py, int x, int y)
{
    struct wnd *best = 0;
    int i;
    for (i = 0; i < MAXWIN; i++) {
        struct wnd *w = &wins[i];
        if (w->used && w->visible && w->parent == parent && x >= px + w->x && y >= py + w->y &&
            x < px + w->x + w->w && y < py + w->y + w->h && (!best || w->order > best->order))
            best = w;
    }
    return best;
}
u32 u_WindowFromPoint(u16 ss, u16 ap)
{
    int x = (i16)AW(0), y = (i16)AW(2), ox = 0, oy = 0, n;
    struct wnd *w = child_at(0, 0, 0, x, y), *c;
    for (n = 0; w && n < MAXWIN; n++) {
        win_client_origin(w, &ox, &oy);
        c = child_at(w->hwnd, ox, oy, x, y);
        if (!c || (c->style & WS_DISABLED))
            break;
        w = c;
    }
    return w ? w->hwnd : DESKTOP_HWND;
}

/* AdjustWindowRect(lpRect, dwStyle, bMenu) */
u32 u_AdjustWindowRect(u16 ss, u16 ap)
{
    u16 off = AW(6), seg = AW(8);
    u32 style = AL(2);
    int b = (style & WS_THICKFRAME) ? 3 : (style & (WS_BORDER | WS_CAPTION)) ? 1 : 0;
    int top = b + ((style & WS_CAPTION) == WS_CAPTION ? font_h + 1 : 0) + (AW(0) ? MENUH : 0);
    wr16(seg, off, rd16(seg, off) - b);
    wr16(seg, off + 2, rd16(seg, off + 2) - top);
    wr16(seg, off + 4, rd16(seg, off + 4) + b);
    wr16(seg, off + 6, rd16(seg, off + 6) + b);
    return 0;
}

/* InvalidateRgn(hWnd, hRgn, bErase): updates are kept as one box, so the box
 * of the region is as exact as this window system records. */
u32 u_InvalidateRect(u16, u16);
int win_region_box(u16 h, u16 *rect);
u32 u_InvalidateRgn(u16 ss, u16 ap)
{
    u16 rect[4], a[4];
    a[0] = AW(0); a[1] = a[2] = 0; a[3] = AW(4);
    if (AW(2)) {
        if (!win_region_box(AW(2), rect)) return 0;
        a[1] = (u16)(unsigned)rect; a[2] = w16_get_ds();
    }
    return u_InvalidateRect(NATIVE_ARGS(a));
}

/* GrayString(hDC, hBrush, lpOutputFunc, lpData, nCount, X, Y, nWidth, nHeight):
 * the text or the program's own drawing, in the disabled-text colour. */
u32 g_TextOut(u16, u16);
u32 u_GrayString(u16 ss, u16 ap)
{
    struct dc *d = dc_get(AW(20));
    u32 func = AL(14), data = AL(10), old, r;
    u16 n = AW(8), w[4], t[6];
    i16 vx, vy;
    if (!d) return 0;
    if (!n && data)
        while (n < 255 && rd8((u16)(data >> 16), (u16)data + n)) n++;
    old = d->textcolor;
    d->textcolor = 0x808080UL;
    if (func) {
        vx = d->vx; vy = d->vy;
        d->vx += (i16)AW(6); d->vy += (i16)AW(4);
        w[0] = d->hdc; w[1] = (u16)(data >> 16); w[2] = (u16)data; w[3] = n;
        r = w16_call16((u16)func, (u16)(func >> 16), w16_mod->dgroup, 4, w);
        d->vx = vx; d->vy = vy;
    } else {
        t[0] = n; t[1] = (u16)data; t[2] = (u16)(data >> 16); t[3] = AW(4); t[4] = AW(6); t[5] = AW(20);
        r = g_TextOut(NATIVE_ARGS(t));
    }
    d->textcolor = old;
    return r;
}

/* ScrollDC(hDC, dx, dy, lprcScroll, lprcClip, hrgnUpdate, lprcUpdate) */
u32 g_BitBlt(u16, u16);
u32 g_SetRectRgn(u16, u16);
u32 u_ScrollDC(u16 ss, u16 ap)
{
    u16 b[10], g[5], h = AW(18);
    int dx = (i16)AW(16), dy = (i16)AW(14), l, t, r, m, ul, ut, ur, um, cl, ct, cr, cm;
    u16 so = AW(10), s = AW(12), co = AW(6), cs = AW(8);
    if (!s && !so) { so = co; s = cs; }
    if (!s && !so) return 0;
    l = (i16)rd16(s, so); t = (i16)rd16(s, so + 2); r = (i16)rd16(s, so + 4); m = (i16)rd16(s, so + 6);
    cl = l; ct = t; cr = r; cm = m;
    if (cs || co) {
        if ((i16)rd16(cs, co) > cl) cl = (i16)rd16(cs, co);
        if ((i16)rd16(cs, co + 2) > ct) ct = (i16)rd16(cs, co + 2);
        if ((i16)rd16(cs, co + 4) < cr) cr = (i16)rd16(cs, co + 4);
        if ((i16)rd16(cs, co + 6) < cm) cm = (i16)rd16(cs, co + 6);
    }
    /* destination: the scrolled rectangle that stays inside the clip */
    ul = l + dx > cl ? l + dx : cl; ut = t + dy > ct ? t + dy : ct;
    ur = r + dx < cr ? r + dx : cr; um = m + dy < cm ? m + dy : cm;
    if (ul < ur && ut < um) {
        b[0] = 0x0020; b[1] = 0x00cc; b[2] = ut - dy; b[3] = ul - dx; b[4] = h;
        b[5] = um - ut; b[6] = ur - ul; b[7] = ut; b[8] = ul; b[9] = h;
        if (!g_BitBlt(NATIVE_ARGS(b))) ul = ur = 0;
    }
    /* what the copy did not cover needs painting */
    if (ul < ur && ut < um) {
        if (!dy) { if (dx > 0) { cr = ul; } else cl = ur; }
        else if (!dx) { if (dy > 0) { cm = ut; } else ct = um; }
    }
    if (AW(0) || AW(2)) {
        wr16(AW(2), AW(0), cl); wr16(AW(2), AW(0) + 2, ct);
        wr16(AW(2), AW(0) + 4, cr); wr16(AW(2), AW(0) + 6, cm);
    }
    if (AW(4)) {
        g[0] = cm; g[1] = cr; g[2] = ct; g[3] = cl; g[4] = AW(4);
        g_SetRectRgn(NATIVE_ARGS(g));
    }
    return 1;
}

/* There is one keyboard state, the server's; a program cannot replace it. */
u32 u_SetKeyboardState(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }
/* Menus here are not tracked inside a call that EndMenu could end. */
u32 u_EndMenu(u16 ss, u16 ap) { (void)ss; (void)ap; return 0; }
u32 u_SetTimer(u16, u16), u_KillTimer(u16, u16);
u32 u_SetSystemTimer(u16 ss, u16 ap) { return u_SetTimer(ss, ap); }
u32 u_KillSystemTimer(u16 ss, u16 ap) { return u_KillTimer(ss, ap); }
/* PatchCodeHandle(hCode): prologues are patched as segments are loaded. */
u32 k_PatchCodeHandle(u16 ss, u16 ap) { return AW(0); }

/* OldExitWindows(): Word's last call when ExitWindows declines. There is no
 * Windows session to leave, so it ends the program and never returns. */
u32 u_OldExitWindows(u16 ss, u16 ap)
{
    (void)ss; (void)ap;
    w16_exit16(0);
    return 0;
}
#endif
#endif
