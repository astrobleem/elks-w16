/* Bounded single-line DrawText using the same real system-font metrics as TextOut. */
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_DrawText w16_edit_u_DrawText
#define u_TabbedTextOut w16_edit_u_TabbedTextOut
#define u_GetTabbedTextExtent w16_edit_u_GetTabbedTextExtent
#endif
#define DT_CENTER 1
#define DT_RIGHT 2
#define DT_VCENTER 4
#define DT_BOTTOM 8
#define DT_SINGLELINE 0x20
#define DT_NOCLIP 0x100
#define DT_CALCRECT 0x400
#define DT_NOPREFIX 0x800
#define DT_SUPPORTED (DT_CENTER|DT_RIGHT|DT_VCENTER|DT_BOTTOM|DT_SINGLELINE|DT_NOCLIP|DT_CALCRECT|DT_NOPREFIX)
static int text_span(u16 seg,u16 off,u16 n)
{
    return (seg||off) && (u32)off+n<=0x10000UL &&
           ((u32)seg<<4)+off+n<=0x100000UL;
}
u32 u_DrawText(u16 ss,u16 ap)
{
    u16 flags,ro,rs,so,sg,n=0,i,j;
    i16 count,mn=-1;
    i32 l,t,r,b,x,y;
    GR_SIZE tw,th,base,pw=0,mw=0,ph,pb;
    struct dc *d;
    char text[128];
    if(ap>0xfff2u) return 0; /* actual Pascal signature is 14 bytes */
    flags=AW(0);ro=AW(2);rs=AW(4);count=(i16)AW(6);so=AW(8);sg=AW(10);
    d=dc_get(AW(12));
    if(!d || (flags & ~DT_SUPPORTED) || !(flags & DT_SINGLELINE) ||
       (!(flags & DT_NOCLIP) && !(flags & DT_CALCRECT)) ||
       (flags & 3)==3 || (flags & 12)==12 || count < -1 || count>128 ||
       !text_span(rs,ro,8)) return 0;
    if(count==-1) {
        while(n<128) {
            if(!text_span(sg,so,n+1)) return 0;
            text[n]=(char)rd8(sg,so+n);
            if(!text[n]) break;
            n++;
        }
        if(n==128) return 0;
    } else {
        n=(u16)count;
        if(!text_span(sg,so,n)) return 0;
        fcopy_in(text,sg,so,n);
    }
    /* The complete bounded input has been copied. Process one mnemonic
     * and escaped ampersands in-place; keep ambiguous/trailing markers,
     * controls, tabs and line breaks outside this single-line subset. */
    for(i=j=0;i<n;i++){
        if((unsigned char)text[i]<32)return 0;
        if(text[i]=='&')j=1;
    }
    if(j&&!(flags&DT_NOPREFIX)){
        for(i=j=0;i<n;i++){
            if(text[i]=='&'){
                if(++i==n)return 0;
                if(text[i]!='&'){
                    if(mn>=0)return 0;
                    mn=j;
                }
            }
            text[j++]=text[i];
        }
        if(j!=n&&(d->mapmode!=1||d->wx||d->wy||d->vx||d->vy))return 0;
        n=j;
    }
    if(!n) return 0;
    l=(i16)rd16(rs,ro);t=(i16)rd16(rs,ro+2);
    r=(i16)rd16(rs,ro+4);b=(i16)rd16(rs,ro+6);
    gdi_text_size(text,n,&tw,&th,&base);
    if(tw<0 || th<=0) return 0;
    if(flags & DT_CALCRECT) {
        if(l+tw>32767 || t+th>32767) return 0;
        wr16(rs,ro+4,(u16)(l+tw));wr16(rs,ro+6,(u16)(t+th));
        return th;
    }
    x=l;y=t;
    if(flags & DT_RIGHT) x=r-tw;
    else if(flags & DT_CENTER) x=l+(r-l-tw)/2;
    if(flags & DT_BOTTOM) y=b-th;
    else if(flags & DT_VCENTER) y=t+(b-t-th)/2;
    if(x < -32768L || x>32767 || y < -32768L || y>32767) return 0;
    if(mn>=0){
        if(mn)gdi_text_size(text,mn,&pw,&ph,&pb);
        gdi_text_size(text+mn,1,&mw,&ph,&pb);
        if(pw<0||mw<=0||(i32)pw+mw>tw||base<0||base>=th-1||
           x+pw+mw-1>32767||y+base+1>32767)return 0;
    }
    gdi_draw_text(d,(int)x,(int)y,text,n);
    /* The text helper has selected the existing DC's COPY text colour
     * and clip. A one-pixel band avoids endpoint-mode differences. */
    if(mn>=0)GrFillRect(d->wid,d->gc,(int)(x+pw),(int)(y+base+1),mw,1);
    return th;
}

/* Win16 TabbedTextOut/GetTabbedTextExtent use 16-bit tab stops relative to
 * one origin. A repeated interval must advance strictly even at an exact stop. */
