/* EnumMetaFile callbacks get an owned snapshot and a real per-invocation
 * handle table. Playback of the current, unmodified record can be requested
 * by the callback; it may instead skip that record or end enumeration. */
#include "metafile-int.h"
#if W16_LEAN && !defined(W16_HOST)
#define g_DeleteMetaFile w16_overlay_g_DeleteMetaFile
#define g_GetMetaFileBits w16_overlay_g_GetMetaFileBits
#define g_SetMetaFileBits w16_overlay_g_SetMetaFileBits
#define g_EnumMetaFile w16_overlay_g_EnumMetaFile
#define g_PlayMetaFileRecord w16_overlay_g_PlayMetaFileRecord
#endif
#define RECOFF (NM*2)
struct enumeration {
    struct enumeration *prev;
    u16 h,dc,n,s,tmp,copy,pos,words;
    u16 pen,brush,err;
    u16 active[NM];
};
static struct enumeration *current;
u32 g_DeleteObject(u16,u16);
u32 g_DeleteMetaFile(u16 ss,u16 ap)
{
    struct mf_stream m;u16 h;
    struct enumeration *e;
    if(ap>0xfffe)return 0;
    h=AW(0);
    for(e=current;e;e=e->prev)if(e->h==h)return 0;
    if(!mf_open(h,&m))return 0;
    global_unlock(h);return !global_free(h);
}
/* Win16 memory metafile bits and HMETAFILE are the same HGLOBAL.
 * Admit only a stream already accepted by the bounded playback parser.
 * Restore the caller's original lock depth; no copy or new ownership. */
static u32 meta_bits(u16 ss,u16 ap)
{
    struct mf_stream m;u16 h;
    if(ap>0xfffe)return 0;
    h=AW(0);
    if(!mf_open(h,&m))return 0;
    global_unlock(h);return h;
}
u32 g_GetMetaFileBits(u16 ss,u16 ap){return meta_bits(ss,ap);}
u32 g_SetMetaFileBits(u16 ss,u16 ap){return meta_bits(ss,ap);}
static int delete_obj(u16 a,u16 h)
{wr16(a,0,h);return !!g_DeleteObject(a,0);}
static int play(struct enumeration *e)
{
    u16 k,h,fn=rd16(e->copy,e->pos+4);
    u16 s=e->s,p=RECOFF;
    /* No mutable guest bytes are trusted to determine native record shapes.
     * The callback may inspect or skip records, but edited records are not
     * in the supported subset. It can draw separately using normal GDI. */
    for(k=0;k<e->words;k++)if(rd16(s,p+k*2)!=rd16(e->copy,e->pos+k*2))return 0;
    for(k=0;k<e->n;k++)if(rd16(s,k*2)!=e->active[k])return 0;
    switch(fn){
    case EOFREC:return 1;
    case CREATEPEN:case CREATEBRUSH:
        for(k=0;k<e->n&&e->active[k];k++);
        if(k==e->n||!(h=mf_create_object(e->tmp,s,p,fn)))return 0;
        e->active[k]=h;wr16(s,2*k,h);return 1;
    case SELECTOBJ:
        k=rd16(s,p+6);
        h=(k&0x8000)?HSTOCK+2*(k&0x7fff):e->active[k];
        return h&&mf_select(e->tmp,e->dc,h);
    case DELETEOBJ:
        k=rd16(s,p+6);h=e->active[k];
        if(!h||!delete_obj(e->tmp,h))return 0;
        e->active[k]=0;wr16(s,2*k,0);return 1;
    default:return mf_draw(e->tmp,s,p,e->dc,fn,e->words);
    }
}
u32 g_PlayMetaFileRecord(u16 ss,u16 ap)
{
    struct enumeration *e=current;
    if(!e||ap>0xfff4||e->err)return 0; /* documented Win16 return type: void */
    if(AW(10)!=e->dc||AW(8)!=e->s||AW(6)!=0||
       AW(4)!=e->s||AW(2)!=RECOFF||AW(0)!=e->n||!play(e))e->err=1;
    return 0;
}
u32 g_EnumMetaFile(u16 ss,u16 ap)
{
    struct mf_stream m;struct enumeration e;
    struct dc *d;
    u16 i,k,pc,cs,args[8],result=0,save=w16_app_sp;
    u8 buf[32];
    if(ap>0xfff4||!w16_mod||save<48)return 0;
    e.dc=AW(10);e.h=AW(8);pc=AW(4);cs=AW(6);
    if(!cs||((u32)cs<<4)+pc>0xfffffUL)return 0;
    d=dc_get(e.dc);
    e.pen=d?d->pen:bitmap_object(e.dc,PEN,0);
    e.brush=d?d->brush:bitmap_object(e.dc,BRUSH,0);
    if(!e.pen||!e.brush||!mf_open(e.h,&m))return 0;
    e.s=e.tmp=e.copy=0;e.err=0;e.n=m.n;
    if(seg_alloc((m.lim+15)/16,&e.copy))goto unlock;
    for(i=0;i<m.lim;i+=k){
        k=m.lim-i;if(k>sizeof(buf))k=sizeof(buf);
        fcopy_in(buf,m.s,i,k);fcopy_out(e.copy,i,buf,k);
    }
    if(seg_alloc(3,&e.s)||seg_alloc(2,&e.tmp))goto unlock;
    e.prev=current;current=&e;
    for(i=0;i<NM;i++)e.active[i]=0;
    fzero(e.s,0,RECOFF);
    args[0]=e.dc;args[1]=e.s;args[2]=0;args[3]=e.s;args[4]=RECOFF;
    args[5]=m.n;args[6]=AW(2);args[7]=AW(0);
    global_unlock(e.h);
    for(e.pos=18;e.pos<m.lim;e.pos+=2*e.words){
        e.words=(u16)rd32(e.copy,e.pos);
        fcopy_in(buf,e.copy,e.pos,2*e.words);
        fcopy_out(e.s,RECOFF,buf,2*e.words);
        if(!(u16)w16_call16(pc,cs,w16_mod->dgroup,8,args)||e.err)goto restore;
    }
    result=1;
restore:
    current=e.prev;
    if(!mf_select(e.tmp,e.dc,e.pen)||!mf_select(e.tmp,e.dc,e.brush))result=0;
    for(i=0;i<e.n;i++)if(e.active[i]&&!delete_obj(e.tmp,e.active[i]))result=0;
    goto cleanup;
unlock:
    global_unlock(e.h);
cleanup:
    if(e.s)seg_free(e.s);
    if(e.tmp)seg_free(e.tmp);
    if(e.copy)seg_free(e.copy);
    w16_app_sp=save;
    return result;
}
