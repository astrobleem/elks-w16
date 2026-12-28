/* Memory metafile DCs record only the bounded, real WMF GDI subset.
 * No filename recording or unsupported graphics API is substituted. */
#include "metafile-int.h"
#if W16_LEAN && !defined(W16_HOST)
#define g_CreateMetaFile w16_overlay_g_CreateMetaFile
#define g_CloseMetaFile w16_overlay_g_CloseMetaFile
#endif
#define MBASE 0x0d00
#define MRECS 4
#define CAP 4096
struct recorder {
    u16 h,s,pos,n,count,max,capacity,pen,brush,bkmode,rop;
    u32 bk,fg,point;
};
static struct recorder rs[MRECS];
static struct recorder *rec(u16 h)
{
    u16 i=h-MBASE;
    if(h<MBASE||(i&1)||i/2>=MRECS||!rs[i/2].h)return 0;
    return &rs[i/2];
}
static int fits(struct recorder *r,u16 bytes,u16 count)
{
    u32 ptr;u16 need=r->pos+bytes+6,cap=r->capacity,ok;
    if(need>CAP||r->count+count>=256)return 0;
    if(need<=cap)return 1;
    while(cap<need)cap*=2;
    global_unlock(r->h);
    ok=global_realloc(r->h,cap,2);
    if(!global_pointer(r->h,&ptr)||!ptr||(u16)ptr)return 0;
    r->s=(u16)(ptr>>16);
    if(!ok)return 0;
    r->capacity=cap;
    return 1;
}
static void header(struct recorder *r,u16 fn,u16 words)
{
    wr32(r->s,r->pos,words);wr16(r->s,r->pos+4,fn);
    if(words>r->max)r->max=words;
    r->count++;r->pos+=2*words;
}
static void argrecord(struct recorder *r,u16 fn,u16 ss,u16 ap,u16 n)
{
    u16 i,p=r->pos+6;
    header(r,fn,n+3);
    for(i=0;i<n;i++)wr16(r->s,p+2*i,rd16(ss,ap+2*i));
}
u32 g_CreateMetaFile(u16 ss,u16 ap)
{
    u16 h,i;u32 ptr;
    struct recorder *r;
    if(ap>0xfffc||AW(0)||AW(2))return 0;
    for(i=0;i<MRECS&&rs[i].h;i++);
    if(i==MRECS||!(h=global_alloc(128,2)))return 0;
    if(!global_pointer(h,&ptr)||!ptr||(u16)ptr){global_free(h);return 0;}
    r=&rs[i];r->h=h;r->s=(u16)(ptr>>16);r->pos=18;r->capacity=128;r->n=r->count=r->max=0;
    r->pen=HSTOCK+14;r->brush=HSTOCK;r->bk=0xffffffUL;r->fg=r->point=0;
    r->bkmode=2;r->rop=13;
    return MBASE+2*i;
}
u32 g_CloseMetaFile(u16 ss,u16 ap)
{
    struct recorder *r;u16 h;
    if(ap>0xfffe||!(r=rec(AW(0))))return 0;
    header(r,EOFREC,3);
    wr16(r->s,0,1);wr16(r->s,2,9);wr16(r->s,4,0x300);
    wr32(r->s,6,r->pos/2);wr16(r->s,10,r->n);wr32(r->s,12,r->max);wr16(r->s,16,0);
    h=r->h;r->h=0;global_unlock(h);return h;
}
static u16 choose(struct recorder *r,u16 h)
{
    u16 type,o,old,k;
    if(h>=HSTOCK&&h<=HSTOCK+16&&!(h&1)){
        if(!fits(r,8,1))return 0;
        k=(h-HSTOCK)/2;type=k<=5?BRUSH:PEN;k|=0x8000;
    }else{
        if(r->n==NM||!fits(r,24,2))return 0;
        o=gdi_logobject(h,10,r->s,r->pos+6);
        if(o==10&&rd16(r->s,r->pos+8)<=1){type=PEN;header(r,CREATEPEN,8);}
        else if(o==8){type=BRUSH;header(r,CREATEBRUSH,7);}
        else return 0;
        k=r->n++;
    }
    wr16(r->s,r->pos+6,k);header(r,SELECTOBJ,4);
    if(type==PEN){old=r->pen;r->pen=h;}else{old=r->brush;r->brush=h;}
    return old;
}
/* Called at the normal GDI import boundary, leaving display/memory DC handlers
 * unchanged. Failure does not append a partial record. */
int mf_record_api(u16 ord,u16 ss,u16 ap,u32 *out)
{
    struct recorder *r;u16 i,n=0,fn=0;u32 v=0;
    switch(ord){
    case 1:fn=SETBKCOLOR;n=2;break;case 2:fn=SETBKMODE;n=1;break;
    case 4:fn=SETROP2;n=1;break;case 9:fn=SETTEXTCOLOR;n=2;break;
    case 19:fn=LINETO;n=2;break;case 20:fn=MOVETO;n=2;break;
    case 24:fn=ELLIPSE;n=4;break;case 27:fn=RECTANGLE;n=4;break;
    case 45:n=1;break;
    case 69: /* prevent deleting a real object still selected in a recorder */
        if(ap>0xfffe)return 0;
        for(i=0;i<MRECS;i++)if(rs[i].h&&(rs[i].pen==AW(0)||rs[i].brush==AW(0))&&AW(0)>=HOBJ_BASE){*out=0;return 1;}
        return 0;
    case 75:case 78:case 85:case 90:break;
    default:return 0;
    }
    if((u32)ap+2*n+2>65536UL||!(r=rec(AW(2*n))))return 0;
    *out=0;
    switch(ord){
    case 45:*out=choose(r,AW(0));return 1;
    case 75:*out=r->bk;return 1;case 78:*out=r->point;return 1;
    case 85:*out=r->rop;return 1;case 90:*out=r->fg;return 1;
    }
    if(ord==1||ord==9)*out=0xffffffffUL;
    if((ord==2&&(AW(0)<1||AW(0)>2))||(ord==4&&(AW(0)<1||AW(0)>16))||
      (n==4&&((i16)AW(0)<=(i16)AW(4)||(i16)AW(2)<=(i16)AW(6)))||
      !fits(r,2*n+6,1))return 1;
    /* COLORREF stores RGB; do not pretend palette color/index support. */
    if((ord==1||ord==9)&&AL(0)>0xffffffUL)return 1;
    argrecord(r,fn,ss,ap,n);
    switch(ord){
    case 1:v=r->bk;r->bk=AL(0);break;case 9:v=r->fg;r->fg=AL(0);break;
    case 2:v=r->bkmode;r->bkmode=AW(0);break;case 4:v=r->rop;r->rop=AW(0);break;
    case 20:v=r->point;r->point=((u32)AW(0)<<16)|AW(2);break;
    case 19:r->point=((u32)AW(0)<<16)|AW(2);v=1;break;
    default:v=1;break;
    }
    *out=v;return 1;
}
