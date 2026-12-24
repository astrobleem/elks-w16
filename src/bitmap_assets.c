#include <stdlib.h>
#include <string.h>
#include "wapi.h"
#include "bitmap-storage.h"
#if W16_RM_RESOURCE_BITMAPS


/* Card resources may exceed the cache, use distinct palettes, or be
 * one-bit art whose two colors cannot be represented by a mono GDI DDB. */
#define ASSET_MAX_IMAGE 4096u
#define ASSET_MAX_PALETTES 12
static struct dib_rgb asset_palettes[ASSET_MAX_PALETTES][16];
static unsigned asset_palettes_used;
static struct ne_module *cache_owner;
static u32 cache_off;
static u16 cache_len;
static u8 *cache_data;

int asset_palette_shared(const struct dib_rgb *p)
{
 unsigned i;
 for(i=0;i<asset_palettes_used;i++)if(p==asset_palettes[i])return 1;
 return 0;
}
static struct dib_rgb *make_palette(const struct dib_info *d)
{
 unsigned i;struct dib_rgb canonical[16];
 memset(canonical,0,sizeof(canonical));
 memcpy(canonical,d->palette,d->colors*sizeof(canonical[0]));
 for(i=0;i<asset_palettes_used;i++)
  if(!memcmp(asset_palettes[i],canonical,sizeof(canonical)))return asset_palettes[i];
 if(i==ASSET_MAX_PALETTES)return 0;
 memcpy(asset_palettes[i],canonical,sizeof(canonical));
 asset_palettes_used++;return asset_palettes[i];
}
void asset_shutdown(void)
{
 free(cache_data);cache_data=0;cache_owner=0;asset_palettes_used=0;
}
/* Cache a whole number of source rows. Destination rows are top-down; NE
 * DIB rows in the file are bottom-up. The offset key includes its module. */
