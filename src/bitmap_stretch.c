#include <string.h>
#include "wapi.h"
#include "bitmap_priv.h"

/* Renderer-level clip. The small Nano-X client has no region operations;
 * limit transfer rasterization to the frozen device clip of the paint DC. */
void bitmap_display_bounds(struct dc*d,int*l,int*t,int*r,int*b)
{
 GR_SCREEN_INFO si;
 *l=*t=0;
 if(d->w){
#if W16_PM_FREECELL
  if(DC_WHOLE(d)){*r=d->w->w;*b=d->w->h;}
  else
#endif
  {*r=d->w->cw;*b=d->w->ch;}
 }
 else{GrGetScreenInfo(&si);*r=si.cols;*b=si.rows;}
 if(d->paint){
  if(d->paint_l>*l)*l=d->paint_l;
  if(d->paint_t>*t)*t=d->paint_t;
  if(d->paint_r<*r)*r=d->paint_r;
  if(d->paint_b<*b)*b=d->paint_b;
 }
}

/* Bounded memory-to-display scaling. COLORONCOLOR uses nearest-neighbour
 * sampling; BLACKONWHITE supports the exact vertical row pair below. Destination
 * clipping preserves the sampling phase. Other stretch paths fail before drawing. */
/* BLACKONWHITE for the observed 2:1 vertical reduction combines both rows.
 * The source is an owned 1/4bpp DDB: combine its stored pixel bits before RGB expansion. */
static u8 stretch_index(struct bitmap *s,u16 x,u16 y,int pair)
{
 u8 c=bitmap_index(s,x,y);
 return pair?(c&bitmap_index(s,x,y+1)):c;
}
/* Expand a 4bpp row pair from packed bytes, including odd source starts
 * and independently crossed far-bank boundaries. Each packed byte is fetched
 * once per source row; the two nibbles share that address calculation. */
static void stretch_color_row(struct bitmap*s,u16 x,u16 y,u8*out,int w)
{
 u32 at=(u32)y*s->stride+x/2,next=at+s->stride;
 u16 bank=at/BITMAP_BANK_BYTES,off=at%BITMAP_BANK_BYTES;
 u16 bank2=next/BITMAP_BANK_BYTES,off2=next%BITMAP_BANK_BYTES;
 int low=x&1;
 while(w){
  u8 c=rd8(s->bank[bank],off)&rd8(s->bank[bank2],off2);
  if(!low){*out++=c>>4;w--;}
  if(w){*out++=c&15;w--;}
  low=0;
  if(++off==BITMAP_BANK_BYTES){off=0;bank++;}
  if(++off2==BITMAP_BANK_BYTES){off2=0;bank2++;}
 }
}
/* The pinned palette server uses RGB Manhattan distance. Only its live,
 * canonical black/white palette permits exact color-index merging here;
 * other palettes retain the per-index path. No luminance approximation. */
static int stretch_mono_colors(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;GR_BITMAP*bits=(GR_BITMAP*)w16_scratch;
 u8*row=(u8*)w16_scratch+480;u16 light=0;int i,x,y,base,rows,wpr=(w+15)>>4,batch=480/(2*wpr);
 if(!batch||480+w>W16_SCRATCH)return 0;
 memset(p,0,sizeof(*p));GrGetSystemPalette(p);
 if(p->count!=2||p->palette[0].r||p->palette[0].g||p->palette[0].b||
    p->palette[1].r!=255||p->palette[1].g!=255||p->palette[1].b!=255)return 0;
 for(i=0;i<16;i++)if((unsigned)s->palette[i].r+s->palette[i].g+s->palette[i].b>382)light|=(u16)(1u<<i);
 GrSetGCForeground(d->gc,rgb_to_gr(0xffffffUL));GrSetGCBackground(d->gc,rgb_to_gr(0));
 GrSetGCUseBackground(d->gc,1);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++){
   stretch_color_row(s,sx,sy+2*(base+y),row,w);
   for(x=0;x<w;x++)if(light&(u16)(1u<<row[x]))bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
  }
  GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
 }
 GrSetGCBackground(d->gc,old->background);GrSetGCUseBackground(d->gc,old->usebackground);return 1;
}
/* Cache one bounded tile of reduced indices, then send transparent COPY
 * masks for its present palette entries. Each destination pixel belongs to one
 * mask; neither the DC clip nor palette lookup is approximated. */