#define TT_UPDATECP 1
#define TT_HORZMASK 6
#define TT_RIGHT 2
#define TT_CENTER 6
#define TT_VERTMASK 24
#define TT_BOTTOM 8
#define TT_BASELINE 24
#define TT_MAXTEXT 512
#define TT_MAXSTOPS 64

static i32 tab_after(i32 x,i32 step)
{
    /* The original real-mode routine uses a 16-bit unsigned remainder. */
    return x+(step-((u16)x%(u16)step));
}

static i32 tab_walk(struct dc *d,const char *text,u16 n,i32 start,i32 origin,
                    int y,const i16 *stops,u16 tabs,int tabwidth,int height,int output,int draw)
{
    i32 x=start,pen=output?d->curx:0;
    u16 i=0,j,k,align=output?d->textalign:0;
    while(i<n){
        if(text[i]=='\t'){
            i32 here=x-origin,next;
            if(tabs==1)next=tab_after(here,stops[0]);
            else{
                for(k=0;k<tabs&&stops[k]<=here;k++);
                next=k<tabs?stops[k]:tab_after(here,tabwidth);
            }
            next+=origin;
            if(next>32767 || next-start>32767)return -1;
            if(draw&&height)gdi_tab_background(d,(int)x,y,(int)(next-x),height);
            x=next;i++;
        }else{
            GR_SIZE w,h,b;
            i32 at;
            j=i+1;
            while(j<n&&text[j]!='\t')j++;
            gdi_text_size(text+i,j-i,&w,&h,&b);
            if(w<0 || x+w>32767 || x+w-start>32767)return -1;
            at=(align&TT_UPDATECP)?pen:x;
            if((align&TT_HORZMASK)==TT_CENTER)at-=w/2;
            else if(align&TT_RIGHT)at-=w;
            if(at < -32768L || at>32767 || at+w>32767)return -1;
            if(draw)gdi_draw_text(d,(int)at,y,text+i,j-i);
            if(align&TT_UPDATECP){
                pen+=(align&TT_HORZMASK)==TT_RIGHT?-w:w;
                if(pen < -32768L || pen>32767)return -1;
            }
            x+=w;i=j;
        }
    }
    if(draw&&(align&TT_UPDATECP))d->curx=(int)pen;
    return x-start;
}

static u32 tab_text(struct dc *d,u16 posseg,u16 posoff,i16 ntabs,
                   u16 strseg,u16 stroff,i16 n,i32 x,i32 y,i32 origin,int draw)
{
    char text[TT_MAXTEXT];
    i16 stops[TT_MAXSTOPS];
    GR_SIZE w,h,base;
    i32 width;
    u16 i;
    int interval;
    if(!d||n<=0||n>TT_MAXTEXT||ntabs<0||ntabs>TT_MAXSTOPS||
       !text_span(strseg,stroff,n)||
       (ntabs&&!text_span(posseg,posoff,2*ntabs)))return 0;
    for(i=0;i<(u16)ntabs;i++){
        stops[i]=(i16)rd16(posseg,posoff+2*i);
        if(stops[i]<=0||(i&&stops[i]<=stops[i-1]))return 0;
    }
    fcopy_in(text,strseg,stroff,n);
    /* Win3 real mode uses eight digit-zero advances, not tmAveCharWidth. */
    gdi_text_size("0",1,&w,&h,&base);
    if(w<=0||w>4095||h<=0)return 0;
    interval=8*w;
    for(i=0;i<(u16)n&&text[i]=='\t';i++);
    if(i==(u16)n)h=0;                   /* tab-only strings return zero height */
    if(draw){
        if(d->textalign&TT_UPDATECP)y=d->cury;
        if((d->textalign&TT_VERTMASK)==TT_BASELINE)y-=base;
        else if((d->textalign&TT_VERTMASK)==TT_BOTTOM)y-=h;
        if(x < -32768L || x>32767 || y < -32768L || y>32767)return 0;
    }
    /* Preflight all runs before touching pixels or committing the position. */
    width=tab_walk(d,text,n,x,origin,0,stops,ntabs,interval,h,draw,0);
    if(width<0)return 0;
    if(draw)tab_walk(d,text,n,x,origin,(int)y,stops,ntabs,interval,h,1,1);
    return ((u32)(u16)h<<16)|(u16)width;
}

u32 u_GetTabbedTextExtent(u16 ss,u16 ap)
{
    if(ap>0xfff2u)return 0;
    return tab_text(dc_get(AW(12)),AW(2),AW(0),(i16)AW(4),
                    AW(10),AW(8),(i16)AW(6),0,0,0,0);
}

u32 u_TabbedTextOut(u16 ss,u16 ap)
{
    if(ap>0xffecu)return 0;
    return tab_text(dc_get(AW(18)),AW(4),AW(2),(i16)AW(6),
                    AW(12),AW(10),(i16)AW(8),(i16)AW(16),(i16)AW(14),(i16)AW(0),1);
}
