#ifndef W16_BITMAP_PRIV_H
#define W16_BITMAP_PRIV_H
#include "dib.h"

#define BITMAP_BANK_BYTES 16384UL
#define BITMAP_BANKS 10

struct bitmap {
 u16 w,h,dimx,dimy,bank[BITMAP_BANKS],stride;
 u8 used,bpp;
 struct dib_rgb palette[16];
};

u8 bitmap_index(struct bitmap*,u16,u16);
u32 bitmap_rgb(struct bitmap*,u8);
struct bitmap *bitmap_dc_bitmap(u16);
struct dc;
void bitmap_display_bounds(struct dc*,int*,int*,int*,int*);
int bitmap_blit(u16,int,int,int,int,u16,int,int,u32);
#endif