static int stretch_color_pair(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;u8 *indices;
 int wpr=(w+15)>>4,batch=480/(2*wpr),base,rows,x,y,i;u16 present;
 if(stretch_mono_colors(s,d,old,sx,sy,dx,dy,w,h))return 1;
 if(batch>W16_SCRATCH/(w+2*wpr))batch=W16_SCRATCH/(w+2*wpr);
 if(!batch)return 0;
 indices=(u8*)bits+2*wpr*batch;
 GrSetGCUseBackground(d->gc,0);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;present=0;
  for(y=0;y<rows;y++){
   u8 *row=indices+y*w;
   stretch_color_row(s,sx,sy+2*(base+y),row,w);
   for(x=0;x<w;x++)present|=(u16)(1u<<row[x]);
  }
  for(i=0;i<16;i++)if(present&(u16)(1u<<i)){
   memset(bits,0,2*wpr*rows);
   for(y=0;y<rows;y++)for(x=0;x<w;x++)
    if(indices[y*w+x]==i)bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
   GrSetGCForeground(d->gc,rgb_to_gr(bitmap_rgb(s,i)));
   GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
  }
 }
 GrSetGCUseBackground(d->gc,old->usebackground);return 1;
}
/* Exact opaque mono/two-index color row-pair copy. Each packet has <=480 bytes of MSB-first
 * words, leaving room for the Nano-X header in its 512-byte request limit.
 * SRCAND deliberately retains the run path: GrBitmap's background prefill and
 * conversion blitters do not promise equivalent raster operations. */
static int stretch_pair_bitmap(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int sx,int sy,int dx,int dy,int w,int h)
{
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;int x,y,base,rows,wpr,batch;u32 fg,bg;
 if(old->fgispixelval||old->bgispixelval||
    (s->bpp==1&&((d->textcolor|d->bkcolor)&0xff000000UL))||w>640)return 0;
 wpr=(w+15)>>4;batch=480/(2*wpr);
 if(!batch||2*wpr*batch>W16_SCRATCH)return 0;
 /* A colored one-bit resource lives in a 4bpp DDB. Prove the sampled
  * output still has only indices 0/1 before changing any destination pixel. */
 if(s->bpp!=1){
  if(s->bpp!=4)return 0;
  for(y=0;y<h;y++)for(x=0;x<w;x++)
   if(stretch_index(s,sx+x,sy+2*y,1)>1)
    return stretch_color_pair(s,d,old,sx,sy,dx,dy,w,h);
 }
 fg=s->bpp==1?d->bkcolor:bitmap_rgb(s,1);
 bg=s->bpp==1?d->textcolor:bitmap_rgb(s,0);
 GrSetGCForeground(d->gc,rgb_to_gr(fg));
 GrSetGCBackground(d->gc,rgb_to_gr(bg));
 GrSetGCUseBackground(d->gc,1);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;
  memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++)for(x=0;x<w;x++)
   if(stretch_index(s,sx+x,sy+2*(base+y),1))
    bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
  GrBitmap(d->wid,d->gc,dx,dy+base,w,rows,bits);
 }
 GrSetGCBackground(d->gc,old->background);
 GrSetGCUseBackground(d->gc,old->usebackground);
 return 1;
}
#if W16_PM_RASTER_MASKS
/* For true black/white on an indexed target, AND and MERGEPAINT are
 * transparent copies: only black source pixels write (black and white
 * respectively). Batch them without requiring destination readback, an
 * uncached framebuffer, or a new server ROP. No extra owned/near allocation. */
