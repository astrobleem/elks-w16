#include <stdlib.h>
#include <string.h>
#include "wapi.h"
#include "bitmap-storage.h"
#if W16_RM_RESOURCE_BITMAPS

struct dib_rgb asset_palette[16];
int asset_has_palette;
static struct ne_module *cache_owner;
static u32 cache_off;
static u16 cache_len;
static u8 *cache_data;

void asset_shutdown(void)
{
 free(cache_data);cache_data=0;cache_owner=0;asset_has_palette=0;
}
static int asset_fetch(const struct bitmap *b)
{
 u16 n=b->asset.stride*b->h;
 if(cache_owner==b->asset.owner&&cache_off==b->asset.off&&cache_len==n)return 1;
 cache_owner=0;
 if(ne_read(b->asset.owner,b->asset.off,cache_data,n))return 0;
 cache_owner=b->asset.owner;cache_off=b->asset.off;cache_len=n;return 1;
}
int asset_open(struct bitmap *b,struct ne_module *owner,u32 off,const struct dib_info *d)
{
 if(!cache_data&&!(cache_data=malloc(ASSET_BYTES)))return 0;
 b->w=d->width;b->h=d->height;b->bpp=d->bpp;
 b->stride=((b->w*b->bpp+15)/16)*2;
 b->asset.owner=owner;b->asset.off=off;b->asset.stride=(u16)d->stride;
 if(!asset_fetch(b)){memset(b,0,sizeof(*b));return 0;}
 if(d->bpp==4){
  if(!asset_has_palette){memcpy(asset_palette,d->palette,sizeof(asset_palette));asset_has_palette=1;}
  b->palette=asset_palette;
 }
 b->used=1|ASSET_VIEW;return 1;
}
static u8 asset_byte(const struct bitmap*b,u16 at)
{
 u16 row=at/b->stride,col=at%b->stride,bits=b->w*b->bpp,n=(bits+7u)>>3;
 u8 v;
 if(col>=n||row>=b->h)return 0;
 v=cache_data[(b->h-1-row)*b->asset.stride+col];
 if(col==n-1&&(bits&7))v&=0xffu<<(8-(bits&7));
 return v;
}
u8 asset_read(const struct bitmap *b,u32 at)
{
 if(at>=(u32)b->stride*b->h)return 0;
 if(asset_fetch(b))return asset_byte(b,(u16)at);
 wlog("w16: bitmap resource backing read failed\n");
 w16_exit16(W16_EIO);return 0;
}
int bitmap_writable(struct bitmap *b)
{
 u8 row[320];u16 n,y,x,seg;
 if(!bitmap_asset(b))return 1;
 if(!asset_fetch(b))return 0;
 n=b->stride*b->h;
 if(seg_alloc((n+15)/16,&seg))return 0;
 for(y=0;y<n;y+=b->stride){
  for(x=0;x<b->stride;x++)row[x]=asset_byte(b,y+x);
  fcopy_out(seg,y,row,b->stride);
 }
 memset(b->bank,0,sizeof(b->bank));b->bank[0]=seg;b->used&=~ASSET_VIEW;
 return 1;
}
u8 bitmap_byte(struct bitmap*b,u32 at)
{
#if W16_RM_RESOURCE_BITMAPS
 if(bitmap_asset(b))return asset_read(b,at);
#endif
 return rd8(b->bank[(unsigned)(at/BITMAP_BANK_BYTES)],(u16)(at%BITMAP_BANK_BYTES));
}
u32 bitmap_rgb(struct bitmap*b,u8 index)
{struct dib_rgb*c;if(b->bpp==1)return index?0xffffffUL:0;c=&b->palette[index];
 return (u32)c->r|((u32)c->g<<8)|((u32)c->b<<16);}
u8 bitmap_nearest(struct bitmap*b,u32 rgb)
{
 long closest=0x7fffffffL,dr,dg,db,dist;u32 c;u8 i,best=0;
 for(i=0;i<(b->bpp==1?2:16);i++){
  c=bitmap_rgb(b,i);dr=(long)(rgb&255)-(long)(c&255);dg=(long)((rgb>>8)&255)-(long)((c>>8)&255);db=(long)((rgb>>16)&255)-(long)((c>>16)&255);
  dist=dr*dr+dg*dg+db*db;if(dist<closest){closest=dist;best=i;}
 }return best;
}
void stretch_color_row(struct bitmap*s,u16 x,u16 y,u8*out,int w)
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
/* With canonical endpoints, a black sample clears the destination for
 * SRCAND and sets it for MERGEPAINT; a white sample keeps it unchanged. */
int bitmap_scale_mask(struct bitmap *s,struct dc *d,const GR_GC_INFO *old,
 int left,int top,int w,int h,int ox,int oy,int sx,int sy,int sw,int sh,
 int dw,int dh,int merge)
{
 GR_PALETTE *p=(GR_PALETTE*)w16_scratch;
 GR_BITMAP *bits=(GR_BITMAP*)w16_scratch;
 int step=(w+15)/16,batch=480/(2*step),base=0,rows,x,y,dark;
 if(!batch||old->fgispixelval||old->bgispixelval)return 0;
 if(d->textcolor==0&&d->bkcolor==0xffffffUL)dark=0;
 else if(d->textcolor==0xffffffUL&&d->bkcolor==0)dark=1;
 else return 0;
 memset(p,0,sizeof(*p));GrGetSystemPalette(p);
 if(p->count!=16||p->palette[0].r||p->palette[0].g||p->palette[0].b||
    p->palette[15].r!=255||p->palette[15].g!=255||p->palette[15].b!=255)return 0;
 GrSetGCMode(d->gc,GR_MODE_COPY);
 GrSetGCForeground(d->gc,rgb_to_gr(merge?0xffffffUL:0));
 GrSetGCUseBackground(d->gc,0);
 while(base<h){
  rows=h-base;if(rows>batch)rows=batch;
  memset(bits,0,2*step*rows);
  for(y=0;y<rows;y++){
   u16 yy=sy+((long)oy+base+y)*sh/dh;
   for(x=0;x<w;x++){
    u16 xx=sx+((long)ox+x)*sw/dw;
    u8 v=bitmap_byte(s,(u32)yy*s->stride+(xx>>3));
    if(((v>>(7-(xx&7)))&1)==dark)
     bits[y*step+(x>>4)]|=0x8000u>>(x&15);
   }
  }
  GrBitmap(d->wid,d->gc,left,top+base,w,rows,bits);
  base+=rows;
 }
 GrSetGCForeground(d->gc,old->foreground);
 GrSetGCUseBackground(d->gc,old->usebackground);
 GrSetGCMode(d->gc,old->mode);return 1;
}
void bitmap_put(struct bitmap*b,u16 x,u16 y,u8 index)
{
 u32 at=(u32)y*b->stride+(b->bpp==1?x/8:x/2);
 u16 seg=b->bank[(unsigned)(at/BITMAP_BANK_BYTES)],off=(u16)(at%BITMAP_BANK_BYTES);
 u8 shift=b->bpp==1?7-(x&7):(x&1)?0:4;
 u8 mask=(b->bpp==1?1:15)<<shift;
 wr8(seg,off,(rd8(seg,off)&~mask)|(index<<shift));
}
#endif