static int asset_fetch(const struct bitmap *b,u16 file_row)
{
 u16 step=b->asset.stride,rows=ASSET_BYTES/step,first=(file_row/rows)*rows,n;
 u32 off=b->asset.off+(u32)first*step;
 n=(b->h-first<rows?b->h-first:rows)*step;
 if(cache_owner==b->asset.owner&&cache_off==off&&cache_len==n)return 1;
 cache_owner=0;
 if(ne_read(b->asset.owner,off,cache_data,n))return 0;
 cache_owner=b->asset.owner;cache_off=off;cache_len=n;return 1;
}
int asset_open(struct bitmap *b,struct ne_module *owner,u32 off,const struct dib_info *d,u16 bpp)
{
 u16 stride=((d->width*bpp+15)/16)*2;
 if(!d->stride||d->stride>ASSET_BYTES||!d->height||d->height>480||
    (u32)d->stride*d->height>ASSET_MAX_IMAGE||(u32)stride*d->height>ASSET_MAX_IMAGE||
    (d->bpp!=1&&d->bpp!=4)||(bpp!=1&&bpp!=4)||d->colors!=(1u<<d->bpp))
  return 0;
 if(!cache_data&&!(cache_data=malloc(ASSET_BYTES)))return 0;
 b->w=d->width;b->h=d->height;b->bpp=bpp;b->stride=stride;
 b->asset.owner=owner;b->asset.off=off;b->asset.stride=(u16)d->stride;b->asset.bpp=d->bpp;
 if(!asset_fetch(b,b->h-1)||(bpp==4&&!(b->palette=make_palette(d)))){
  memset(b,0,sizeof(*b));return 0;
 }
 b->used=1|ASSET_VIEW;return 1;
}
static int asset_byte(const struct bitmap*b,u16 at,u8 *value)
{
 u16 row=at/b->stride,col=at%b->stride,bits=b->w*b->bpp,n=(bits+7u)>>3,base;
 u8 v;
 if(col>=n||row>=b->h){*value=0;return 1;}
 row=b->h-1-row;
 if(!asset_fetch(b,row))return 0;
 base=(u16)(b->asset.off+(u32)row*b->asset.stride-cache_off);
 if(b->bpp==4&&b->asset.bpp==1){
  v=cache_data[base+col/4]<<(2*(col&3));
  v=(v&0x80?0x10:0)|(v&0x40?1:0);
 }else v=cache_data[base+col];
 if(b->used&ASSET_REMAP){
  u8 hi=v>>4,lo=v&15;
  v=(((b->asset.remap[hi/2]>>((hi&1)*4))&15)<<4)|
     ((b->asset.remap[lo/2]>>((lo&1)*4))&15);
 }
 if(col==n-1&&(bits&7))v&=0xffu<<(8-(bits&7));
 *value=v;return 1;
}
u8 asset_read(const struct bitmap *b,u32 at)
{
 u8 v;
 if(at>=(u32)b->stride*b->h)return 0;
 if(asset_byte(b,(u16)at,&v))return v;
 wlog("w16: bitmap resource backing read failed\n");
 w16_exit16(W16_EIO);return 0;
}
int bitmap_writable(struct bitmap *b)
{
 u8 row[320];u16 n,y,x,seg;
 if(!bitmap_asset(b))return 1;
 n=b->stride*b->h;
 if(seg_alloc((n+15)/16,&seg))return 0;
 for(y=0;y<n;y+=b->stride){
  for(x=0;x<b->stride;x++)if(!asset_byte(b,y+x,&row[x])){seg_free(seg);return 0;}
  fcopy_out(seg,y,row,b->stride);
 }
 memset(b->bank,0,sizeof(b->bank));b->bank[0]=seg;b->used&=~(ASSET_VIEW|ASSET_REMAP);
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

static u8 source_index(struct bitmap *b,int x,int y)
{
 u32 at=(u32)y*b->stride+(b->bpp==1?x/8:x/2);
 u8 v=bitmap_byte(b,at);
 return b->bpp==1?(v>>(7-(x&7)))&1:(v>>((x&1)?0:4))&15;
}
/* A whole 4-bit raw resource may be recolored without materializing its
 * existing read-only backing. Verify every logical pixel: each old index
 * must always map to the same new index under the genuine E2 mask/brush
 * operation. Never approximate a nonuniform result or share modifications
 * across resource handles. Later arbitrary writes materialize exact bytes. */
int asset_mask_e2(struct bitmap*d,struct bitmap*s,struct dc*pattern,u8 zero,u8 one)
{
 u8 map[16],packed[8],v,old,index,src,i;u16 x,y;u32 rgb;
 if(!bitmap_asset(d)||d->bpp!=4||d->asset.bpp!=4||bitmap_asset(s)||
    s->bpp!=1||d->w!=s->w||d->h!=s->h||zero>15||one>15)return 0;
 memset(map,0xff,sizeof map);
 for(y=0;y<d->h;y++)for(x=0;x<d->w;x++){
  if(!asset_byte(d,(u16)((u32)y*d->stride+x/2),&v)||
     !gdi_pattern_color(pattern,x,y,&rgb))return -1;
  old=(v>>((x&1)?0:4))&15;
  src=source_index(s,x,y)?one:zero;
  index=(src&bitmap_nearest(d,rgb))|((~src)&old);
  if(map[old]!=0xff&&map[old]!=index)return 0;
  map[old]=index;
 }
 for(i=0;i<16;i++)if(map[i]==0xff)map[i]=i;
 memset(packed,0,sizeof packed);
 for(i=0;i<16;i++){
  old=d->used&ASSET_REMAP?(d->asset.remap[i/2]>>((i&1)*4))&15:i;
  packed[i/2]|=map[old]<<((i&1)*4);
 }
 memcpy(d->asset.remap,packed,sizeof packed);d->used|=ASSET_REMAP;
 return 1;
}
/* NOTSRCCOPY complements the four device palette bits, not RGB bytes. */
int bitmap_draw_inverted(struct dc *d,struct bitmap *b,int dx,int dy,int sx,int sy,int w,int h)
{
 GR_SCREEN_INFO si;GR_GC_INFO old;
 GR_PALETTE *p=(GR_PALETTE*)w16_scratch;
 u8 map[16],index;
 int i,row,col,end;
 memset(&si,0,sizeof(si));GrGetScreenInfo(&si);
 if(si.pixtype!=MWPF_PALETTE||si.ncolors!=16)return 0;
 GrGetSystemPalette(p);if(p->count!=16)return 0;
 for(i=0;i<(b->bpp==1?2:16);i++){
  GR_PIXELVAL px=16;
  u32 rgb=b->bpp==1?(i?d->bkcolor:d->textcolor):bitmap_rgb(b,i);
  GrFindColor(rgb_to_gr(rgb),&px);
  if(px>=16)return 0;
  map[i]=px^15;
 }
 GrGetGCInfo(d->gc,&old);
 GrSetGCMode(d->gc,GR_MODE_COPY);
 for(row=0;row<h;row++)for(col=0;col<w;col=end){
  index=source_index(b,sx+col,sy+row);
  for(end=col+1;end<w&&source_index(b,sx+end,sy+row)==index;end++);
  GrSetGCForegroundPixelVal(d->gc,map[index]);
  GrFillRect(d->wid,d->gc,dx+col,dy+row,end-col,1);
 }
 if(old.fgispixelval)GrSetGCForegroundPixelVal(d->gc,old.foreground);
 else GrSetGCForeground(d->gc,old.foreground);
 GrSetGCMode(d->gc,old.mode);return 1;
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
