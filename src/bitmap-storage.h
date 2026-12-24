#ifndef W16_BITMAP_STORAGE_H
#define W16_BITMAP_STORAGE_H
#include "dib.h"
#define BITMAP_BANK_BYTES 16384UL
#define BITMAP_BANKS 10
struct bitmap {
 u16 w,h,dimx,dimy;
#if W16_RM_RESOURCE_BITMAPS
 union { u16 bank[BITMAP_BANKS]; struct {
  struct ne_module *owner; u32 off; u16 stride; u8 bpp,remap[8];
 } asset; };
#else
 u16 bank[BITMAP_BANKS];
#endif
 u16 stride;u8 used,bpp;
#if W16_RM_RESOURCE_BITMAPS
 struct dib_rgb *palette;
#else
 struct dib_rgb palette[16];
#endif
};

#if W16_RM_RESOURCE_BITMAPS
#define ASSET_BYTES 720u
#define ASSET_VIEW 2u
#define ASSET_REMAP 4u
int asset_palette_shared(const struct dib_rgb *p);
void asset_shutdown(void);
int asset_open(struct bitmap *b,struct ne_module *owner,u32 off,const struct dib_info *d,u16 bpp);
void bitmap_put(struct bitmap *b,u16 x,u16 y,u8 index);
u8 bitmap_byte(struct bitmap *b,u32 at);
u32 bitmap_rgb(struct bitmap *b,u8 index);
u8 bitmap_nearest(struct bitmap *b,u32 rgb);
void stretch_color_row(struct bitmap *s,u16 x,u16 y,u8 *out,int w);
int bitmap_draw_inverted(struct dc*d,struct bitmap*b,int dx,int dy,int sx,int sy,int w,int h);
int bitmap_scale_mask(struct bitmap *s,struct dc *d,const GR_GC_INFO *old,
 int left,int top,int w,int h,int ox,int oy,int sx,int sy,int sw,int sh,
 int dw,int dh,int merge);
u8 asset_read(const struct bitmap *b,u32 at);
int bitmap_writable(struct bitmap *b);
/* 1: complete logical remap; 0: not uniform/eligible, use ordinary COW;
 * -1: backing read failure, leave destination unchanged. */
int asset_mask_e2(struct bitmap *d,struct bitmap *s,struct dc *pattern,u8 zero,u8 one);
#define bitmap_asset(b) ((b)->used&ASSET_VIEW)
#endif
#endif
