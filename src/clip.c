/* Display DC user/paint clipping backed by Nano-X immutable region snapshots.
 * The server also clips drawing to actual window visibility; queries here
 * describe the DC's own client/paint region, not occlusion by other windows. */
#include "wapi.h"
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define g_RectVisible w16_overlay_g_RectVisible
#endif
#include <string.h>
static void dc_bounds(struct dc *d,GR_RECT *rect)
{
    GR_SCREEN_INFO si;
    rect->x=rect->y=0;
    if(d->w){
        int whole=d->w->frame==d->wid;
        rect->width=whole?d->w->w:d->w->cw;
        rect->height=whole?d->w->h:d->w->ch;
    }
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
static int rect_pointer(u16 seg,u16 off)
{
    return (seg||off)&&off<=0xfff8u&&((u32)seg<<4)+off<=0xffff8UL;
}
#if W16_RM_CLIP
#include <stdlib.h>

struct dcclip {
    GR_REGION_ID region;
    u16 refs;
    u8 paint_kind;             /* zero until the server confirms the snapshot */
    GR_RECT paint_box;
};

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
struct dcclip *dc_clip_active(struct dc *d)
{
    return d->paint_clip?d->paint_clip:d->clip;
}
void dc_clip_bind(struct dc *d)
{
    struct dcclip *clip=dc_clip_active(d);
    GrSetGCRegion(d->gc,clip?clip->region:0);
}
static struct dcclip *clip_alloc(GR_REGION_ID id)
{
    struct dcclip *clip=malloc(sizeof(*clip));
    if(!clip){GrDestroyRegion(id);return 0;}
    clip->region=id;clip->refs=1;clip->paint_kind=0;
    return clip;
}
/* A class DC's user clip is persistent; a BeginPaint update rectangle is
 * only a temporary device-space restriction on that DC. */
static struct dcclip *paint_intersection(struct dc *d,struct dcclip *clip)
{
    GR_REGION_ID id=GrNewRegion();
    if(!id)return 0;
    if(clip)GrIntersectRegion(id,d->paint_region,clip->region);
    else GrUnionRegion(id,d->paint_region,d->paint_region);
    return clip_alloc(id);
}
int dc_clip_replace(struct dc *d,struct dcclip *next)
{
    struct dcclip *old=d->clip,*oldpaint=d->paint_clip,*effective=0;
    if(d->paint_region && !(effective=paint_intersection(d,next)))return 0;
    d->clip=next;d->paint_clip=effective;
    if(old||next||oldpaint||effective)dc_clip_bind(d);
    dc_clip_drop(old);dc_clip_drop(oldpaint);
    return 1;
}
void dc_clip_finish(struct dc *d)
{
    struct dcclip *old=d->paint_clip;
    if(!d->paint_region)return;
    d->paint_clip=0;
    dc_clip_bind(d);
    dc_clip_drop(old);
    GrDestroyRegion(d->paint_region);
    d->paint_region=0;
}
static int install(struct dc *d,GR_REGION_ID id)
{
    struct dcclip *next=clip_alloc(id);
    if(!next)return 0;
    if(!dc_clip_replace(d,next)){dc_clip_drop(next);return 0;}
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
    if(!id)return 0;
    if(d->owned){
        d->paint_region=id;
        d->paint_clip=paint_intersection(d,d->clip);
        if(!d->paint_clip){GrDestroyRegion(id);d->paint_region=0;return 0;}
        dc_clip_bind(d);
        return 1;
    }
    return install(d,id);
}
/* Regions attached to DCs are immutable, including across SaveDC/RestoreDC.
 * The server confirms the bounds once. No region or query failure is unknown,
 * not an empty clip, so those cases retain the original request path. */
int dc_clip_paint_box(struct dc *d,GR_RECT *rect)
{
    struct dcclip *clip=dc_clip_active(d);
    int kind;
    if(!d->paint||!clip)return 0;
    if(clip->paint_kind){*rect=clip->paint_box;return clip->paint_kind;}
    kind=GrGetRegionBox(clip->region,rect);
    if(kind==MWREGION_NULL||
       ((kind==MWREGION_SIMPLE||kind==MWREGION_COMPLEX)&&rect->width>0&&rect->height>0)){
        clip->paint_box=*rect;clip->paint_kind=kind;
        return kind;
    }
    return 0;
}
int dc_clip_paint_outside(struct dc *d,int x,int y)
{
    GR_RECT r;int kind=dc_clip_paint_box(d,&r);
    if(kind==MWREGION_NULL)return 1;
    if(!kind)return 0;
    return x<r.x||y<r.y||(long)x-r.x>=r.width||(long)y-r.y>=r.height;
}
int dc_clip_point(struct dc *d,int x,int y)
{
    struct dcclip *clip=dc_clip_active(d);
    return !clip||(!dc_clip_paint_outside(d,x,y)&&GrPointInRegion(clip->region,x,y));
}
static int own_box(struct dc *d,GR_RECT *rect)
{
    struct dcclip *clip=dc_clip_active(d);
    if(clip)return GrGetRegionBox(clip->region,rect);
    dc_bounds(d,rect);
    return rect->width>0 && rect->height>0 ? MWREGION_SIMPLE : MWREGION_NULL;
}
static u32 clip_rect(u16 ss,u16 ap,int intersect)
{
    struct dc *d;
    GR_RECT rect;
    GR_REGION_ID base=0,cut,dst;
    int l,t,r,b,kind;
    if(ap>0xfff6u||!(d=dc_get(AW(8))))return MWREGION_ERROR;
    l=(i16)AW(6);t=(i16)AW(4);r=(i16)AW(2);b=(i16)AW(0);
    if(l>=r||t>=b)memset(&rect,0,sizeof(rect));
    else {
        if(!gdi_map_rect(d,&l,&t,&r,&b))return MWREGION_ERROR;
        bounded(d,l,t,r,b,&rect);
    }
    if((!rect.width||!rect.height)&&!intersect)return own_box(d,&rect);
    cut=new_rect(&rect);
    if(!cut)return MWREGION_ERROR;
    if(intersect&&!d->clip)
        return install(d,cut)?(d->paint_region?own_box(d,&rect):
            (rect.width&&rect.height?MWREGION_SIMPLE:MWREGION_NULL)):MWREGION_ERROR;
    if(!d->clip){dc_bounds(d,&rect);base=new_rect(&rect);}
    dst=(d->clip||base)?GrNewRegion():0;
    if(dst){
        GR_REGION_ID prior=d->clip?d->clip->region:base;
        if(intersect)GrIntersectRegion(dst,prior,cut);
        else GrSubtractRegion(dst,prior,cut);
    }
    GrDestroyRegion(cut);
    if(base)GrDestroyRegion(base);
    if(!dst)return MWREGION_ERROR;
    kind=GrGetRegionBox(dst,&rect);
    if(kind==MWREGION_ERROR){GrDestroyRegion(dst);return kind;}
    return install(d,dst)?(d->paint_region?own_box(d,&rect):kind):MWREGION_ERROR;
}
u32 g_ExcludeClipRect(u16 ss,u16 ap){return clip_rect(ss,ap,0);}
u32 g_IntersectClipRect(u16 ss,u16 ap){return clip_rect(ss,ap,1);}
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

/* Selected display regions are immutable snapshots, independent of the
 * Win16 object handle for later CombineRgn or DeleteObject. */
#define RGN_BASE 0x0740
#define RGN_MAX 16
static GR_REGION_ID wrgn[RGN_MAX];

static int rgn_index(u16 h)
{
    u16 delta=h-RGN_BASE, i=delta>>1;
    return !(delta&1)&&i<RGN_MAX&&wrgn[i] ? (int)i : -1;
}
void win_region_shutdown(void)
{
    int i;
    for(i=0;i<RGN_MAX;i++)if(wrgn[i]){
        GrDestroyRegion(wrgn[i]);wrgn[i]=0;
    }
}
int win_region_delete(u16 h)
{
    int i=rgn_index(h);
    if(i<0)return -1;
    GrDestroyRegion(wrgn[i]);wrgn[i]=0;return 1;
}
int win_region_select(struct dc *d,u16 h)
{
    int i=rgn_index(h),kind;
    GR_REGION_ID id;
    GR_RECT rect;
    if(h&&i<0)return -1;
    if(!d||d->paint)return MWREGION_ERROR;
    if(!h){
        struct dcclip *old=d->clip;
        d->clip=0;dc_clip_bind(d);dc_clip_drop(old);
        return own_box(d,&rect);
    }
    id=GrNewRegion();if(!id)return MWREGION_ERROR;
    GrUnionRegion(id,wrgn[i],wrgn[i]);
    kind=GrGetRegionBox(id,&rect);
    if(kind==MWREGION_ERROR){GrDestroyRegion(id);return kind;}
    return install(d,id)?kind:MWREGION_ERROR;
}
u32 g_SelectClipRgn(u16 ss,u16 ap)
{
    int ret=ap<=0xfffcu?win_region_select(dc_get(AW(2)),AW(0)):-1;
    return ret<0?MWREGION_ERROR:ret;
}
u32 g_CreateRectRgn(u16 ss,u16 ap)
{
    GR_RECT rect;
    int x,y,r,b,i;
    if(ap>0xfff8u)return 0;
    x=(i16)AW(6);y=(i16)AW(4);r=(i16)AW(2);b=(i16)AW(0);
    if(x>r){i=x;x=r;r=i;}if(y>b){i=y;y=b;b=i;}
    if((long)r-x>32767L||(long)b-y>32767L)return 0;
    rect.x=x;rect.y=y;rect.width=r-x;rect.height=b-y;
    for(i=0;i<RGN_MAX&&wrgn[i];i++);
    if(i==RGN_MAX||!(wrgn[i]=new_rect(&rect)))return 0;
    return RGN_BASE+2*i;
}
/* The pinned small Nano-X pair has rectangular regions but not
 * GrNewPolygonRegion (POLYREGIONS=0). Build exact half-open integer
 * scanline intervals without drawing any pixels, then coalesce equal rows.
 * Coordinates follow the existing W16 polygon edge convention. No implicit
 * display clipping: a region has coordinates, not a DC. Limit near/client
 * and server work before constructing a region. */
#define RGP_POINTS 64
#define RGP_BANDS 256
#define RGP_HEIGHT 2048
#define RGP_EDGEWORK 32768UL
struct region_poly_point {i16 x,y;};
struct region_poly_edge {i16 x,delta;};
struct region_poly_span {i16 left,right;};

static int region_poly_bands(const struct region_poly_point *p,u16 n,u16 mode,
                            GR_RECT **boxes,u16 *num)
{
    struct region_poly_edge edges[RGP_POINTS],edge;
    struct region_poly_span spans[RGP_POINTS/2];
    GR_RECT *list=0,*grown;
    u16 i,j,k,count=0,cap=0,last=0,previous=0,ne,nr,needed;
    int top,bottom,y,winding,before,after,x,left=0,same;
    long dy,product;
    *boxes=0;*num=0;
    if(n<3||n>RGP_POINTS||(mode!=1&&mode!=2))return 0;
    top=bottom=p[0].y;
    for(i=0;i<n;i++){
        if(p[i].x< -8191||p[i].x>8191||p[i].y< -8191||p[i].y>8191)return 0;
        if(p[i].y<top)top=p[i].y;
        if(p[i].y>bottom)bottom=p[i].y;
    }
    if((long)bottom-top>RGP_HEIGHT||(u32)n*(bottom-top)>RGP_EDGEWORK)return 0;
    for(y=top;y<bottom;y++){
        ne=0;
        for(i=0,j=n-1;i<n;j=i++){
            if((p[i].y>y)==(p[j].y>y))continue;
            dy=(long)p[i].y-p[j].y;
            product=((long)y-p[j].y)*((long)p[i].x-p[j].x);
            edge.delta=dy>0?1:-1;
            if(dy<0){dy=-dy;product=-product;}
            /* Strict x < intersection becomes x < ceil(intersection).
             * The input limits keep all active-edge products within int32. */
            edge.x=(i16)((long)p[j].x+(product>0?(product+dy-1)/dy:product/dy));
            k=ne;
            while(k&&edges[k-1].x>edge.x){edges[k]=edges[k-1];k--;}
            edges[k]=edge;ne++;
        }
        winding=0;nr=0;i=0;
        while(i<ne){
            x=edges[i].x;before=mode==1?(winding%2!=0):(winding!=0);
            do{winding+=edges[i++].delta;}while(i<ne&&edges[i].x==x);
            after=mode==1?(winding%2!=0):(winding!=0);
            if(!before&&after)left=x;
            else if(before&&!after&&x>left){
                if(nr==RGP_POINTS/2)goto failed;
                spans[nr].left=left;spans[nr++].right=x;
            }
        }
        if(winding)goto failed;
        if(!nr){previous=0;continue;}
        same=nr==previous;
        if(same)for(k=0;k<nr;k++){
            GR_RECT *r=&list[last+k];
            if(r->x!=spans[k].left||r->width!=spans[k].right-spans[k].left||
               r->y+r->height!=y){same=0;break;}
        }
        if(same){
            for(k=0;k<nr;k++)list[last+k].height++;
            continue;
        }
        needed=count+nr;
        if(needed>RGP_BANDS)goto failed;
        if(needed>cap){
            cap=cap?cap*2:16;
            while(cap<needed)cap*=2;
            grown=realloc(list,cap*sizeof(*list));
            if(!grown)goto failed;
            list=grown;
        }
        last=count;previous=nr;
        for(k=0;k<nr;k++){
            list[count].x=spans[k].left;list[count].width=spans[k].right-spans[k].left;
            list[count].y=y;list[count++].height=1;
        }
    }
    *boxes=list;*num=count;return 1;
failed:
    free(list);return 0;
}

/* CreatePolygonRgn(lpPoints,nPoints,ALTERNATE/WINDING), ordinary owned
 * optional region. A void Nano-X union is not proof of success: query the
 * completed bounds and every positive band before exposing an HRGN. */
u32 g_CreatePolygonRgn(u16 ss,u16 ap)
{
    struct region_poly_point p[RGP_POINTS];
    GR_RECT *boxes,actual;
    u16 n,mode,seg,off,i,count;
    int slot,kind,l,t,r,b;
    GR_REGION_ID id;
    if(ap>0xfff8u)return 0;
    n=AW(2);mode=AW(0);off=AW(4);seg=AW(6);
    if(n<3||n>RGP_POINTS||(mode!=1&&mode!=2)||!(seg||off)||
       (u32)off+4UL*n>65536UL||((u32)seg<<4)+off+4UL*n>0x100000UL)return 0;
    for(slot=0;slot<RGN_MAX&&wrgn[slot];slot++);
    if(slot==RGN_MAX)return 0;
    for(i=0;i<n;i++){p[i].x=(i16)rd16(seg,off+4*i);p[i].y=(i16)rd16(seg,off+4*i+2);}
    if(!region_poly_bands(p,n,mode,&boxes,&count))return 0;
    id=GrNewRegion();
    if(!id){free(boxes);return 0;}
    if(count){
        l=boxes[0].x;t=boxes[0].y;r=l+boxes[0].width;b=t+boxes[0].height;
        for(i=0;i<count;i++){
            GR_RECT *rc=&boxes[i];
            if(rc->x<l)l=rc->x;if(rc->y<t)t=rc->y;
            if(rc->x+rc->width>r)r=rc->x+rc->width;
            if(rc->y+rc->height>b)b=rc->y+rc->height;
            GrUnionRectWithRegion(id,rc);
        }
        kind=GrGetRegionBox(id,&actual);
        if((kind!=MWREGION_SIMPLE&&kind!=MWREGION_COMPLEX)||
           actual.x!=l||actual.y!=t||actual.width!=r-l||actual.height!=b-t)goto failed;
        for(i=0;i<count;i++)
            if(GrRectInRegion(id,boxes[i].x,boxes[i].y,boxes[i].width,boxes[i].height)!=MWRECT_ALLIN)goto failed;
    }else if(GrGetRegionBox(id,&actual)!=MWREGION_NULL)goto failed;
    free(boxes);wrgn[slot]=id;return RGN_BASE+2*slot;
failed:
    GrDestroyRegion(id);free(boxes);return 0;
}

u32 g_CombineRgn(u16 ss,u16 ap)
{
    int i,j,k,mode,kind;
    GR_RECT rect;
    GR_REGION_ID id;
    if(ap>0xfff8u)return MWREGION_ERROR;
    i=rgn_index(AW(6));j=rgn_index(AW(4));k=rgn_index(AW(2));mode=AW(0);
    if(i<0||j<0||(k<0&&mode!=5)||mode<1||mode>5)return MWREGION_ERROR;
    id=GrNewRegion();if(!id)return MWREGION_ERROR;
    switch(mode){
    case 1:GrIntersectRegion(id,wrgn[j],wrgn[k]);break;
    case 2:GrUnionRegion(id,wrgn[j],wrgn[k]);break;
    case 3:GrXorRegion(id,wrgn[j],wrgn[k]);break;
    case 4:GrSubtractRegion(id,wrgn[j],wrgn[k]);break;
    case 5:GrUnionRegion(id,wrgn[j],wrgn[j]);break;
    }
    kind=GrGetRegionBox(id,&rect);
    if(kind==MWREGION_ERROR){GrDestroyRegion(id);return kind;}
    GrDestroyRegion(wrgn[i]);wrgn[i]=id;return kind;
}
#endif


/* Actual DC geometry, not framebuffer readback.  Compact builds have no
 * selected clip regions; the full profile retains its real region test. */
u32 g_RectVisible(u16 ss,u16 ap)
{
    struct dc *d;GR_RECT rect;
    u16 h,seg,off;int l,t,r,b;
    if(ap>0xfffau)return 0;
    h=AW(4);seg=AW(2);off=AW(0);
    if(!rect_pointer(seg,off))return 0;
    l=(i16)rd16(seg,off);t=(i16)rd16(seg,off+2);
    r=(i16)rd16(seg,off+4);b=(i16)rd16(seg,off+6);
    if(l>=r||t>=b)return 0;
    d=dc_get(h);
    if(!d)return bitmap_rect_visible(h,l,t,r,b);
    if(!gdi_map_rect(d,&l,&t,&r,&b)||!bounded(d,l,t,r,b,&rect))return 0;
#if W16_RM_CLIP
    {struct dcclip *clip=dc_clip_active(d);
    if(clip){
        int kind=GrRectInRegion(clip->region,rect.x,rect.y,rect.width,rect.height);
        return kind==MWRECT_ALLIN||kind==MWRECT_PARTIN;
    }}
#endif
    return 1;
}
