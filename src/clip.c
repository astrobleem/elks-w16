/* Display DC user/paint clipping backed by Nano-X immutable region snapshots.
 * The server also clips drawing to actual window visibility; queries here
 * describe the DC's own client/paint region, not occlusion by other windows. */
#include "wapi.h"
#if W16_RM_CLIP
#include <stdlib.h>
#include <string.h>

struct dcclip { GR_REGION_ID region; u16 refs; };

void dc_clip_retain(struct dcclip *clip)
{
    if(clip)clip->refs++;
}
void dc_clip_drop(struct dcclip *clip)
{
    if(clip && !--clip->refs){
        GrDestroyRegion(clip->region);
        free(clip);
    }
}
void dc_clip_bind(struct dc *d)
{
    GrSetGCRegion(d->gc,d->clip?d->clip->region:0);
}
static int install(struct dc *d,GR_REGION_ID id)
{
    struct dcclip *next=malloc(sizeof(*next)), *old=d->clip;
    if(!next){GrDestroyRegion(id);return 0;}
    next->region=id;next->refs=1;
    d->clip=next;dc_clip_bind(d);dc_clip_drop(old);
    return 1;
}
static void dc_bounds(struct dc *d,GR_RECT *rect)
{
    GR_SCREEN_INFO si;
    rect->x=rect->y=0;
    if(d->w){rect->width=d->w->cw;rect->height=d->w->ch;}
    else{
        memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
        rect->width=si.cols;rect->height=si.rows;
    }
}
static int bounded(struct dc *d,int l,int t,int r,int b,GR_RECT *rect)
{
    dc_bounds(d,rect);
    if(l<0)l=0;
    if(t<0)t=0;
    if(r>rect->width)r=rect->width;
    if(b>rect->height)b=rect->height;
    if(l>=r||t>=b){memset(rect,0,sizeof(*rect));return 0;}
    rect->x=l;rect->y=t;rect->width=r-l;rect->height=b-t;
    return 1;
}
static GR_REGION_ID new_rect(GR_RECT *rect)
{
    GR_REGION_ID r=GrNewRegion();
    if(r && rect->width>0 && rect->height>0)GrUnionRectWithRegion(r,rect);
    return r;
}
int dc_clip_paint(struct dc *d,int l,int t,int r,int b)
{
    GR_RECT rect; GR_REGION_ID id;
    if(!d)return 0;
    bounded(d,l,t,r,b,&rect);
    if(rect.x==0&&rect.y==0&&rect.width>0&&rect.height>0&&d->w&&
       rect.width==d->w->cw&&rect.height==d->w->ch)return 1;
    id=new_rect(&rect);
    return id&&install(d,id);
}
int dc_clip_point(struct dc *d,int x,int y)
{
    return !d->clip||GrPointInRegion(d->clip->region,x,y);
}
static int own_box(struct dc *d,GR_RECT *rect)
{
    if(d->clip)return GrGetRegionBox(d->clip->region,rect);
    dc_bounds(d,rect);
    return rect->width>0 && rect->height>0 ? MWREGION_SIMPLE : MWREGION_NULL;
}
static int rect_pointer(u16 seg,u16 off)
{
    return (seg||off)&&off<=0xfff8u&&((u32)seg<<4)+off<=0xffff8UL;
}
u32 g_ExcludeClipRect(u16 ss,u16 ap)
{
    struct dc *d;
    GR_RECT rect;
    GR_REGION_ID base=0,cut,dst;
    int l,t,r,b,kind;
    if(ap>0xfff6u||!(d=dc_get(AW(8))))return MWREGION_ERROR;
    l=(i16)AW(6);t=(i16)AW(4);r=(i16)AW(2);b=(i16)AW(0);
    if(l>=r||t>=b)return own_box(d,&rect);
    if(!gdi_map_rect(d,&l,&t,&r,&b))return MWREGION_ERROR;
    if(!bounded(d,l,t,r,b,&rect))return own_box(d,&rect);
    cut=new_rect(&rect);
    if(!cut)return MWREGION_ERROR;
    if(!d->clip){dc_bounds(d,&rect);base=new_rect(&rect);}
    dst=(d->clip||base)?GrNewRegion():0;
    if(dst)GrSubtractRegion(dst,d->clip?d->clip->region:base,cut);
    GrDestroyRegion(cut);
    if(base)GrDestroyRegion(base);
    if(!dst)return MWREGION_ERROR;
    kind=GrGetRegionBox(dst,&rect);
    if(kind==MWREGION_ERROR){GrDestroyRegion(dst);return kind;}
    return install(d,dst)?kind:MWREGION_ERROR;
}
u32 g_GetClipBox(u16 ss,u16 ap)
{
    struct dc *d;GR_RECT rect;
    u16 seg,off;int l,t,r,b,k,kind;
    if(ap>0xfffau||!(d=dc_get(AW(4))))return MWREGION_ERROR;
    seg=AW(2);off=AW(0);
    if(!rect_pointer(seg,off))return MWREGION_ERROR;
    kind=own_box(d,&rect);
    if(kind==MWREGION_ERROR)return kind;
    l=t=r=b=0;
    if(kind!=MWREGION_NULL){
        l=rect.x;t=rect.y;r=l+rect.width;b=t+rect.height;
        if(!gdi_unmap_point(d,&l,&t)||!gdi_unmap_point(d,&r,&b))return MWREGION_ERROR;
        if(l>r){k=l;l=r;r=k;}if(t>b){k=t;t=b;b=k;}
    }
    wr16(seg,off,(u16)l);wr16(seg,off+2,(u16)t);
    wr16(seg,off+4,(u16)r);wr16(seg,off+6,(u16)b);
    return kind;
}
u32 g_RectVisible(u16 ss,u16 ap)
{
    struct dc *d;GR_RECT rect;
    u16 seg,off;int l,t,r,b;
    if(ap>0xfffau||!(d=dc_get(AW(4))))return 0;
    seg=AW(2);off=AW(0);
    if(!rect_pointer(seg,off))return 0;
    l=(i16)rd16(seg,off);t=(i16)rd16(seg,off+2);
    r=(i16)rd16(seg,off+4);b=(i16)rd16(seg,off+6);
    if(l>=r||t>=b||!gdi_map_rect(d,&l,&t,&r,&b)||!bounded(d,l,t,r,b,&rect))return 0;
    return !d->clip||GrRectInRegion(d->clip->region,rect.x,rect.y,rect.width,rect.height)!=MWRECT_OUT;
}
#endif