static int stretch_mono_mask(struct bitmap*s,struct dc*d,GR_GC_INFO*old,
 int x0,int y0,int w,int h,long xskip,long yskip,
 int sx,int sy,long sw,long sh,long dw,long dh,int white)
{
 GR_PALETTE*p=(GR_PALETTE*)w16_scratch;
 GR_BITMAP*bits=(GR_BITMAP*)w16_scratch;
 u16*xmap=(u16*)(w16_scratch+480);
 int wpr,batch,black=(d->textcolor!=0);
 int i,srcy,base,rows,x,y;
 /* Equal RGBs alone do not establish palette index truth or a unique
  * RGB realization. Only admit the endpoints on the live 16-color target. */
 if(old->fgispixelval||old->bgispixelval||w<1||w>640||
    (black?(d->textcolor!=0xffffffUL||d->bkcolor!=0)
          :(d->bkcolor!=0xffffffUL)))return 0;
 wpr=(w+15)/16;batch=480/(2*wpr);
 memset(p,0,sizeof(*p));GrGetSystemPalette(p);
 if(p->count!=16||p->palette[0].r||p->palette[0].g||p->palette[0].b||
    p->palette[15].r!=255||p->palette[15].g!=255||p->palette[15].b!=255)return 0;
 for(i=1;i<15;i++){
  unsigned sum=(unsigned)p->palette[i].r+p->palette[i].g+p->palette[i].b;
  if(sum==0||sum==765)return 0;
 }
 for(x=0;x<w;x++)xmap[x]=sx+(xskip+x)*sw/dw;
 DC_DRAW_MODE(d,GR_MODE_COPY);
 GrSetGCForeground(d->gc,rgb_to_gr(white?0xffffffUL:0));
 GrSetGCUseBackground(d->gc,0);
 for(base=0;base<h;base+=rows){
  rows=h-base;if(rows>batch)rows=batch;
  memset(bits,0,2*wpr*rows);
  for(y=0;y<rows;y++){
   srcy=sy+(yskip+base+y)*sh/dh;
   for(x=0;x<w;x++)if(bitmap_index(s,xmap[x],srcy)==black)
    bits[y*wpr+(x>>4)]|=(GR_BITMAP)(0x8000u>>(x&15));
  }
  GrBitmap(d->wid,d->gc,x0,y0+base,w,rows,bits);
 }
 GrSetGCUseBackground(d->gc,old->usebackground);
 GrSetGCForeground(d->gc,old->foreground);
 DC_DRAW_MODE(d,old->mode);
 return 1;
}

#endif

