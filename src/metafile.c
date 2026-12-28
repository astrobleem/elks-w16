/* Bounded Win16 memory metafile playback; no disk, escape or callback records. */
#include "metafile-int.h"
u32 g_DeleteObject(u16,u16);
#if W16_NATIVE_OVL
u32 w16_overlay_metafile(u16 ss,u16 ap)
#else
u32 g_PlayMetaFile(u16 ss,u16 ap)
#endif
{
    u16 h=AW(0),dc=AW(2),s,lim,n,p,a=0,k=0,i,fn,words,pen,brush,result=0;
    u16 objects[NM]={0},active[NM]={0};struct mf_stream m;
    struct dc*d=dc_get(dc);
    pen=d?d->pen:bitmap_object(dc,PEN,0);brush=d?d->brush:bitmap_object(dc,BRUSH,0);
    if(ap>0xfffcu||!pen||!brush||!mf_open(h,&m))return 0;
    s=m.s;lim=m.lim;n=m.n;
    if(seg_alloc(2,&a))goto done;
    for(p=18;p<lim;p+=words*2u){words=(u16)rd32(s,p);fn=rd16(s,p+4);if(fn==CREATEPEN||fn==CREATEBRUSH){
        objects[k]=mf_create_object(a,s,p,fn);if(!objects[k++])goto cleanup;
    }}
    k=0;
    for(p=18;p<lim;p+=words*2u){
      words=(u16)rd32(s,p);fn=rd16(s,p+4);
      if(fn==EOFREC){result=1;break;}
      if(fn==CREATEPEN||fn==CREATEBRUSH){for(i=0;i<n&&active[i];i++);active[i]=objects[k++];continue;}
      if(fn==SELECTOBJ){i=rd16(s,p+6);if(!mf_select(a,dc,(i&0x8000u)?HSTOCK+2*(i&0x7fffu):active[i]))goto restore;continue;}
      if(fn==DELETEOBJ){active[rd16(s,p+6)]=0;continue;}
      if(!mf_draw(a,s,p,dc,fn,words))goto restore;
    }
restore:mf_select(a,dc,pen);mf_select(a,dc,brush);
cleanup:for(i=0;i<m.creates;i++)if(objects[i]){wr16(a,0,objects[i]);g_DeleteObject(a,0);}seg_free(a);
done:global_unlock(h);return result;
}
