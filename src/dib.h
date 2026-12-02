#ifndef W16_DIB_H
#define W16_DIB_H
#include "w16.h"
struct dib_rgb { u8 r, g, b; };
struct dib_info {
    u16 width, height, colors, bpp;
    u32 stride, pixels, length;
    struct dib_rgb palette[16];
};
/* Return nonzero only after reading all n bytes. */
typedef int (*dib_reader)(void *ctx, u32 off, void *dst, u16 n);
int dib_open(struct dib_info *d, dib_reader read, void *ctx, u32 length);
#if W16_RM_RLE4
typedef void (*dib_rle4_pixel)(void *out,u16 x,u16 y,u8 index);
int dib_rle4_open(struct dib_info *d,dib_reader read,void *ctx,u32 length);
/* Use only after dib_rle4_open. Skipped pixels are not emitted. */
int dib_rle4_decode(const struct dib_info *d,dib_reader read,void *ctx,
                    dib_rle4_pixel pixel,void *out);
/* Optional file-backed subset; row offsets are in file order (bottom-up). Allocate one
 * additional word for the final end marker. Failure leaves no usable index. */
int dib_rle4_index_rows(const struct dib_info *d, dib_reader read, void *ctx,
                        u16 *rows, u16 count);
/* Decode exactly [start,end), including EOL, to DWORD-aligned 4bpp bytes.
 * Failure may leave a partial row; caller must not use it on failure. */
int dib_rle4_read_row(const struct dib_info *d, dib_reader read, void *ctx,
                     u16 start, u16 end, u8 *out, u16 count);
#endif
/* Icon/cursor DIBs store twice the visible height; XOR data precedes a
 * monochrome AND plane. No hotspot prefix is included in this view. */
int dib_icon_open(struct dib_info *d,dib_reader read,void *ctx,u32 length,u32 *and_pixels);
struct dib_memory {const u8 *data;u16 length;};
int dib_read_memory(void *ctx,u32 off,void *dst,u16 count);
/* Coordinates are top-down. Failure may leave a prefix of out modified. */
int dib_read_indices(const struct dib_info *d, dib_reader read, void *ctx,
                     u16 x, u16 y, u8 *out, u16 count);
#endif