u32 g_StretchBlt(u16 ss,u16 ap)
{
 struct dc*d=dc_get(AW(22));int x,y,end,minx,miny,limitx,limity,pair;u32 rop=AL(0);
 long dx=(i16)AW(20),dy=(i16)AW(18),dw=(i16)AW(16),dh=(i16)AW(14);
 long sx=(i16)AW(10),sy=(i16)AW(8),sw=(i16)AW(6),sh=(i16)AW(4),left,top,right,bottom;
 struct bitmap*s;GR_GC_INFO old;
 int ax,ay,bx,by;
#if W16_PM_INDIRECT_BRUSH
 if(rop==0x00ca0749UL)
  return d&&d->mapmode==1&&dw>0&&dh>0&&dw==sw&&dh==sh&&
    bitmap_blit(AW(22),dx,dy,dw,dh,AW(12),sx,sy,rop);
#endif
#if W16_PM_RASTER_MASKS
 int mask;
 if((rop!=0x00cc0020UL&&rop!=0x008800c6UL&&rop!=0x00bb0226UL)||dw<=0||dh<=0||sw<=0||sh<=0)return 0;
#else
 if((rop!=0x00cc0020UL&&rop!=0x008800c6UL)||dw<=0||dh<=0||sw<=0||sh<=0)return 0;
#endif
 /* At unit scale there is no discarded row or column to combine.
  * Only MM_TEXT can substitute BitBlt without changing its extents. */
 if(rop==0x00cc0020UL&&dw==sw&&dh==sh&&(!d||d->mapmode==1))
  return bitmap_blit(AW(22),dx,dy,dw,dh,AW(12),sx,sy,rop);
 if(!d||!(s=bitmap_dc_bitmap(AW(12))))return 0;
 pair=d->stretchmode==1;
 if(d->stretchmode!=3&&!pair)return 0;
 /* Logical destination extents are transformed without losing the source phase.
  * Mirrored destination extents remain explicitly unsupported here. */
 if(dx+dw>32767L||dy+dh>32767L)return 0;
 ax=(int)dx;ay=(int)dy;bx=(int)(dx+dw);by=(int)(dy+dh);
 if(!gdi_map_point(d,&ax,&ay)||!gdi_map_point(d,&bx,&by))return 0;
 dx=ax;dy=ay;dw=(long)bx-ax;dh=(long)by-ay;
 if(dw<=0||dh<=0)return 0;
#if W16_PM_RASTER_MASKS
 /* BLACKONWHITE combines bits only when shrinking. For the bounded
  * monochrome mask path, both axes enlarge (or retain their extent). */
 mask=w16_pm&&s->bpp==1&&dw>=sw&&dh>=sh&&
      (rop==0x008800c6UL||rop==0x00bb0226UL);
 if(!mask&&(rop==0x00bb0226UL||(pair&&(dw!=sw||sh!=2*dh))))return 0;
#else
 if(pair&&(dw!=sw||sh!=2*dh))return 0;
#endif
 if(sx<0||sy<0||sx+sw>s->w||sy+sh>s->h)return 0;
 bitmap_display_bounds(d,&minx,&miny,&limitx,&limity);
 left=dx<minx?minx:dx;top=dy<miny?miny:dy;right=dx+dw;bottom=dy+dh;
 if(right>limitx)right=limitx;if(bottom>limity)bottom=limity;
 if(left>=right||top>=bottom)return 1;
 GrGetGCInfo(d->gc,&old);
#if W16_PM_RASTER_MASKS
 if(mask&&stretch_mono_mask(s,d,&old,left,top,right-left,bottom-top,left-dx,top-dy,
                            sx,sy,sw,sh,dw,dh,rop==0x00bb0226UL))return 1;
 if(mask&&(rop==0x00bb0226UL||pair))return 0;
#endif
 if(rop==0x008800c6UL&&!(old.mode&0x2000))return 0;
 DC_DRAW_MODE(d,rop==0x008800c6UL?GR_MODE_AND:GR_MODE_COPY);
 if(pair&&rop==0x00cc0020UL&&
    stretch_pair_bitmap(s,d,&old,(int)(sx+left-dx),(int)(sy+2*(top-dy)),
                      (int)left,(int)top,(int)(right-left),(int)(bottom-top)))goto restore;
 for(y=(int)top;y<bottom;y++){
  u16 yy=(u16)(sy+((long)y-dy)*sh/dh);
  for(x=(int)left;x<right;x=end){
   u8 index=stretch_index(s,(u16)(sx+((long)x-dx)*sw/dw),yy,pair);u32 rgb;
   for(end=x+1;end<right;end++)
    if(stretch_index(s,(u16)(sx+((long)end-dx)*sw/dw),yy,pair)!=index)break;
   rgb=s->bpp==1?(index?d->bkcolor:d->textcolor):bitmap_rgb(s,index);
   GrSetGCForeground(d->gc,rgb_to_gr(rgb));
   GrFillRect(d->wid,d->gc,x,y,end-x,1);
  }
 }
restore:
 GrSetGCForeground(d->gc,old.foreground);DC_DRAW_MODE(d,old.mode);
 return 1;
}
