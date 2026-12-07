/* Dynamically created Win16 controls and dialog-owner WM_DRAWITEM buttons. */
#include <string.h>
#include "wapi.h"

u16 owner_button_create(u16 ss, u16 ap)
{
    struct wnd *w, *d = win_get(AW(8));
    int x=(i16)AW(16), y=(i16)AW(14), width=(i16)AW(12), height=(i16)AW(10);
    u32 style=AL(18);
    char cls[24];
    int i,kind=style&0xf,edit,scroll;
    if (AW(28)) fstrncpy_in(cls, AW(28), AW(26), sizeof(cls));
    else strcpy(cls, "(atom)");
    for (i=0; cls[i]; i++)
        if (cls[i]>='a' && cls[i]<='z') cls[i]-='a'-'A';
    edit=0;
    if(!strcmp(cls,"EDIT")){
        if((style&0x0004UL) && !(style&0x003bUL) &&
           ((style&0x0080UL)||(style&0xffffUL)==0x0004UL))edit=2;
        else if((style&0xffffUL)==0x0080UL)edit=1;
    }
    scroll=!strcmp(cls,"SCROLLBAR") && kind<=1;
    if (!edit && !scroll && (strcmp(cls,"BUTTON") || (kind > 1 && kind != BS_OWNERDRAW))) {
        wlog("w16: CreateWindow: unsupported built-in class \"%s\" style=%lx rect=%d,%d,%d,%d\n", cls, style, x,y,width,height);
        return 0;
    }
    if (!d || d->ctl || (d->isdialog && d->ended) || (!edit && !scroll && kind == BS_OWNERDRAW && !d->isdialog) ||
        !(style&WS_CHILD) || (style&WS_POPUP) ||
        width<0 || height<0 || width>32760 || height>32760 ||
        ((!width || !height) && edit!=1))
        return 0;
    w=win_alloc();
    if (!w) return 0;
    w->ctl=edit?CTL_EDIT:scroll?CTL_SCROLL:CTL_BUTTON; w->style=style; w->parent=d->hwnd;
    w->id=AW(6); w->hinst=AW(4)?AW(4):d->hinst;
    w->x=x; w->y=y; w->w=w->cw=width; w->h=w->ch=height;
    if(edit==2 && !editmulti_init(w,AW(24),AW(22))){w->used=0;return 0;}
    if (edit!=2 && !scroll && AW(24)) fstrncpy_in(w->title,AW(24),AW(22),100);
    if(edit==1)w->edit_limit=99;
    w->frame=w->client=GrNewWindow(d->client,x,y,width?width:1,height?height:1,0,GR_RGB(255,255,255),0);
    if (!w->frame) { if(edit==2)editmulti_free(w);w->used=0;return 0; }
    if (x<0 || y<0) GrMoveWindow(w->frame,x,y);
    GrSelectEvents(w->frame,GR_EVENT_MASK_EXPOSURE|GR_EVENT_MASK_BUTTON_DOWN|
                   GR_EVENT_MASK_BUTTON_UP|GR_EVENT_MASK_FOCUS_OUT|
                   GR_EVENT_MASK_KEY_DOWN|GR_EVENT_MASK_KEY_UP|
                   (scroll?GR_EVENT_MASK_MOUSE_POSITION:0));
    if (style&WS_VISIBLE) { if(width&&height)GrMapWindow(w->frame); w->visible=1; }
    return w->hwnd;
}

void owner_button_paint(struct wnd *w, u16 focused)
{
    struct wnd *d=win_get(w->parent);
    u16 save=w16_app_sp, seg=w16_app_ss, off, hdc, state=0;
    static int drawing;
    if (drawing || !d || !d->isdialog || d->ended || !seg || save<64)
        return;
    /* A borrowed client DC which the application cannot ReleaseDC. The Nano-X
       drawable clips the effect to the button, not the parent dialog. */
    hdc=dc_create(w,1);
    if (!hdc) return;
    if (w->pressed) state|=1;             /* ODS_SELECTED */
    if (w->style&WS_DISABLED) state|=4;   /* ODS_DISABLED */
    if (focused==w->hwnd) state|=0x10;    /* ODS_FOCUS */
    off=save-26;
    fzero(seg,off,26);
    wr16(seg,off,4);                      /* ODT_BUTTON */
    wr16(seg,off+2,w->id);
    wr16(seg,off+6,1);                    /* ODA_DRAWENTIRE */
    wr16(seg,off+8,state);
    wr16(seg,off+10,w->hwnd);
    wr16(seg,off+12,hdc);
    wr16(seg,off+18,w->cw); wr16(seg,off+20,w->ch);
    drawing=1;
    w16_app_sp=off;
    win_send(d,WM_DRAWITEM,w->id,((u32)seg<<16)|off);
    w16_app_sp=save;
    drawing=0;
    dc_release(hdc);
}

/* Non-client coordinates use the frame drawable, including the border. */
u32 u_GetWindowDC(u16 ss,u16 ap)
{
    u16 hwnd=AW(0),hdc;
    struct wnd *w=win_get(hwnd);
    struct dc *d;
    if(hwnd&&hwnd!=DESKTOP_HWND&&!w)return 0;
    hdc=dc_create(w,0);d=dc_get(hdc);
    if(d&&w)d->wid=w->frame;
    return hdc;
}

u32 u_FlashWindow(u16 ss,u16 ap)
{
    struct wnd *w=win_get(AW(2));
    int prev;
    if(!w)return 0;
    prev=!w->flashed;
    w->flashed=AW(0)?prev:0;
    if(w->visible)GrClearArea(w->frame,0,0,w->w,w->h,1);
    return prev;
}
